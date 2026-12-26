#include "pinyin/learning_dictionary.hpp"
#include "test_workspace.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>

namespace {
using namespace pinyin;
int checks = 0;
void check(bool ok, const char* message) {
    ++checks;
    if (!ok) throw std::runtime_error(message);
}
std::string first(const Lexicon& lexicon, const std::string& query, const std::string& preceding,
                  const UserDictionary& users = {}) {
    const auto result = lexicon.lookup_composition(query, users, 9, InputSession::recommendation_limit, preceding);
    if (result.empty()) throw std::runtime_error("empty result for " + query);
    return result.front().text;
}
void check_context(const std::filesystem::path& path) {
    Lexicon lexicon; lexicon.load(path);
    struct Example { const char* preceding; const char* query; const char* expected; };
    for (const auto& sample : {Example{"四川","chengdu","成都"}, {"明天我去","chengdu","成都"},
             {"完成","chengdu","程度"}, {"严重","chengdu","程度"}, {"尊重","shishi","事实"},
             {"计划正式","shishi","实施"}, {"数据","shishi","实时"}, {"我想","shishi","试试"},
             {"人工","zhineng","智能"}, {"组织","zhineng","职能"}, {"系统","huifu","恢复"},
             {"技术","zhidao","指导"}, {"四川","cd","成都"}, {"四川","cheng'du","成都"},
             {"四川。","chengdu","程度"}, {"四川 ","chengdu","程度"}, {"四川abc","chengdu","程度"},
             {"我去","wanchengdu","完成度"}}) {
        const auto actual = first(lexicon,sample.query,sample.preceding);
        if (actual != sample.expected)
            throw std::runtime_error(std::string(sample.preceding) + " + " + sample.query + " got " + actual);
        ++checks;
    }
    check(preceding_han("忽略前面的文字𠮷四川")== "字𠮷四川" && preceding_han("之前。四川")=="四川",
          "context crossed a separator, exceeded four Han characters, or split an astral character");
    check(first(lexicon,"chengdu","")=="程度" && first(lexicon,"shishi","")=="试试",
          "no-context defaults were changed");
    const UserKey chengdu{"cheng du","成都"}, degree{"cheng du","程度"};
    check(first(lexicon,"chengdu","四川",{{degree,250}})=="成都" &&
          first(lexicon,"chengdu","完成",{{chengdu,250}})=="程度", "global frequency displaced a clear collocation");
    lexicon.set_feedback({{degree,{WordPreference::pinned}}});
    check(first(lexicon,"chengdu","四川")=="程度", "association displaced a manual pin");
    lexicon.set_feedback({{chengdu,{WordPreference::hidden}}});
    const auto hidden = lexicon.lookup_composition("chengdu",{},100,15,"四川");
    check(std::none_of(hidden.begin(),hidden.end(),[](const auto& word){return word.text=="成都";}),
          "association revived a blocked word");
    lexicon.set_feedback({{chengdu,{WordPreference::demoted}}});
    check(first(lexicon,"chengdu","四川")=="程度", "association undid a demotion");
    lexicon.set_feedback({});
    check(lexicon.decode("sichuanchengdu").at(0).text=="四川成都", "sentence beam ignored the preceding word");
    InputSession input;
    for (auto c : std::string("sichuanchengdu")) input.handle(InputKey::letter,c,lexicon);
    const auto prefix = std::find_if(input.candidates().begin(),input.candidates().end(),
        [](const auto& word){return word.text=="四川";});
    check(prefix!=input.candidates().end(),"missing segmented prefix");
    input.select(static_cast<std::size_t>(prefix-input.candidates().begin()),lexicon);
    check(input.candidates().at(0).text=="成都", "selected segments did not influence the remainder");
    input.handle(InputKey::escape,0,lexicon);
    for (auto c : std::string("chengdu")) input.handle(InputKey::letter,c,lexicon);
    check(input.candidates().at(0).text=="程度", "cancel leaked context into a new composition");
    Lexicon custom;
    custom.add({"实施","shi shi",9000}); custom.add({"事实","shi shi",2000});
    custom.add({"实时","shi shi",1500}); custom.add({"松林实时","song lin shi shi",6000});
    check(first(custom,"shishi","松林")=="实时", "a compound supplied no contextual evidence");
    UserDictionary histories{{{"lin hai shi shi jie guo","林海事实结果"},4},{{"shi shi","实施"},100}};
    check(first(custom,"shishi","林海",histories)=="事实" && first(custom,"shishi","",histories)=="实施",
          "confirmed sentence evidence was not specific to the preceding word");
    SessionPairs pairs;
    const InputResult left{InputAction::commit,"数据","shu ju"};
    InputResult chosen{InputAction::commit,"事实","shi shi"};
    const UserKey correction{"shi shi","事实"};
    chosen.corrections.insert(correction);
    pairs.begin("文档前文"); pairs.finish(chosen,false);
    check(pairs.begin("文档前文").empty(),"a host-only phrase became a session pair");
    pairs.finish(left,false); pairs.begin("新数据"); pairs.finish(chosen,false);
    const auto adjacent = pairs.begin("数据");
    check(adjacent.at(correction)==2 && pairs.begin("数据。").empty(),"session pairs crossed a break or lost an override");
    InputSession contextual;
    contextual.set_preceding_text("数据",adjacent);
    const UserDictionary direct{{correction,1}};
    for (auto c : std::string("shishi")) contextual.handle(InputKey::letter,c,lexicon,direct);
    check(contextual.candidates().at(0).text=="事实" && first(lexicon,"shishi","数据",direct)=="实时",
          "explicit session correction did not override a general cue locally");
    pairs.clear();
    check(pairs.begin("数据").empty(), "session preferences survived a focus change");
    pairs.finish(left,true); pairs.begin("数据"); pairs.finish(chosen,false);
    check(pairs.begin("数据").empty(), "committed punctuation joined two words");
}
void check_recency(const std::filesystem::path& root) {
    RecentUse activity{100,8};
    check(activity.at(107)==4 && activity.at(114)==2 && activity.at(90)==8,
          "decay or clock rollback changed the half-life");
    activity.merge({107,2}); activity.merge({100,2});
    check(activity.day==107 && activity.count==7, "out-of-order deltas were treated as new");
    const auto seed = root / L"seed.tsv";
    std::ofstream(seed) << "试试\tshi shi\t7000\n实时\tshi shi\t6500\n";
    const auto file = default_user_path();
    const UserKey old{"shi shi","试试"}, fresh{"shi shi","实时"};
    prepare_dictionary(file,seed);
    const auto today = ranking_day();
    record_selections(file,{{old,100}}, {}, {{old,{today-140,100}}});
    record_selections(file,{{fresh,5}});
    LearningDictionary app(seed,file); app.refresh();
    check(first(app.lexicon(),"shishi","",app.users())=="实时" && app.users().at(old)==100 &&
          app.users().at(fresh)==5, "a recent habit failed to overtake stale lifetime counts");
    auto future = app.lexicon();
    future.set_ranking_day(today+70);
    check(first(future,"shishi","",app.users())=="试试", "recent activity never faded");
    const auto use = dictionary_feedback(file).at(fresh).recent;
    check(use.day==today && use.count==5, "refresh changed the aggregate");
    {
        UserStore busy(file);
        check(!app.remember({InputAction::commit,"实时","shi shi"}), "busy writer did not queue selection");
        check(app.lexicon().lookup("shishi",app.users()).at(0).recent==6, "pending usage was counted twice");
    }
    app.refresh(); app.refresh();
    LearningDictionary next(seed,file); next.refresh();
    check(next.users().at(fresh)==6 && dictionary_feedback(file).at(fresh).recent.count==6,
          "deferred activity did not survive restart exactly once");
    check(next.change(fresh,CandidateAction::reset) && dictionary_feedback(file).at(fresh).recent.count==0,
          "reset retained a recent bonus");
    { UserStore store(file); store.save({{old,200},{fresh,30}}); }
    check(dictionary_feedback(file).at(fresh).recent.count==0 && dictionary_feedback(file).at(old).recent.day==today-140,
          "a sync or import fabricated fresh usage");
    set_ime_learning(file,false); next.refresh();
    check(next.users().empty() && next.lexicon().lookup("shishi").at(0).recent==0 &&
          !next.remember({InputAction::commit,"实时","shi shi"}),"private mode used or saved recent activity");
    { UserStore store(file); store.save({}); }
    check(!dictionary_feedback(file).count(old),"clearing learning left recent usage behind");
}
}
int wmain(int argc, wchar_t* argv[]) {
    try {
        check(argc==2,"missing seed");
        pinyin::testing::TestWorkspace workspace;
        check_context(argv[1]);
        check_recency(workspace.root);
        std::cout << "PASS: " << checks << " contextual ranking and decay checks\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n'; return 1;
    }
}
