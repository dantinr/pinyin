#pragma once
#include "pinyin/lexicon.hpp"

namespace pinyin {
bool unified_path(const std::filesystem::path& path);
// Populate the single live database from the installed seed and legacy snapshots.
// Reopening an unchanged database does not write it.
void prepare_dictionary(const std::filesystem::path& path, const std::filesystem::path& seed);
struct DictionaryTotals { std::uint64_t texts, readings, selections; };
DictionaryTotals dictionary_totals(const std::filesystem::path& path);
std::uint64_t dictionary_revision(const std::filesystem::path& path, std::uint64_t* usage = nullptr);
// Increment only confirmed keys. Returns the usage revision before publication.
std::uint64_t record_selections(const std::filesystem::path& path, const UserDictionary& delta,
                                const UserDictionary& corrections = {}, const RecentMap& recent = {});
FeedbackMap dictionary_feedback(const std::filesystem::path& path);
void change_candidate(const std::filesystem::path& path, const UserKey& key, CandidateAction action);
Lexicon dictionary_words(const std::filesystem::path& path, bool phrase_history);
UserDictionary dictionary_counts(const std::filesystem::path& path);
// Caller holds the UserStore writer lock. Only changed rows are written.
std::uint64_t save_counts(const std::filesystem::path& path, const UserDictionary& users);
void edit_dictionary(const std::filesystem::path& path, Entry word, bool remove);
std::size_t import_dictionary(const std::filesystem::path& path, const std::filesystem::path& source);
std::size_t export_dictionary(const std::filesystem::path& path, const std::filesystem::path& target, bool overwrite);
}
