#include "pinyin/learning_dictionary.hpp"
#include "test_workspace.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>

namespace {
using namespace pinyin;
int checks = 0;
void check(bool ok, const char* message) {
    ++checks;
    if (!ok) throw std::runtime_error(message);
}
bool contains(const std::vector<Candidate>& words, const std::string& text) {
    return std::any_of(words.begin(), words.end(), [&](const auto& word) { return word.text == text; });
}
void type(InputSession& input, const LearningDictionary& dictionary, const std::string& query) {
    for (const auto ch : query) input.handle(InputKey::letter, ch, dictionary.lexicon(), dictionary.users());
}
void check_phrases(const std::filesystem::path& seed) {
    Lexicon lexicon; lexicon.load(seed);
    const UserDictionary history{{{"xiang mu wan cheng du", "项目完成度"}, 30},
        {{"ren wu wan cheng du", "任务完成度"}, 12}, {{"zhe shi shi shi", "这是事实"}, 15}};
    for (const auto& item : history) lexicon.add({item.first.second,item.first.first,1});
    for (const auto& query : {"chengdu","cheng'du"}) {
        const auto words = lexicon.lookup_composition(query, history);
        check(words.at(0).text == "程度" && contains(words,"成都") && !contains(words,"成度"),
            "a suffix cut inside 完成度 was promoted");
        check(!contains(lexicon.lookup(query,history),"成度"), "lookup disagrees about word boundaries");
    }
    check(lexicon.lookup("wanchengdu",history).at(0).phrase_support == 42 &&
        lexicon.lookup("wancheng",history).at(0).phrase_support == 42, "lost a whole word or its known constituent");
    const auto sounds = lexicon.lookup_composition("shishi",history);
    check(sounds.at(0).text == "事实" && !contains(sounds,"是事") && contains(sounds,"试试") && contains(sounds,"时时"),
        "a cross-boundary pair displaced a valid word");
    const UserDictionary indirect{{{"shi shi","试试"},1}, {{"cha kan shi shi shu ju","查看实时数据"},30}};
    check(lexicon.lookup_composition("shishi",indirect).at(0).text=="实时",
        "one direct confirmation permanently outweighed repeated use in a sentence");
    UserDictionary greeting{{{"ni hao","你好"},1},{{"ni hao","拟好"},1}};
    lexicon.set_feedback({{{"ni hao","拟好"},{WordPreference::normal,1}}});
    check(lexicon.lookup_composition("nh",greeting).at(0).text=="你好",
        "a single rare alternative overwhelmed a frequent greeting");
    ++greeting[{"ni hao","拟好"}];
    check(lexicon.lookup_composition("nh",greeting).at(0).text=="拟好", "repeated intentional choices failed to adapt");
    const auto crossing = lexicon.lookup("shishu", indirect, 100);
    check(std::none_of(crossing.begin(),crossing.end(),[](const auto& candidate) {
        return candidate.text=="实数" && candidate.phrase_support;
    }), "a real word crossing 实时 and 数据 received spurious support");
    const UserDictionary valid{{{"zhou mo guang shi ji","周末逛市集"},1},{{"shi ji ji dian kai men","市集几点开门"},1}};
    check(lexicon.lookup_composition("shiji",valid).at(0).text=="市集", "valid evidence was discarded");
    Lexicon sparse; sparse.add({"同意","tong yi",8000});
    UserDictionary sources{{{"qing tong yi","请统一"},20}};
    check(sparse.lookup("tongyi",sources).at(0).text=="同意", "one unknown cut monopolized a spelling");
    sources[{"tong yi le","统一了"}] = 1;
    check(sparse.lookup("tongyi",sources).at(0).text=="统一", "distinct contexts did not corroborate a new word");
}
}

