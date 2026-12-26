#pragma once
#include "pinyin/input_session.hpp"
#include "pinyin/user_store.hpp"
#include "pinyin/dictionary_manager.hpp"
#include "pinyin/unified_dictionary.hpp"
#include "pinyin/user_data.hpp"

namespace pinyin {
// Local learning is on unless this explicit opt-out marker exists.
std::filesystem::path ime_learning_flag(const std::filesystem::path& user_path);
bool ime_learning_enabled(const std::filesystem::path& user_path);
void set_ime_learning(const std::filesystem::path& user_path, bool enabled);

// Uses short read/merge/write transactions so different applications share words.
// Only remember a confirmed result after the application accepted its text.
class LearningDictionary {
public:
    LearningDictionary(const std::filesystem::path& base_path, std::filesystem::path user_path);
    void refresh();
    bool change(const UserKey& key, CandidateAction action) noexcept;
    bool remember(const InputResult& result) noexcept;
    const Lexicon& lexicon() const noexcept { return active_; }
    const UserDictionary& users() const noexcept { return users_; }
    bool enabled() const noexcept { return enabled_; }
    bool available() const noexcept { return available_; }
private:
    Lexicon base_, active_;
    std::filesystem::path seed_;
    std::uint64_t revision_ = 0, usage_revision_ = 0;
    UserDictionary users_, pending_, pending_corrections_;
    RecentMap pending_recent_;
    std::filesystem::path user_path_;
    bool enabled_ = false;
    bool available_ = true;
    bool temporary_pins_ = false;
    Lexicon merged(const UserDictionary& users) const;
};
}
