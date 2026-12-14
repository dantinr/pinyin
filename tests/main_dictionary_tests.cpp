#include "pinyin/learning_dictionary.hpp"
#include "test_workspace.hpp"
#include <fstream>
#include <iostream>
#include <thread>
#include <atomic>

namespace {
int checks = 0;
void check(bool value, const char* message) { ++checks; if (!value) throw std::runtime_error(message); }
void write(const std::filesystem::path& path, const std::string& bytes) {
    std::ofstream file(path, std::ios::binary);
    if (!(file << bytes)) throw std::runtime_error("cannot write test dictionary");
}
std::string read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
template<class Action> void rejects(Action action, const char* message) {
    bool failed = false;
    try { action(); } catch (const std::exception&) { failed = true; }
    check(failed, message);
}
}
int main() {
    using namespace pinyin;
    try {
        testing::TestWorkspace workspace;
        const auto base = workspace.root / L"base.tsv", user = default_user_path();
        const auto root = user.parent_path();
        const auto old = root / L"words.user.tsv", main = root / L"main.tsv";
        std::filesystem::create_directories(root / L"dictionaries");
        write(base, "同意\ttong yi\t8000\n统一\ttong yi\t3000\n电脑\tdian nao\t400\n");
        write(main, "统一\ttong yi\t3000\n自定义\tzi ding yi\t12000\n统一格式\ttong yi ge shi\t12000\n");
        write(old, "电脑\tdian nao\t15\n统一格式\ttong yi ge shi\t1\n我来统一设置\two lai tong yi she zhi\t1\n");
        write(root / L"words.user.tsv.local-sync.enabled","v1\n");
        write(root / L"dictionaries"/L"tech.tsv","电脑\tdian nao\t900\n芯片\txin pian\t800\n");
        write(root / L"dictionaries"/L"paused.tsv","停用\tting yong\t9999\n");
        write(root / L"dictionaries"/L"paused.tsv.disabled","");
        const auto before = read(old), original = read(main);
        prepare_dictionary(user,base);
        const auto totals = dictionary_totals(user);
        check(totals.texts == 7 && totals.readings == 7 && totals.selections == 17,"wrong unified totals");
        check(!std::filesystem::exists(root / L"words.user.tsv.local-sync.enabled"),"legacy worker not retired");
        check(read(old)==before && read(main)==original,"migration modified originals");
        LearningDictionary one(base,user); one.refresh();
        auto lookup = [&](const char* spelling) { return one.lexicon().lookup(spelling,one.users()); };
        check(lookup("diannao").at(0).selections==15 && lookup("diannao").at(0).weight==900,"counts confused with weights");
        check(lookup("tingyong").empty() && lookup("xinpian").at(0).text=="芯片","disabled dictionary migrated");
        check(lookup("tongyi").at(0).text=="统一" && lookup("tongyi").at(0).phrase_support==2,"sentence duplicated or lost");
        check(lookup("zidingyi").at(0).selections==0,"main weight became a selection");
        check(one.remember({InputAction::commit,"电脑","dian nao"}),"cannot learn in database");
        prepare_dictionary(user,base);
        check(read_user_dictionary(user).at({"dian nao","电脑"})==16,"reopen reset a selection");
        set_ime_learning(user,false); one.refresh();
        check(one.users().empty() && lookup("diannao").at(0).selections==0 && lookup("zidingyi").size()==1 &&
            lookup("wolaitongyishezhi").empty(),"opt out removed stored vocabulary or retained private history");
        set_ime_learning(user,true); one.refresh();
        {
            UserStore busy(user);
            check(!one.remember({InputAction::commit,"电脑","dian nao"}) &&
                one.users().at({"dian nao","电脑"})==17, "writer contention dropped pending selection");
            one.refresh();
            check(one.users().at({"dian nao","电脑"})==17, "busy read double-counted pending selection");
        }
        one.refresh(); one.refresh();
        check(read_user_dictionary(user).at({"dian nao","电脑"})==17, "retry did not publish exactly once");
        const auto copy = workspace.root / L"export.tsv";
        check(export_dictionary(user,copy,false)==7, "incomplete unified export");
        rejects([&]{ export_dictionary(user,user,true); }, "overwrote active database");
        const auto fresh = workspace.root / L"new" / L"dictionary.db";
        prepare_dictionary(fresh,base);
        import_dictionary(fresh,copy); import_dictionary(fresh,copy);
        check(dictionary_totals(fresh).readings==7 && read_user_dictionary(fresh)==read_user_dictionary(user),
            "backup restore lost weights or inflated counts");
        edit_dictionary(user,{"芯片","xin pian",0},true); one.refresh();
        check(lookup("xinpian").empty(),"running app failed to load edits");
        write(base,"新增\txin zeng\t80\n电脑\tdian nao\t500\n");
        prepare_dictionary(user,base); one.refresh();
        check(lookup("xinzeng").size()==1 && lookup("xinpian").empty() && lookup("diannao").at(0).selections==17,
            "seed update restored a deleted word or lost counts");
        { UserStore store(user); store.save({}); }
        prepare_dictionary(user,base); one.refresh();
        check(one.users().empty() && lookup("zidingyi").size()==1 && lookup("wolaitongyishezhi").empty(),
            "cleared learning was resurrected from original files");
        const auto broken = workspace.root / L"broken" / L"dictionary.db";
        std::filesystem::create_directories(broken.parent_path());
        write(broken.parent_path()/L"words.user.tsv","不合法\tbad\t10\n");
        rejects([&]{prepare_dictionary(broken,base);},"invalid legacy data marked migrated");
        write(broken.parent_path()/L"words.user.tsv","电脑\tdian nao\t3\n");
        prepare_dictionary(broken,base);
        check(read_user_dictionary(broken).at({"dian nao","电脑"})==3,"migration was not retried");
        LearningDictionary two(base,user); two.refresh();
        auto type = [&](LearningDictionary& engine) {
            for (int i=0;i<10;++i) engine.remember({InputAction::commit,"电脑","dian nao"});
        };
        std::thread a(type,std::ref(one)), b(type,std::ref(two)); a.join(); b.join();
        one.refresh(); two.refresh();
        check(read_user_dictionary(user).at({"dian nao","电脑"})==20,"two apps lost concurrent selections");
        std::cout << "PASS: " << checks << " unified storage checks\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n'; return 1;
    }
}