int wmain(int argc, wchar_t* argv[]) {
    using namespace pinyin;
    try {
        check(argc==2, "expected base dictionary");
        check_phrases(argv[1]);
        testing::TestWorkspace workspace;
        const auto seed = workspace.root / L"seed.tsv";
        const auto file = default_user_path();
        std::ofstream(seed) << "试试\tshi shi\t7000\n事实\tshi shi\t6500\n实时\tshi shi\t6000\n"
            "天\ttian\t8000\n山\tshan\t8000\n行\txing\t7000\n行\thang\t7000\n";
        LearningDictionary editor(seed,file); editor.refresh();
        LearningDictionary observer(seed,file); observer.refresh();
        const UserKey factual{"shi shi","事实"}, attempt{"shi shi","试试"}, live{"shi shi","实时"};
        const auto query = [&](const std::string& spelling) {
            observer.refresh();
            return observer.lexicon().lookup_composition(spelling, observer.users());
        };
        InputSession input;
        type(input, editor, "shishi");
        auto result = input.handle(InputKey::space,0,editor.lexicon(),editor.users());
        check(result.corrections.empty() && editor.remember(result) && editor.remember(result), "default choice counted as a correction");
        type(input, editor, "shishi");
        result = input.handle(InputKey::digit,'2',editor.lexicon(),editor.users());
        check(result.corrections.count(factual) && result.text == "事实", "non-first choice did not carry correction intent");
        {
            UserStore busy(file);
            check(!editor.remember(result), "contention should queue both counters");
        }
        editor.refresh(); editor.refresh();
        const auto corrected = query("shishi").at(0);
        check(corrected.text == "事实" && corrected.selections==1 && corrected.feedback.corrections==1 &&
            dictionary_totals(file).selections==3, "a retry inflated counts or lost the alternative bonus");
        check(editor.change(live,CandidateAction::pin) && query("shishi").at(0).text=="实时",
            "pin did not override learned choices in another application");
        check(editor.change(attempt,CandidateAction::pin) && query("shishi").at(0).text=="试试" &&
            !dictionary_feedback(file).count(live), "pinning another word left two pins for one reading");
        check(editor.change(attempt,CandidateAction::demote) && query("shishi").at(2).text=="试试",
            "demotion lost the word or ignored high counts");
        check(editor.change(attempt,CandidateAction::restore) && query("shishi").at(1).text=="试试",
            "restoring rank lost learning");
        check(editor.change(factual,CandidateAction::reset) && query("shishi").at(0).text=="试试" &&
            !observer.users().count(factual) && dictionary_totals(file).selections==2,
            "reset affected unrelated counts or retained a bonus");
        check(!editor.change(attempt,CandidateAction::erase) && query("shishi").at(0).text=="试试",
            "deleting a bundled word was allowed");
        check(editor.change({"hang","行"},CandidateAction::hide) && !contains(query("hang"),"行") &&
            contains(query("xing"),"行"), "blocking one reading affected another");
        const UserKey generated{"tian shan","天山"};
        check(query("tianshan").at(0).synthesized && editor.change(generated,CandidateAction::pin) &&
            !query("tianshan").at(0).synthesized && !observer.users().count(generated),
            "pinning a generated word fabricated a selection or lost the pin");
        check(editor.change(generated,CandidateAction::restore) && query("tianshan").at(0).synthesized,
            "unpinning a generated word left a permanent dictionary entry");
        check(contains(query("tianshan"),"天山") && editor.change(generated,CandidateAction::hide) &&
            !contains(query("tianshan"),"天山") &&
            !contains(observer.lexicon().decode("tianshan",observer.users()),"天山"),
            "sentence decoding bypassed the block");
        check(editor.remember({InputAction::commit,"看天山","kan tian shan"}) &&
            !contains(query("tianshan"),"天山") &&
            !contains(observer.lexicon().lookup("tianshan",observer.users()),"天山"),
            "a longer sentence revived a hidden guess");
        std::ofstream(seed,std::ios::app) << "天山\ttian shan\t7500\n";
        prepare_dictionary(file,seed);
        { UserStore write(file); auto words = write.load(); words[generated]=99; write.save(words); }
        LearningDictionary restarted(seed,file); restarted.refresh();
        check(!contains(restarted.lexicon().lookup("tianshan",restarted.users()),"天山") &&
            restarted.lexicon().hidden_words("tian'shan")==std::vector<UserKey>{generated},
            "upgrade, count merge or restart lost the block");
        check(restarted.change(generated,CandidateAction::restore) && query("tianshan").at(0).text=="天山",
            "unblocking failed to restore a candidate");
        const UserKey made{"tian shan ke","天山客"};
        check(editor.remember({InputAction::commit,made.second,made.first}) && query("tianshanke").at(0).custom,
            "a self-created word was not removable");
        check(restarted.change(made,CandidateAction::erase) && !contains(query("tianshanke"),made.second) &&
            !observer.users().count(made), "custom word or its learning survived deletion");
        set_ime_learning(file,false); observer.refresh();
        check(!observer.change(live,CandidateAction::pin) && observer.users().empty() &&
            observer.lexicon().hidden_words("hang").empty(), "private mode exposed or changed preferences");
        std::cout << "PASS: " << checks << " segmentation, ranking and candidate management checks\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n';
        return 1;
    }
}
