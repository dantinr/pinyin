#pragma once
#include "pinyin/lexicon.hpp"

namespace pinyin {
enum class InputKey { letter, separator, backspace, delete_forward, left, right, home, end,
                      previous, next, page_previous, page_next, space, enter, escape, digit };
enum class InputAction { pass, update, commit, cancel };
struct InputResult {
    InputAction action = InputAction::pass;
    std::string text;
    // Nonempty only for a completely confirmed candidate selection.
    std::string pronunciation;
    std::vector<Entry> words;
    std::set<UserKey> corrections; // Non-first choices, counted only after a successful commit.
};

// Short-lived preferences for consecutive, successful IME commits in one
// focused field. Text obtained from the host is only compared, never stored.
class SessionPairs {
public:
    UserDictionary begin(std::string_view preceding);
    void finish(const InputResult& result, bool ends_phrase);
    void clear() noexcept;
private:
    struct Pair { std::string left; UserKey right; bool corrected; };
    std::vector<Pair> pairs_;
    std::string previous_;
    bool active_ = false;
};

// Platform-independent composition state. No persistence or application text access.
class InputSession {
public:
    static constexpr std::size_t page_size = 9;
    static constexpr std::size_t recommendation_limit = 15;
    InputResult handle(InputKey key, char value, const Lexicon& lexicon, const UserDictionary& users = {});
    InputResult select(std::size_t index, const Lexicon& lexicon, const UserDictionary& users = {});
    // Confirm the highlighted candidate and the remaining segments before a
    // punctuation key. An unconvertible remainder is preserved without learning.
    InputResult confirm_remaining(const Lexicon& lexicon, const UserDictionary& users = {});
    void refresh_candidates(const Lexicon& lexicon, const UserDictionary& users = {}, bool preserve_selection = true);
    void clear() noexcept;
    void set_preceding_text(std::string_view text, UserDictionary adjacent = {});
    const std::string& raw() const noexcept { return raw_; }
    std::string confirmed_text() const;
    std::string preedit() const { return confirmed_text() + raw_; }
    std::size_t spelling_size() const noexcept;
    const std::vector<Candidate>& candidates() const noexcept { return candidates_; }
    std::size_t cursor() const noexcept { return cursor_; }
    std::size_t selected() const noexcept { return selected_; }
    std::size_t page() const noexcept { return selected_ / page_size; }
    bool empty() const noexcept { return raw_.empty() && segments_.empty(); }
    // Uppercase letters or digits without a matching candidate start editable literal text, without learning.
    bool literal() const noexcept { return literal_; }
private:
    struct Segment { Candidate word; std::string spelling; bool corrected; };
    std::vector<Segment> segments_;
    std::string raw_;
    std::string preceding_; // Transient, for this composition only.
    UserDictionary adjacent_;
    std::vector<Candidate> candidates_;
    std::size_t cursor_ = 0;
    std::size_t selected_ = 0;
    bool literal_ = false;
    void refresh(const Lexicon& lexicon, const UserDictionary& users);
    void undo_segment();
    std::string confirmed_pronunciation() const;
    InputResult commit_confirmed();
};
}
