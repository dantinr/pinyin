#pragma once

#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace pinyin {

struct Entry {
    std::string text;
    std::string pronunciation; // Canonical, space-separated syllables.
    std::uint64_t weight = 0;
    bool custom = false; // A stored, non-bundled word that can be deleted.
};

enum class WordPreference { normal = 0, pinned = 1, demoted = 2, hidden = 3 };
enum class CandidateAction { pin, demote, hide, reset, erase, restore };
// One decaying aggregate per reading and text. No per-event or per-day log.
std::uint64_t ranking_day() noexcept;
std::string_view preceding_han(std::string_view text) noexcept;
bool common_pair(std::string_view preceding, std::string_view word);
struct RecentUse {
    std::uint64_t day = 0;
    double count = 0;
    double at(std::uint64_t today) const noexcept;
    void merge(RecentUse other) noexcept;
};
struct WordFeedback {
    WordPreference preference = WordPreference::normal;
    std::uint64_t corrections = 0;
    bool reset = false;
    RecentUse recent;
};

struct Candidate : Entry {
    std::uint64_t selections = 0;
    std::uint64_t phrase_support = 0; // Evidence from longer phrases, never a selection.
    double score = 0;
    // End offset in the normalized query; set by composition lookup and decode.
    std::size_t input_end = 0;
    std::size_t abbreviations = 0; // Syllables matched by an initial instead of full spelling.
    bool synthesized = false; // A complete candidate assembled from multiple words.
    bool completed = false; // The final typed syllable is a prefix of its full reading.
    WordFeedback feedback;
    double recent = 0, recent_support = 0;
    unsigned context_match = 0;
};

// A user record is a word and its pronunciation, never a keystroke history.
using UserKey = std::pair<std::string, std::string>; // pronunciation, text
using UserDictionary = std::map<UserKey, std::uint64_t>;
using FeedbackMap = std::map<UserKey, WordFeedback>;
using RecentMap = std::map<UserKey, RecentUse>;

std::string normalize_query(const std::string& input);
std::string normalize_pronunciation(const std::string& input);
void validate_text(const std::string& text);

class Lexicon {
public:
    // Strict TSV: text<TAB>pronunciation<TAB>positive weight. BOM/comments supported.
    // Loading is transactional: invalid input leaves the current lexicon intact.
    void load(const std::filesystem::path& path, bool allow_empty = false);
    void load(std::istream& input, bool allow_empty = false);
    void add(Entry entry);
    // Call after appending the user's main dictionary, before adding auxiliary words.
    void index_merged_phrases(std::size_t first);
    void clear_phrase_history() noexcept { merged_phrases_.clear(); }
    void set_feedback(FeedbackMap feedback);
    void record_correction(const UserKey& key);
    void record_recent(const UserKey& key, RecentUse use);
    void set_ranking_day(std::uint64_t day) noexcept { today_ = day; }
    std::vector<UserKey> hidden_words(const std::string& input) const;
    std::vector<Candidate> lookup(const std::string& input,
                                  const UserDictionary& users = {},
                                  std::size_t limit = 10) const;
    // The last syllable can be completed; no following syllable is predicted.
    // Offline sentence decoding uses a bounded beam. Fewer abbreviations win;
    // equally abbreviated whole words precede synthesized sentences.
    std::vector<Candidate> decode(const std::string& input,
                                 const UserDictionary& users = {},
                                 std::size_t limit = 5) const;
    // Full matches first, then convertible prefixes with a spellable remainder.
    // Limit generated and completion suggestions separately from stored matches.
    std::vector<Candidate> lookup_composition(const std::string& input,
                                             const UserDictionary& users = {},
                                             std::size_t limit = std::numeric_limits<std::size_t>::max(),
                                             std::size_t recommendation_limit = std::numeric_limits<std::size_t>::max(),
                                             std::string_view preceding = {},
                                             const UserDictionary& adjacent = {}) const;
    std::size_t size() const noexcept { return entries_.size(); }
    const std::vector<Entry>& entries() const noexcept { return entries_; }

private:
    struct Match {
        std::size_t id, end, abbreviations;
        bool completed = false;
    };
    struct Node {
        std::map<std::string, std::size_t> next;
        std::vector<std::size_t> entries;
    };
    std::vector<Node> nodes_{1};
    std::vector<Entry> entries_;
    std::map<UserKey, std::size_t> entry_index_;
    std::map<std::string, std::set<std::string>> word_readings_;
    std::map<std::string, std::vector<std::size_t>> merged_phrases_;
    FeedbackMap feedback_;
    std::uint64_t today_ = ranking_day();
    WordFeedback feedback_for(const std::string& reading, const std::string& word) const;
    bool apply_feedback(Candidate& word) const;
    std::vector<bool> phrase_boundaries(const std::string& text, const std::vector<std::size_t>& offsets,
                                        const std::vector<std::string>& parts) const;
    std::vector<Candidate> decode_normalized(const std::string& query,
                                            const UserDictionary& users, std::size_t limit,
                                            bool conservative = false, std::string_view preceding = {}) const;
    void match_prefixes(std::size_t node, std::size_t offset, const std::string& query,
                        std::vector<Match>& result) const;
    std::vector<Candidate> personal_fragments(const std::string& query, const UserDictionary& users,
                                              std::string_view preceding = {}) const;
    unsigned context_score(std::string_view preceding, const Entry& word, const UserDictionary& users) const;
};

void learn(UserDictionary& users, const Candidate& candidate);

} // namespace pinyin
