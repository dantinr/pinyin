#include "pinyin/learning_dictionary.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <stdexcept>

namespace pinyin {
std::filesystem::path ime_learning_flag(const std::filesystem::path& user_path) {
    auto flag = settings_prefix(user_path); flag += L".ime-learning.disabled"; return flag;
}
bool ime_learning_enabled(const std::filesystem::path& user_path) {
    if (user_path.empty()) return false;
    const auto attributes = GetFileAttributesW(ime_learning_flag(user_path).c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES) return false;
    const auto error = GetLastError();
    // A missing setting uses the default. An unreadable setting must not bypass
    // an explicit opt-out and start saving personal words.
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}
void set_ime_learning(const std::filesystem::path& user_path, bool enabled) {
    if (user_path.empty()) throw std::runtime_error("user dictionary path is unavailable");
    const auto flag = ime_learning_flag(user_path);
    if (enabled) { std::filesystem::remove(flag); return; }
    std::filesystem::create_directories(flag.parent_path());
    const auto file = CreateFileW(flag.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot disable local IME learning");
    CloseHandle(file);
}
namespace {
bool learnable(const InputResult& result) {
    if (result.action != InputAction::commit || result.pronunciation.empty()) return false;
    validate_text(result.text);
    // Candidate confirmation supplies the reading, including custom phrases and
    // mixed text. Raw Enter submissions have no reading and never reach here.
    normalize_pronunciation(result.pronunciation);
    return true;
}
}
LearningDictionary::LearningDictionary(const std::filesystem::path& base_path, std::filesystem::path user_path)
    : seed_(base_path), user_path_(std::move(user_path)) {
    if (unified_path(user_path_)) {
        try {
            prepare_dictionary(user_path_, seed_);
            enabled_ = ime_learning_enabled(user_path_);
            revision_ = dictionary_revision(user_path_);
            base_ = dictionary_words(user_path_,enabled_);
        } catch (const std::exception&) {
            revision_ = 0; available_ = false;
            base_.load(seed_);
        }
    } else base_.load(seed_); // Standalone TSV sessions have no adjacent dictionaries.
    active_ = base_;
}
Lexicon LearningDictionary::merged(const UserDictionary& users) const {
    auto lexicon = base_;
    for (const auto& word : users) lexicon.add({word.first.second, word.first.first, 1, true});
    return lexicon;
}
void LearningDictionary::refresh() {
    active_.set_ranking_day(ranking_day());
    const bool enabled = ime_learning_enabled(user_path_);
    if (!enabled) {
        if (enabled_) {
            base_.clear_phrase_history();
            active_ = base_;
        }
        users_.clear(); pending_.clear(); pending_corrections_.clear(); pending_recent_.clear();
        usage_revision_ = 0;
        enabled_ = false;
    }
    std::uint64_t usage = 0;
    try {
        if (unified_path(user_path_)) {
            if (!revision_) prepare_dictionary(user_path_,seed_);
            const auto revision = dictionary_revision(user_path_, &usage);
            if (revision != revision_ || enabled != enabled_) {
                base_ = dictionary_words(user_path_,enabled);
                active_ = merged(users_);
                revision_ = revision;
                usage_revision_ = 0;
            }
            // remember() already added this delta to the in-memory candidates.
            // Reload counts only when another process changed them in between.
            if (enabled && !pending_.empty()) {
                try {
                    const auto previous = record_selections(user_path_,pending_,pending_corrections_,pending_recent_);
                    pending_.clear(); pending_corrections_.clear(); pending_recent_.clear();
                    usage = previous + 1;
                    if (usage_revision_ == previous) usage_revision_ = usage;
                } catch (const std::exception&) {
                    available_ = false;
                }
            }
            if (enabled && pending_.empty() && usage && usage_revision_ == usage) {
                enabled_ = true; available_ = true; return;
            }
        }
        enabled_ = enabled;
        if (!enabled_) { available_ = true; return; }
        UserDictionary users;
        if (pending_.empty()) users = read_user_dictionary(user_path_);
        else {
            const auto include_pending = [&](UserDictionary& snapshot) {
                for (const auto& word : pending_) {
                    auto& count = snapshot[word.first];
                    count += std::min<std::uint64_t>(word.second, 1000000000 - count);
                }
            };
            if (unified_path(user_path_)) {
                users = read_user_dictionary(user_path_);
                include_pending(users);
            } else try {
                UserStore store(user_path_, 100);
                users = store.load();
                include_pending(users);
                store.save(users);
                pending_.clear();
            } catch (const std::exception&) {
                // Publishing needs the writer lock; reading the last complete
                // snapshot does not. Keep new words visible even while a local
                // save is queued behind another application or the sync worker.
                users = read_user_dictionary(user_path_);
                include_pending(users);
            }
        }
        // The index contains the personal keys. Ranking reads their current
        // counts from users_, so another selection needs no index rebuild.
        const bool same_words = users.size() == users_.size() &&
            std::equal(users.begin(), users.end(), users_.begin(),
                [](const auto& a, const auto& b) { return a.first == b.first; });
        if (!same_words || temporary_pins_) active_ = merged(users);
        if (unified_path(user_path_)) {
            auto feedback = dictionary_feedback(user_path_);
            for (const auto& entry : pending_corrections_)
                feedback[entry.first].corrections += entry.second;
            for (const auto& entry : pending_recent_)
                feedback[entry.first].recent.merge(entry.second);
            const auto stored = active_.size();
            active_.set_ranking_day(ranking_day());
            active_.set_feedback(std::move(feedback));
            temporary_pins_ = active_.size() != stored;
        }
        users_ = std::move(users);
        usage_revision_ = usage;
        available_ = pending_.empty();
    } catch (const std::exception&) {
        available_ = false;
    }
}
bool LearningDictionary::change(const UserKey& key, CandidateAction action) noexcept {
    try {
        if (!unified_path(user_path_) || !ime_learning_enabled(user_path_)) return false;
        refresh();
        if (!enabled_ || !available_) return false;
        change_candidate(user_path_, key, action);
        refresh();
        return available_;
    } catch (const std::exception&) { return false; }
}
bool LearningDictionary::remember(const InputResult& result) noexcept {
    try {
        if (!ime_learning_enabled(user_path_)) { refresh(); return false; }
        if (!learnable(result) || (unified_path(user_path_) && !revision_)) return false;
        UserDictionary confirmed;
        Candidate word; word.text = result.text; word.pronunciation = result.pronunciation;
        learn(confirmed, word);
        for (const auto& selected : result.words) {
            if (selected.pronunciation.find(' ') == std::string::npos) continue;
            word.text = selected.text; word.pronunciation = selected.pronunciation;
            learn(confirmed, word);
        }
        const RecentUse use{ranking_day(),1.0};
        for (const auto& selected : confirmed) {
            word.text = selected.first.second; word.pronunciation = selected.first.first;
            if (!users_.count(selected.first)) {
                active_.add({word.text, word.pronunciation, 1, true});
                if (temporary_pins_) usage_revision_ = 0; // May have confirmed a previously virtual word.
            }
            if (unified_path(user_path_)) {
                pending_recent_[selected.first].merge(use);
                active_.record_recent(selected.first,use);
                if (result.corrections.count(selected.first)) {
                    learn(pending_corrections_, word);
                    active_.record_correction(selected.first);
                }
            }
            learn(pending_, word);
            learn(users_, word);
        }
        refresh();
        return available_;
    } catch (const std::exception&) {
        available_ = false; return false; // A dictionary failure must never prevent typing.
    }
}
}
