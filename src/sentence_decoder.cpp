#include "pinyin/lexicon.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace pinyin {
namespace {
constexpr std::size_t beam_width = 16;
constexpr std::size_t edges_per_end = 16;
constexpr double word_boundary_penalty = 2.0;
constexpr double minimum_leading_margin = 0.15;

std::string_view first_character(std::string_view text) {
    if (text.empty()) return {};
    std::size_t end = 1;
    while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) ++end;
    return text.substr(0, end);
}

struct Path {
    std::string text, pronunciation, last_single, last_reading;
    double score = 0;
    std::size_t words = 0;
    std::size_t abbreviations = 0;
    bool completed = false;
};
bool better(const Path& a, const Path& b) {
    if (a.abbreviations != b.abbreviations) return a.abbreviations < b.abbreviations;
    if (a.score != b.score) return a.score > b.score;
    if (a.completed != b.completed) return !a.completed;
    if (a.words != b.words) return a.words < b.words;
    if (a.text != b.text) return a.text < b.text;
    return a.pronunciation < b.pronunciation;
}
void keep(std::vector<Path>& beam, Path path) {
    const auto existing = std::find_if(beam.begin(), beam.end(), [&](const auto& old) { return old.text == path.text; });
    if (existing != beam.end()) {
        if (!better(path, *existing)) return;
        beam.erase(existing);
    }
    const auto position = std::lower_bound(beam.begin(), beam.end(), path, better);
    if (position == beam.end() && beam.size() == beam_width) return;
    beam.insert(position, std::move(path));
    if (beam.size() > beam_width) beam.pop_back();
}
struct Edge {
    std::size_t id, end, abbreviations;
    double score;
    bool single;
    bool completed;
};
}

