#include "pinyin/input_session.hpp"
#include <algorithm>
#include <stdexcept>

namespace pinyin {
void SessionPairs::clear() noexcept {
    active_ = false;
    previous_.clear();
    pairs_.clear();
}
UserDictionary SessionPairs::begin(std::string_view preceding) {
    active_ = true;
    const auto left = preceding_han(preceding);
    const auto matches = [&](const std::string& value) {
        return !value.empty() && left.size() >= value.size() && left.substr(left.size() - value.size()) == value;
    };
    // A moved caret, punctuation, or another application edit breaks adjacency.
    if (!matches(previous_)) previous_.clear();
    UserDictionary choices;
    for (const auto& pair : pairs_) if (matches(pair.left)) choices[pair.right] += pair.corrected ? 2 : 1;
    return choices;
}
void SessionPairs::finish(const InputResult& result, bool ends_phrase) {
    if (!active_ || result.action != InputAction::commit || result.pronunciation.empty()) {
        previous_.clear(); active_ = false; return;
    }
    active_ = false;
    const auto tail = preceding_han(result.text);
    if (!previous_.empty() && tail == result.text && result.pronunciation.find(' ') != std::string::npos) {
        const UserKey key{result.pronunciation,result.text};
        if (pairs_.size() == 32) pairs_.erase(pairs_.begin());
        pairs_.push_back({previous_,key,result.corrections.count(key) != 0});
    }
    previous_ = ends_phrase ? std::string_view{} : tail;
}
void InputSession::clear() noexcept {
    raw_.clear(); preceding_.clear(); adjacent_.clear(); segments_.clear(); candidates_.clear();
    cursor_ = 0; selected_ = 0; literal_ = false;
}
void InputSession::set_preceding_text(std::string_view text, UserDictionary adjacent) {
    preceding_ = preceding_han(text);
    adjacent_ = std::move(adjacent);
}
std::string InputSession::confirmed_text() const {
    std::string text;
    for (const auto& segment : segments_) text += segment.word.text;
    return text;
}
std::string InputSession::confirmed_pronunciation() const {
    std::string pronunciation;
    for (const auto& segment : segments_) {
        if (!pronunciation.empty()) pronunciation += ' ';
        pronunciation += segment.word.pronunciation;
    }
    return pronunciation;
}
InputResult InputSession::commit_confirmed() {
    InputResult result{InputAction::commit, confirmed_text(), confirmed_pronunciation()};
    for (const auto& segment : segments_) {
        result.words.push_back(segment.word);
        if (segment.corrected) result.corrections.emplace(segment.word.pronunciation, segment.word.text);
    }
    clear();
    return result;
}
std::size_t InputSession::spelling_size() const noexcept {
    auto size = raw_.size();
    for (const auto& segment : segments_) size += segment.spelling.size();
    return size;
}
void InputSession::undo_segment() {
    if (segments_.empty()) return;
    auto segment = std::move(segments_.back()); segments_.pop_back();
    raw_.insert(0, segment.spelling);
    cursor_ += segment.spelling.size();
}
void InputSession::refresh(const Lexicon& lexicon, const UserDictionary& users) {
    candidates_.clear(); selected_ = 0;
    if (raw_.empty()) { if (empty()) clear(); return; }
    if (literal_) return;
    try {
        static const UserDictionary no_pairs;
        candidates_ = lexicon.lookup_composition(raw_, users, std::numeric_limits<std::size_t>::max(),
                                                 recommendation_limit, preceding_ + confirmed_text(),
                                                 segments_.empty() ? adjacent_ : no_pairs);
    }
    catch (const std::invalid_argument&) {} // An unfinished apostrophe is a valid editing state.
}
void InputSession::refresh_candidates(const Lexicon& lexicon, const UserDictionary& users, bool preserve_selection) {
    const auto previous = selected_ < candidates_.size() ? candidates_[selected_] : Candidate{};
    refresh(lexicon, users);
    if (!preserve_selection) return;
    for (std::size_t i = 0; i < candidates_.size(); ++i) {
        const auto& word = candidates_[i];
        if (word.text == previous.text && word.pronunciation == previous.pronunciation && word.input_end == previous.input_end) {
            selected_ = i; break;
        }
    }
}
InputResult InputSession::select(std::size_t index, const Lexicon& lexicon, const UserDictionary& users) {
    if (index >= candidates_.size()) return {};
    const auto word = candidates_[index];
    if (!word.input_end || word.input_end > raw_.size()) return {};
    segments_.push_back({word, raw_.substr(0, word.input_end), index != 0});
    raw_.erase(0, word.input_end); cursor_ = raw_.size();
    if (!raw_.empty()) {
        refresh(lexicon, users);
        return {InputAction::update, {}, {}};
    }
    return commit_confirmed();
}
InputResult InputSession::handle(InputKey key, char value, const Lexicon& lexicon, const UserDictionary& users) {
    if (key == InputKey::letter) {
        const bool uppercase = value >= 'A' && value <= 'Z';
        if (!uppercase && (value < 'a' || value > 'z')) return {};
        if (uppercase && !literal_) {
            if (!segments_.empty()) return {};
            literal_ = true;
        }
        if (empty()) literal_ = uppercase;
        raw_.insert(cursor_++, 1, value); refresh(lexicon, users);
        return {InputAction::update, {}, {}};
    }
    if (empty()) return {};
    switch (key) {
    case InputKey::separator:
        if (literal_ || (cursor_ > 0 && raw_[cursor_ - 1] != '\'' &&
            (cursor_ == raw_.size() || raw_[cursor_] != '\''))) {
            raw_.insert(cursor_++, 1, '\''); refresh(lexicon, users);
        }
        break;
    case InputKey::backspace:
        if (cursor_) { raw_.erase(--cursor_, 1); refresh(lexicon, users); }
        else if (!segments_.empty()) { undo_segment(); refresh(lexicon, users); }
        break;
    case InputKey::delete_forward:
        if (cursor_ < raw_.size()) { raw_.erase(cursor_, 1); refresh(lexicon, users); }
        break;
    case InputKey::left:
        if (!cursor_ && !segments_.empty()) { undo_segment(); refresh(lexicon, users); }
        if (cursor_) --cursor_;
        break;
    case InputKey::right: if (cursor_ < raw_.size()) ++cursor_; break;
    case InputKey::home:
        while (!segments_.empty()) undo_segment();
        cursor_ = 0; refresh(lexicon, users);
        break;
    case InputKey::end: cursor_ = raw_.size(); break;
    case InputKey::previous: if (selected_) --selected_; break;
    case InputKey::next: if (selected_ + 1 < candidates_.size()) ++selected_; break;
    case InputKey::page_previous:
        if (page()) selected_ = (page() - 1) * page_size;
        break;
    case InputKey::page_next:
        if ((page() + 1) * page_size < candidates_.size()) selected_ = (page() + 1) * page_size;
        break;
    case InputKey::digit:
        if (value < '0' || value > '9') return {};
        if (!literal_ && value != '0') {
            const auto index = page() * page_size + value - '1';
            if (index < candidates_.size()) return select(index, lexicon, users);
        }
        // A digit with no corresponding candidate belongs to the pending text.
        // Passing it to the host can insert it ahead of the composition (v2 -> 2v).
        literal_ = true;
        raw_.insert(cursor_++, 1, value); refresh(lexicon, users);
        break;
    case InputKey::space:
        if (literal_) {
            auto text = preedit() + ' '; clear();
            return {InputAction::commit, std::move(text), {}};
        }
        if (!candidates_.empty()) return select(selected_, lexicon, users);
        if (raw_.empty()) {
            return commit_confirmed();
        }
        [[fallthrough]];
    case InputKey::enter: {
        auto text = preedit(); clear(); return {InputAction::commit, std::move(text), {}};
    }
    case InputKey::escape: clear(); return {InputAction::cancel, {}, {}};
    default: return {};
    }
    return {empty() ? InputAction::cancel : InputAction::update, {}, {}};
}
InputResult InputSession::confirm_remaining(const Lexicon& lexicon, const UserDictionary& users) {
    while (!empty()) {
        const auto result = handle(InputKey::space, 0, lexicon, users);
        if (result.action != InputAction::update) return result;
    }
    return {};
}
}
