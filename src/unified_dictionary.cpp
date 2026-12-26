#include "pinyin/unified_dictionary.hpp"
#include "pinyin/dictionary_manager.hpp"
#include "pinyin/user_store.hpp"
#include "pinyin/vocabulary_growth.hpp"
#include "pinyin/input_statistics.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winsqlite/winsqlite3.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace pinyin {
namespace {
using Path = std::filesystem::path;
using Count = std::uint64_t;
void require_sql(int rc) {
    if (rc != SQLITE_OK) throw std::runtime_error("dictionary database error " + std::to_string(rc));
}
struct Database {
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> handle{nullptr, sqlite3_close};
    explicit Database(const Path& path, bool write = false) {
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)))
            throw std::runtime_error("expected a regular dictionary file");
        sqlite3* raw = nullptr;
        const auto status = sqlite3_open_v2(path.u8string().c_str(), &raw,
            write ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE : SQLITE_OPEN_READONLY, nullptr);
        handle.reset(raw);
        require_sql(status);
        require_sql(sqlite3_busy_timeout(raw, write ? 1000 : 100));
    }
    void exec(const char* query) { require_sql(sqlite3_exec(handle.get(), query, nullptr, nullptr, nullptr)); }
    void begin() {
        // An uncommitted transaction is rolled back when the handle closes.
        exec("BEGIN IMMEDIATE;"
             "CREATE TABLE IF NOT EXISTS metadata (name TEXT PRIMARY KEY, value TEXT NOT NULL);"
             "CREATE TABLE IF NOT EXISTS words (reading TEXT NOT NULL, word TEXT NOT NULL,"
             " seed INTEGER NOT NULL DEFAULT 0, weight INTEGER NOT NULL DEFAULT 0,"
             " uses INTEGER NOT NULL DEFAULT 0, history INTEGER NOT NULL DEFAULT 0,"
             " PRIMARY KEY(reading,word), CHECK(uses BETWEEN 0 AND 1000000000),"
             " CHECK(seed BETWEEN 0 AND 1000000000),CHECK(weight BETWEEN 0 AND 1000000000)) WITHOUT ROWID;"
             "CREATE INDEX IF NOT EXISTS learned ON words(reading,word,uses) WHERE uses>0;"
             "CREATE INDEX IF NOT EXISTS texts ON words(word);"
             // An inferred candidate need not exist in words. Keep its local
             // preference independently of seed replacement and count merges.
             "CREATE TABLE IF NOT EXISTS word_feedback (reading TEXT NOT NULL, word TEXT NOT NULL,"
             " mode INTEGER NOT NULL DEFAULT 0 CHECK(mode BETWEEN 0 AND 3),"
             " corrections INTEGER NOT NULL DEFAULT 0 CHECK(corrections BETWEEN 0 AND 1000000000),"
             " reset INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(reading,word)) WITHOUT ROWID;"
             "INSERT OR IGNORE INTO metadata VALUES('feedback',1);"
             "CREATE TABLE IF NOT EXISTS recent_use (reading TEXT NOT NULL, word TEXT NOT NULL,"
             " day INTEGER NOT NULL CHECK(day>=0), amount REAL NOT NULL CHECK(amount>=0),"
             " PRIMARY KEY(reading,word)) WITHOUT ROWID;"
             "CREATE TRIGGER IF NOT EXISTS forget_recent AFTER DELETE ON words BEGIN "
             " DELETE FROM recent_use WHERE reading=OLD.reading AND word=OLD.word; END;"
             "CREATE TRIGGER IF NOT EXISTS reset_recent AFTER UPDATE OF uses ON words WHEN NEW.uses=0 BEGIN "
             " DELETE FROM recent_use WHERE reading=NEW.reading AND word=NEW.word; END;"
             "INSERT OR IGNORE INTO metadata VALUES('recency',1);"
             "INSERT OR IGNORE INTO metadata VALUES('revision',1);"
             "INSERT OR IGNORE INTO metadata VALUES('usage',1);");
    }
    void publish() { exec("UPDATE metadata SET value=value+1 WHERE name='revision'; COMMIT;"); }
};
struct Statement {
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> handle{nullptr, sqlite3_finalize};
    Statement(Database& db, const char* sql) {
        sqlite3_stmt* raw = nullptr;
        const auto rc = sqlite3_prepare_v2(db.handle.get(), sql, -1, &raw, nullptr);
        handle.reset(raw);
        require_sql(rc);
    }
    void bind(int index, const std::string& value) {
        require_sql(sqlite3_bind_text(handle.get(), index, value.c_str(), -1, SQLITE_TRANSIENT));
    }
    void bind(int index, Count value) {
        require_sql(sqlite3_bind_int64(handle.get(), index, static_cast<sqlite3_int64>(value)));
    }
    void bind_recent(RecentUse use) {
        if (!std::isfinite(use.count) || use.count < 0) throw std::runtime_error("invalid recent usage");
        bind(3, use.day);
        require_sql(sqlite3_bind_double(handle.get(), 4, use.count));
    }
    RecentUse recent(int index) const {
        return {number(index),sqlite3_column_double(handle.get(), index + 1)};
    }
    void key(const UserKey& k) { bind(1, k.first); bind(2, k.second); }
    bool row() {
        const auto rc = sqlite3_step(handle.get());
        if (rc == SQLITE_ROW) return true;
        if (rc != SQLITE_DONE) require_sql(rc);
        return false;
    }
    void reset() { require_sql(sqlite3_reset(handle.get())); }
    void run() { if (row()) throw std::runtime_error("unexpected dictionary row"); reset(); }
    Count number(int index) const { return static_cast<Count>(sqlite3_column_int64(handle.get(), index)); }
    std::string text(int index) const {
        const auto result = sqlite3_column_text(handle.get(), index);
        if (!result) throw std::runtime_error("invalid dictionary field");
        return reinterpret_cast<const char*>(result);
    }
};
std::string property(Database& db, const std::string& name) {
    Statement statement(db, "SELECT value FROM metadata WHERE name=?");
    statement.bind(1, name);
    return statement.row() ? statement.text(0) : std::string{};
}
void set_property(Database& db, const std::string& name, const std::string& value) {
    Statement statement(db, "INSERT OR REPLACE INTO metadata VALUES(?,?)");
    statement.bind(1,name); statement.bind(2,value); statement.run();
}
UserDictionary counts(Database& db) {
    UserDictionary users;
    Statement read(db, "SELECT reading,word,uses FROM words WHERE uses>0 ORDER BY reading,word");
    while (read.row()) {
        auto reading = read.text(0), text = read.text(1);
        validate_text(text);
        if (read.number(2) > 1000000000 || normalize_pronunciation(reading) != reading)
            throw std::runtime_error("invalid learned reading or selection count");
        users.emplace_hint(users.end(), UserKey{std::move(reading),std::move(text)}, read.number(2));
    }
    return users;
}
void import_weights(Database& db, const Lexicon& lexicon, bool seed, bool history) {
    Statement write(db, seed ?
        "INSERT INTO words(reading,word,seed) VALUES(?,?,?) ON CONFLICT(reading,word) DO UPDATE SET seed=excluded.seed" :
        "INSERT INTO words(reading,word,weight,history) VALUES(?,?,?,?) ON CONFLICT(reading,word) DO UPDATE SET "
        "weight=max(weight,excluded.weight),history=max(history,excluded.history)");
    for (const auto& entry : lexicon.entries()) {
        write.bind(1,entry.pronunciation); write.bind(2,entry.text); write.bind(3,entry.weight);
        if (!seed) write.bind(4,history);
        write.run();
    }
}
void import_counts(Database& db, const UserDictionary& users) {
    Statement write(db, "INSERT INTO words(reading,word,uses) VALUES(?,?,?) "
        "ON CONFLICT(reading,word) DO UPDATE SET uses=max(uses,excluded.uses)");
    for (const auto& item : users) {
        write.key(item.first); write.bind(3,item.second); write.run();
    }
}
std::string fingerprint(const Path& path) {
    std::ifstream input(path,std::ios::binary);
    if (!input) throw std::runtime_error("cannot read installed dictionary");
    std::array<char,16384> bytes;
    Count hash = 14695981039346656037ULL;
    while (input.read(bytes.data(),bytes.size()) || input.gcount()) {
        for (std::streamsize i = 0; i < input.gcount(); ++i)
            hash = (hash ^ static_cast<unsigned char>(bytes[i])) * 1099511628211ULL;
    }
    if (input.bad()) throw std::runtime_error("failed to read installed dictionary");
    return std::to_string(hash);
}
void retire_legacy_workers(const Path& legacy, const Path& database) {
    // Transfer the existing encrypted settings without accessing the token.
    // Old workers stop when the settings file disappears. Only the user's
    // explicitly enabled cloud service can be restarted by the settings app.
    auto old_settings = legacy; old_settings += L".sync.settings";
    auto settings = database; settings += L".sync.settings";
    if (std::filesystem::exists(old_settings) && !std::filesystem::exists(settings)) {
        UserStore config_lock(old_settings,1000);
        if (!MoveFileExW(old_settings.c_str(),settings.c_str(),MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("cannot transfer existing sync settings");
    }

    auto marker = legacy; marker += L".local-sync.enabled";
    if (std::filesystem::exists(marker)) {
        auto retired = legacy; retired += L".local-sync.retired";
        if (!MoveFileExW(marker.c_str(), retired.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("cannot retire legacy local sync");
    }
    // Only retire the scheduled command belonging to this exact profile.
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,
        KEY_QUERY_VALUE | KEY_SET_VALUE,&key) != ERROR_SUCCESS) return;
    wchar_t command[4096]{};
    DWORD bytes = sizeof(command), type = 0;
    const auto suffix = L" --local-background --user \"" + legacy.wstring() + L"\"";
    if (RegQueryValueExW(key,L"PrivatePinyinLocalSync",nullptr,&type,reinterpret_cast<BYTE*>(command),&bytes)
        == ERROR_SUCCESS && type == REG_SZ && bytes < sizeof(command) &&
        std::wstring(command).find(suffix) != std::wstring::npos)
        RegDeleteValueW(key,L"PrivatePinyinLocalSync");
    const auto cloud_suffix = L" --background --user \"" + legacy.wstring() + L"\"";
    bytes = sizeof(command);
    if (RegQueryValueExW(key,L"PrivatePinyinSync",nullptr,&type,reinterpret_cast<BYTE*>(command),&bytes)
        == ERROR_SUCCESS && type == REG_SZ && bytes < sizeof(command) &&
        std::wstring(command).find(cloud_suffix) != std::wstring::npos)
        RegDeleteValueW(key,L"PrivatePinyinSync");
    RegCloseKey(key);
}
} // namespace

bool unified_path(const Path& path) { return path.extension() == L".db"; }

void prepare_dictionary(const Path& path, const Path& seed) {
    const auto version = fingerprint(seed);
    const auto root = path.parent_path();
    const auto legacy = root / L"words.user.tsv";
    auto current = [&](Database& db) {
        return property(db,"seed") == version && property(db,"unified") == "1" &&
            property(db,"feedback") == "1" && property(db,"recency") == "1";
    };
    if (std::filesystem::exists(path) && std::filesystem::file_size(path)) {
        Database db(path);
        if (current(db)) {
            if (std::filesystem::exists(root / L"words.user.tsv.local-sync.enabled") ||
                std::filesystem::exists(root / L"words.user.tsv.sync.settings"))
                retire_legacy_workers(legacy,path);
            return;
        }
    }
    UserStore lock(path,1000);
    Database db(path,true);
    db.begin();
    if (current(db)) { db.exec("COMMIT"); return; }
    if (property(db,"seed") != version) {
        Lexicon bundled; bundled.load(seed);
        db.exec("UPDATE words SET seed=0 WHERE seed>0");
        import_weights(db,bundled,true,false);
        db.exec("DELETE FROM words WHERE seed=0 AND weight=0 AND uses=0");
        set_property(db,"seed",version);
    }
    std::unique_ptr<UserStore> old_writer, old_main, old_aux;
    const bool migrate = property(db,"unified").empty();
    if (migrate) {
        const auto main = root / L"main.tsv";
        const auto aux = root / L"dictionaries";
        if (std::filesystem::exists(legacy)) old_writer = std::make_unique<UserStore>(legacy,1000);
        if (std::filesystem::exists(main)) {
            old_main = std::make_unique<UserStore>(main,1000);
            import_weights(db,read_dictionary_file(main).lexicon,false,true);
            // Legacy main.tsv included a copy of the installed seed.
            db.exec("UPDATE words SET history=0,weight=CASE WHEN weight<=seed THEN 0 ELSE weight END WHERE seed>0 AND history=1");
        }
        if (std::filesystem::exists(aux)) {
            old_aux = std::make_unique<UserStore>(aux / L".lexicon-manager",1000);
            for (const auto& file : DictionaryManager(aux).list()) if (file.enabled)
                import_weights(db,read_dictionary_file(file.path).lexicon,false,false);
        }
        if (old_writer) import_counts(db,read_user_dictionary(legacy));
        set_property(db,"unified","1");
    }
    db.publish();
    if (migrate) retire_legacy_workers(legacy,path);
}

DictionaryTotals dictionary_totals(const Path& path) {
    Database db(path);
    Statement query(db,"SELECT count(DISTINCT word),count(*),coalesce(sum(uses),0) FROM words");
    if (!query.row()) throw std::runtime_error("cannot read dictionary totals");
    return {query.number(0),query.number(1),query.number(2)};
}
Count dictionary_revision(const Path& path, Count* usage) {
    Database db(path);
    Statement version(db, "SELECT value,coalesce((SELECT value FROM metadata WHERE name='usage'),0) "
        "FROM metadata WHERE name='revision'");
    if (!version.row() || !version.number(0)) throw std::runtime_error("invalid dictionary revision");
    if (usage) *usage = version.number(1);
    return version.number(0);
}
Count record_selections(const Path& path, const UserDictionary& delta, const UserDictionary& corrections,
                        const RecentMap& recent) {
    UserStore writer(path,100);
    Database db(path,true);
    db.exec("BEGIN IMMEDIATE");
    const auto previous = std::stoull(property(db,"usage"));
    Statement known(db,"SELECT 1 FROM words WHERE word=? LIMIT 1");
    Statement learn(db,"INSERT INTO words(reading,word,uses) VALUES(?,?,?) "
        "ON CONFLICT(reading,word) DO UPDATE SET uses=min(1000000000,uses+excluded.uses)");
    Statement correct(db,"INSERT INTO word_feedback(reading,word,corrections) VALUES(?,?,?) "
        "ON CONFLICT(reading,word) DO UPDATE SET corrections=min(1000000000,corrections+excluded.corrections)");
    Statement last(db,"SELECT day,amount FROM recent_use WHERE reading=? AND word=?");
    Statement activity(db,"INSERT OR REPLACE INTO recent_use(reading,word,day,amount) VALUES(?,?,?,?)");
    Count added = 0;
    for (const auto& item : delta) {
        validate_text(item.first.second);
        if (normalize_pronunciation(item.first.first) != item.first.first || !item.second || item.second>1000000000)
            throw std::runtime_error("invalid dictionary selection");
        known.bind(1,item.first.second);
        if (!known.row()) ++added;
        known.reset();
        learn.key(item.first); learn.bind(3,item.second); learn.run();
        // Merge the original selection days even when an earlier write was
        // deferred. Restoring a backup or syncing uses save_counts instead.
        last.key(item.first);
        auto aggregate = last.row() ? last.recent(0) : RecentUse{};
        last.reset();
        const auto added_use = recent.find(item.first);
        aggregate.merge(added_use == recent.end() ? RecentUse{ranking_day(),static_cast<double>(item.second)}
                                                  : added_use->second);
        activity.key(item.first); activity.bind_recent(aggregate); activity.run();
        const auto adjusted = corrections.find(item.first);
        if (adjusted != corrections.end()) {
            correct.key(item.first); correct.bind(3,std::min(item.second,adjusted->second)); correct.run();
        }
    }
    db.exec("UPDATE metadata SET value=value+1 WHERE name='usage'; COMMIT");
    try { add_vocabulary_growth(vocabulary_growth_path(path),local_statistics_date(),added); }
    catch (...) {} // A statistics failure cannot roll back a committed selection.
    return previous;
}
FeedbackMap dictionary_feedback(const Path& path) {
    FeedbackMap result;
    Database db(path);
    Statement read(db,"SELECT reading,word,mode,corrections,reset FROM word_feedback");
    while (read.row()) {
        UserKey key{read.text(0),read.text(1)};
        validate_text(key.second);
        if (normalize_pronunciation(key.first) != key.first) throw std::runtime_error("invalid feedback reading");
        result.emplace(std::move(key), WordFeedback{static_cast<WordPreference>(read.number(2)),read.number(3),read.number(4)!=0});
    }
    Statement activity(db,"SELECT reading,word,day,amount FROM recent_use");
    while (activity.row()) {
        const auto use = activity.recent(2);
        if (!std::isfinite(use.count) || use.count < 0) throw std::runtime_error("invalid recent usage");
        result[{activity.text(0),activity.text(1)}].recent = use;
    }
    return result;
}
void change_candidate(const Path& path, const UserKey& key, CandidateAction action) {
    if (!unified_path(path) || normalize_pronunciation(key.first) != key.first)
        throw std::invalid_argument("expected a canonical dictionary candidate");
    validate_text(key.second);
    UserStore writer(path, 1000);
    Database db(path,true);
    db.begin();
    if (action == CandidateAction::erase) {
        // Validate again inside the transaction. A stale menu cannot delete a
        // word that has since become part of the bundled vocabulary.
        Statement remove(db,"DELETE FROM words WHERE reading=? AND word=? AND seed=0");
        remove.key(key); remove.run();
        if (sqlite3_changes(db.handle.get()) != 1) throw std::runtime_error("not a custom word");
        Statement forget(db,"DELETE FROM word_feedback WHERE reading=? AND word=?");
        forget.key(key); forget.run();
    } else if (action == CandidateAction::reset) {
        Statement clear(db,"UPDATE words SET uses=0 WHERE reading=? AND word=?");
        clear.key(key); clear.run();
        Statement trim(db,"DELETE FROM words WHERE reading=? AND word=? AND seed=0 AND weight=0");
        trim.key(key); trim.run();
        Statement reset(db,"INSERT OR REPLACE INTO word_feedback(reading,word,reset) VALUES(?,?,1)");
        reset.key(key); reset.run();
    } else {
        auto mode = WordPreference::normal;
        if (action == CandidateAction::pin) {
            Statement previous(db,"UPDATE word_feedback SET mode=0 WHERE reading=? AND mode=1");
            previous.bind(1,key.first); previous.run();
            mode = WordPreference::pinned;
        } else if (action == CandidateAction::demote) mode = WordPreference::demoted;
        else if (action == CandidateAction::hide) mode = WordPreference::hidden;
        else if (action != CandidateAction::restore) throw std::invalid_argument("unknown candidate action");
        Statement change(db,"INSERT INTO word_feedback(reading,word,mode) VALUES(?,?,?) "
            "ON CONFLICT(reading,word) DO UPDATE SET mode=excluded.mode");
        change.key(key); change.bind(3,static_cast<Count>(mode)); change.run();
    }
    db.exec("DELETE FROM word_feedback WHERE mode=0 AND corrections=0 AND reset=0");
    // Only deletion can change the static vocabulary. A popup action should
    // normally refresh counts and preferences without reloading the seed.
    if (action == CandidateAction::erase) db.publish();
    else db.exec("UPDATE metadata SET value=value+1 WHERE name='usage'; COMMIT");
}
Lexicon dictionary_words(const Path& path, bool phrase_history) {
    Database db(path);
    Statement read(db,"SELECT word,reading,max(seed,weight),history,seed=0 FROM words WHERE seed>0 OR weight>0 ORDER BY history");
    Lexicon result;
    std::size_t first = 0;
    while (read.row()) {
        result.add({read.text(0),read.text(1),read.number(2),read.number(4)!=0});
        if (!read.number(3)) ++first;
    }
    if (phrase_history) result.index_merged_phrases(first);
    return result;
}
UserDictionary dictionary_counts(const Path& path) {
    if (!std::filesystem::exists(path)) return {};
    Database db(path); return counts(db);
}
Count save_counts(const Path& path, const UserDictionary& users) {
    Database db(path,true);
    db.begin();
    const auto old = counts(db);
    Statement update(db,"INSERT INTO words(reading,word,uses) VALUES(?,?,?) "
        "ON CONFLICT(reading,word) DO UPDATE SET uses=excluded.uses");
    Statement known(db,"SELECT 1 FROM words WHERE word=? LIMIT 1");
    Count added = 0;
    for (const auto& item : users) {
        const auto found = old.find(item.first);
        if (found != old.end() && found->second == item.second) continue;
        validate_text(item.first.second);
        if (normalize_pronunciation(item.first.first) != item.first.first || !item.second || item.second>1000000000)
            throw std::runtime_error("invalid dictionary selection");
        if (found == old.end()) {
            known.bind(1,item.first.second); if (!known.row()) ++added;
            known.reset();
        }
        update.key(item.first); update.bind(3,item.second); update.run();
    }
    Statement clear(db,"UPDATE words SET uses=0 WHERE reading=? AND word=?");
    Statement erase(db,"DELETE FROM words WHERE reading=? AND word=? AND seed=0 AND weight=0");
    Statement forget(db,"UPDATE word_feedback SET corrections=0 WHERE reading=? AND word=?");
    for (const auto& item : old) if (!users.count(item.first)) {
        forget.key(item.first); forget.run();
        clear.key(item.first); clear.run();
        erase.key(item.first); erase.run();
    }
    db.exec("DELETE FROM word_feedback WHERE mode=0 AND corrections=0 AND reset=0;"
            "UPDATE metadata SET value=value+1 WHERE name='usage'; COMMIT");
    return added;
}

void edit_dictionary(const Path& path, Entry word, bool remove) {
    word.pronunciation = normalize_pronunciation(word.pronunciation);
    validate_text(word.text);
    if (!remove && (!word.weight || word.weight > 1000000000)) throw std::runtime_error("invalid word weight");
    UserStore lock(path,1000);
    Database db(path,true); db.begin();
    Statement edit(db,remove ? "DELETE FROM words WHERE reading=? AND word=?" :
        "INSERT INTO words(reading,word,weight) VALUES(?,?,?) ON CONFLICT(reading,word) DO UPDATE SET weight=excluded.weight");
    edit.bind(1,word.pronunciation); edit.bind(2,word.text);
    if (!remove) edit.bind(3,word.weight);
    edit.run();
    if (remove) {
        Statement forget(db,"DELETE FROM word_feedback WHERE reading=? AND word=? AND mode!=3");
        forget.key({word.pronunciation,word.text}); forget.run();
    }
    db.publish();
}

constexpr auto export_header = "# private-pinyin unified dictionary v1: text, reading, weight, selections, history";
std::size_t import_dictionary(const Path& path, const Path& source) {
    std::ifstream file(source,std::ios::binary);
    std::string header;
    if (!std::getline(file,header)) throw std::runtime_error("cannot read import file");
    if (!header.empty() && header.back()=='\r') header.pop_back();
    UserStore lock(path,1000);
    Database db(path,true); db.begin();
    std::size_t count = 0;
    if (header == export_header) {
        Statement insert(db,"INSERT INTO words(reading,word,weight,uses,history) VALUES(?,?,?,?,?) "
            "ON CONFLICT(reading,word) DO UPDATE SET weight=max(weight,excluded.weight),"
            "uses=max(uses,excluded.uses),history=max(history,excluded.history)");
        for (std::string line; std::getline(file,line);) {
            if (!line.empty() && line.back()=='\r') line.pop_back();
            std::istringstream fields(line);
            std::string text,reading;
            if (!std::getline(fields,text,'\t') || !std::getline(fields,reading,'\t'))
                throw std::runtime_error("invalid dictionary export");
            validate_text(text);
            insert.bind(1,normalize_pronunciation(reading)); insert.bind(2,text);
            std::array<Count,3> values{};
            for (auto& value : values) {
                std::string field;
                if (!std::getline(fields,field,'\t') || field.empty() || field.find_first_not_of("0123456789")!=std::string::npos ||
                    (value=std::stoull(field)) > 1000000000) throw std::runtime_error("invalid dictionary number");
            }
            if (!fields.eof() || values[2]>1 || (!values[0] && !values[1])) throw std::runtime_error("invalid dictionary metadata");
            insert.bind(3,values[0]); insert.bind(4,values[1]); insert.bind(5,values[2]); insert.run(); ++count;
        }
        if (file.bad()) throw std::runtime_error("incomplete dictionary import");
    } else if (header.find("private-pinyin user dictionary") != std::string::npos) {
        const auto learned = read_personal_dictionary_file(source);
        import_counts(db,learned.users); count=learned.users.size();
    } else {
        const auto words = read_dictionary_file(source);
        import_weights(db,words.lexicon,false,false); count=words.lexicon.size();
    }
    db.publish();
    return count;
}
std::size_t export_dictionary(const Path& path, const Path& target, bool overwrite) {
    if (target.extension()!=L".tsv" || (std::filesystem::exists(target) && std::filesystem::equivalent(path,target)))
        throw std::runtime_error("choose a separate .tsv file");
    Database db(path);
    Statement read(db,"SELECT word,reading,max(seed,weight),uses,history FROM words ORDER BY reading,word");
    std::ostringstream output;
    output << export_header << '\n';
    std::size_t count = 0;
    while (read.row()) {
        output << read.text(0) << '\t' << read.text(1) << '\t' << read.number(2) << '\t'
            << read.number(3) << '\t' << read.number(4) << '\n';
        ++count;
    }
    publish_dictionary_file(target,output.str(),overwrite);
    return count;
}
}
