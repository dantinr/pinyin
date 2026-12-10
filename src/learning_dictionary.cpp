#include "pinyin/learning_dictionary.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <stdexcept>

namespace pinyin {
std::filesystem::path ime_learning_flag(const std::filesystem::path& user_path) {
    auto flag = user_path; flag += L".ime-learning.disabled"; return flag;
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
    : main_(main_dictionary_path(user_path)),
      supplementary_(user_path.empty() ? std::filesystem::path{} : user_path.parent_path() / L"dictionaries"),
      user_path_(std::move(user_path)) {
    bundled_.load(base_path); base_ = bundled_; active_ = base_;
}
Lexicon LearningDictionary::merged(const UserDictionary& users) const {
    auto lexicon = base_;
    for (const auto& word : users) lexicon.add({word.first.second, word.first.first, 1});
    return lexicon;
}
void LearningDictionary::refresh() {
    const bool main_changed = main_.refresh(), supplementary_changed = supplementary_.refresh();
    if (main_changed || supplementary_changed) {
        base_ = supplementary_.merged(main_.merged(bundled_));
        active_ = merged(users_);
    }
    enabled_ = ime_learning_enabled(user_path_);
    if (!enabled_) {
        if (!users_.empty()) active_ = base_;
        users_.clear(); pending_.clear(); available_ = true; return;
    }
    try {
        UserDictionary users;
        if (pending_.empty()) users = read_user_dictionary(user_path_);
        else {
            const auto include_pending = [&](UserDictionary& snapshot) {
                for (const auto& word : pending_) {
                    auto& count = snapshot[word.first];
                    count += std::min<std::uint64_t>(word.second, 1000000000 - count);
                }
            };
            try {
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
        if (!same_words) active_ = merged(users);
        users_ = std::move(users);
        available_ = pending_.empty();
    } catch (const std::exception&) {
        available_ = false;
    }
}
bool LearningDictionary::remember(const InputResult& result) noexcept {
    try {
        if (!ime_learning_enabled(user_path_)) { refresh(); return false; }
        if (!learnable(result)) return false;
        UserDictionary confirmed;
        Candidate word; word.text = result.text; word.pronunciation = result.pronunciation;
        learn(confirmed, word);
        for (const auto& selected : result.words) {
            if (selected.pronunciation.find(' ') == std::string::npos) continue;
            word.text = selected.text; word.pronunciation = selected.pronunciation;
            learn(confirmed, word);
        }
        for (const auto& selected : confirmed) {
            word.text = selected.first.second; word.pronunciation = selected.first.first;
            if (!users_.count(selected.first)) active_.add({word.text, word.pronunciation, 1});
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