std::vector<Candidate> Lexicon::decode(const std::string& input,
                                      const UserDictionary& users, std::size_t limit) const {
    return decode_normalized(normalize_query(input), users, limit);
}
std::vector<Candidate> Lexicon::decode_normalized(const std::string& query,
                                                 const UserDictionary& users, std::size_t limit,
                                                 bool conservative, std::string_view preceding) const {
    auto result = lookup(query, users, limit);
    for (auto& word : result) word.input_end = query.size();
    if (limit == 0 || (result.size() == limit && result.back().abbreviations == 0 && !result.back().completed)) return result;

    std::vector<std::vector<Path>> paths(query.size() + 1);
    paths[0].push_back({});
    for (std::size_t start = 0; start < query.size(); ++start) {
        if (paths[start].empty() || query[start] == '\'') continue;
        std::vector<Match> matches;
        match_prefixes(0, start, query, matches);
        std::map<std::size_t, std::vector<Edge>> ends;
        for (const auto& match : matches) {
            const auto& word = entries_[match.id];
            const auto feedback = feedback_for(word.pronunciation, word.text);
            if (feedback.preference == WordPreference::hidden) continue;
            const auto count = static_cast<std::size_t>(std::count(word.pronunciation.begin(), word.pronunciation.end(), ' ') + 1);
            const auto user = users.find({word.pronunciation, word.text});
            const auto uses = user == users.end() ? 0 : user->second + feedback.corrections;
            const double history = uses <= 3 ? static_cast<double>(uses) : 3 + 3 * std::log1p((uses - 3) / 3.0);
            const double effective = history + 4 * std::min(16.0,feedback.recent.at(today_));
            // A personal choice has an immediate effect inside sentences too,
            // including a new word whose base weight is only one.
            const auto weight = uses ? std::max<std::uint64_t>(word.weight, 12000) : word.weight;
            // Center the heuristic weights and penalize word boundaries. This
            // favors known multi-character words over arbitrary single letters
            // without rewarding extra syllables in an ambiguous segmentation.
            const double adjustment = feedback.preference == WordPreference::demoted ? -50.0 :
                                      feedback.preference == WordPreference::pinned ? 3.0 : 0.0;
            const double associated = !start && !match.completed && !preceding.empty() &&
                feedback.preference == WordPreference::normal ? context_score(preceding,word,users) : 0;
            const auto score = adjustment + associated +
                count * (std::log1p(static_cast<double>(weight)) - std::log1p(12000.0)) +
                2.0 * std::log1p(effective) - word_boundary_penalty - (match.completed ? 0.75 : 0.0);
            const bool single = count == 1 && std::count_if(word.text.begin(), word.text.end(), [](unsigned char c) {
                return (c & 0xc0) != 0x80;
            }) == 1;
            ends[match.end].push_back({match.id, match.end, match.abbreviations, score, single, match.completed});
        }
        for (auto& end : ends) {
            auto& edges = end.second;
            std::sort(edges.begin(), edges.end(), [&](const auto& a, const auto& b) {
                if (a.abbreviations != b.abbreviations) return a.abbreviations < b.abbreviations;
                if (a.score != b.score) return a.score > b.score;
                return entries_[a.id].text < entries_[b.id].text;
            });
            if (edges.size() > edges_per_end) edges.resize(edges_per_end);
            for (const auto& edge : edges) {
                const auto& word = entries_[edge.id];
                const bool pairable = start && !edge.single && !edge.completed &&
                    feedback_for(word.pronunciation,word.text).preference == WordPreference::normal;
                for (const auto& prefix : paths[start]) {
                    auto& beam = paths[edge.end];
                    const auto score = prefix.score + edge.score +
                        (pairable && common_pair(prefix.text, word.text) ? 3.0 : 0.0);
                    const auto abbreviations = prefix.abbreviations + edge.abbreviations;
                    if (beam.size() == beam_width &&
                        (abbreviations > beam.back().abbreviations ||
                         (abbreviations == beam.back().abbreviations && score < beam.back().score))) continue;
                    // Do not invent a different reading for a known two-character
                    // word by joining its polyphonic characters, e.g. 重/庆.
                    if (edge.single && !prefix.last_single.empty()) {
                        // Never manufacture a standalone reduplication from two
                        // singles. Recorded words are already returned by lookup().
                        if (prefix.words == 1 && edge.end == query.size() && prefix.last_single == word.text) continue;
                        const auto known = word_readings_.find(prefix.last_single + word.text);
                        if (known != word_readings_.end() &&
                            !known->second.count(prefix.last_reading + ' ' + word.pronunciation)) continue;
                    }
                    Path next;
                    next.text = prefix.text + word.text;
                    next.pronunciation = prefix.pronunciation.empty() ? word.pronunciation : prefix.pronunciation + ' ' + word.pronunciation;
                    next.score = score; next.words = prefix.words + 1;
                    next.abbreviations = abbreviations;
                    next.completed = prefix.completed || edge.completed;
                    if (edge.single) { next.last_single = word.text; next.last_reading = word.pronunciation; }
                    keep(beam, std::move(next));
                }
            }
        }
        // Edges always point forward. Release completed beams so long input
        // does not retain a copy of every sentence prefix.
        paths[start].clear();
    }
    const auto can_suggest = [&](const Path& path) {
        return path.words >= 2 && !word_readings_.count(path.text) &&
            feedback_for(path.pronunciation, path.text).preference != WordPreference::hidden &&
            std::none_of(result.begin(), result.end(), [&](const auto& word) { return word.text == path.text; });
    };
    auto& finished = paths.back();
    if (!feedback_.empty()) {
        std::stable_partition(finished.begin(), finished.end(), [&](const Path& path) {
            return feedback_for(path.pronunciation, path.text).preference != WordPreference::demoted;
        });
    }
    const auto best = std::find_if(finished.begin(), finished.end(), can_suggest);
    if (conservative && best != finished.end() && !best->abbreviations && !best->completed) {
        // Fewer word boundaries alone cannot resolve an ambiguous first character.
        const auto leading = first_character(best->text);
        const bool ambiguous = std::any_of(best + 1, finished.end(), [&](const Path& alternative) {
            if (alternative.abbreviations || alternative.completed || !can_suggest(alternative) ||
                first_character(alternative.text) == leading) return false;
            const auto boundary_advantage = word_boundary_penalty *
                static_cast<double>(alternative.words > best->words ? alternative.words - best->words : 0);
            return best->score - alternative.score - boundary_advantage < minimum_leading_margin;
        });
        if (ambiguous) finished.clear();
        else finished.erase(best + 1, finished.end());
    }
    for (auto& path : finished) {
        // Whole-word readings stay authoritative even when there are multiple
        // possible ways to assemble the same text from shorter dictionary words.
        if (!can_suggest(path)) continue;
        Candidate word;
        word.text = std::move(path.text); word.pronunciation = std::move(path.pronunciation);
        word.score = path.score; word.input_end = query.size(); word.synthesized = true;
        word.abbreviations = path.abbreviations;
        word.completed = path.completed;
        apply_feedback(word);
        result.push_back(std::move(word));
    }
    // Rank full spellings ahead of stored words that only match by initials
    // (e.g. a + n versus ai + ni). The synthesized beam has at most 16 paths.
    std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        // Preserve lookup's personal ordering ahead of newly generated paths.
        return a.abbreviations < b.abbreviations;
    });
    if (result.size() > limit) result.resize(limit);
    return result;
}
}
