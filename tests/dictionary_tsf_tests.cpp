#include "tsf_text_store.hpp"
#include "test_workspace.hpp"
#include "pinyin/dictionary_manager.hpp"
#include "pinyin/learning_dictionary.hpp"
#include "pinyin/user_store.hpp"
#include <fstream>
#include <iostream>

namespace {
int checks = 0;
void check(bool value, const char* message) { ++checks; if (!value) throw std::runtime_error(message); }
bool candidate(pinyin::testing::Harness& ime, const wchar_t* text, bool choose = false) {
    using namespace pinyin::testing;
    ComPtr<ITfUIElementMgr> ui; Harness::require(ime.manager.As(&ui), "get UI manager");
    ComPtr<IEnumTfUIElements> enumeration; Harness::require(ui->EnumUIElements(&enumeration), "enumerate UI");
    for (;;) {
        ComPtr<ITfUIElement> element; ULONG fetched = 0;
        if (enumeration->Next(1, &element, &fetched) != S_OK || !fetched) break;
        GUID id{}; element->GetGUID(&id); if (id != candidate_id) continue;
        ComPtr<ITfCandidateListUIElement> list; Harness::require(element.As(&list), "get candidates");
        UINT count = 0; list->GetCount(&count);
        for (UINT index = 0; index < count; ++index) {
            BSTR value = nullptr; Harness::require(list->GetString(index, &value), "read candidate");
            const bool match = std::wstring(value, SysStringLen(value)) == text; SysFreeString(value);
            if (match) {
                if (choose) {
                    for (UINT step = 0; step < index; ++step) Harness::require(ime.key(VK_DOWN) ? S_OK : E_FAIL, "select candidate");
                    Harness::require(ime.key(VK_SPACE) ? S_OK : E_FAIL, "confirm candidate");
                }
                return true;
            }
        }
    }
    return false;
}
}
int wmain(int argc, wchar_t* argv[]) {
    using namespace pinyin; using namespace pinyin::testing;
    const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    try {
        check(argc == 2 && SUCCEEDED(initialized), "test setup failed");
        TestWorkspace workspace; const auto user = default_user_path();
        set_ime_learning(user, false); DictionaryManager manager(default_dictionary_directory());
        Harness ime(argv[1]);
        edit_dictionary(user, {"辅库测试词", "fu ku ce shi ci", 300},false);
        ime.type("fukuceshici");
        check(candidate(ime, L"辅库测试词"), "running TSF did not load an Agent-created dictionary");
        check(ime.key(VK_SPACE) && ime.store->text == L"辅库测试词" && ime.compositions() == 0 && read_user_dictionary(user).empty(),
            "auxiliary candidate could not commit with learning disabled");
        edit_dictionary(user, {"辅库更新词", "fu ku geng xin ci", 300},false); ime.type("fukugengxinci");
        check(candidate(ime, L"辅库更新词"), "Agent additions required restarting the application"); ime.key(VK_ESCAPE);
        edit_dictionary(user, {"辅库测试词", "fu ku ce shi ci",0},true); ime.type("fukuceshici");
        check(!candidate(ime, L"辅库测试词"), "Agent-removed word survived the next composition"); ime.key(VK_ESCAPE);
        const auto imported = workspace.root / L"personal.tsv";
        { std::ofstream file(imported, std::ios::binary); file << "个人导入词ABC\the bing ce shi ci\t4\n"; }
        merge_user_dictionary(user, imported);
        ime.type("hebingceshici");
        check(!candidate(ime, L"个人导入词ABC"), "merge turned learning on against the user's setting"); ime.key(VK_ESCAPE);
        set_ime_learning(user, true); ime.type("hebingceshici");
        check(candidate(ime, L"个人导入词ABC"), "running TSF did not load a merged personal word in the next composition");
        check(ime.key(VK_SPACE) && ime.store->text == L"辅库测试词个人导入词ABC" && ime.compositions() == 0,
            "merged personal candidate did not commit");
        check(read_user_dictionary(user).at({"he bing ce shi ci", "个人导入词ABC"}) == 5,
            "merged personal word did not continue learning from the imported count");
        edit_dictionary(user,{"个人导入词ABC","he bing ce shi ci",12000},false);
        const auto before_main = read_user_dictionary(user);
        set_ime_learning(user, false); ime.type("hebingceshici");
        check(candidate(ime, L"个人导入词ABC"), "running TSF did not load a merged main word with learning disabled");
        check(ime.key(VK_SPACE) && ime.store->text == L"辅库测试词个人导入词ABC个人导入词ABC" &&
            read_user_dictionary(user) == before_main,
            "main word did not commit independently of personal learning");
        ime.close(); check(ime.unload_result == S_OK, "dictionary reload leaked DLL references");
        set_ime_learning(user, true);
        {
            UserStore store(user);
            auto users = store.load(); users[{"tong yi hou tai", "统一后台"}] = 1; store.save(users);
        }
        {
            Harness phrase_ime(argv[1]);
            phrase_ime.type("tongyi");
            check(candidate(phrase_ime, L"统一", true) && phrase_ime.store->text == L"统一" &&
                read_user_dictionary(user).at({"tong yi", "统一"}) == 1,
                "real TSF could not recover and persist a short word from a previously learned phrase");
            phrase_ime.type("tongyihoutai");
            check(candidate(phrase_ime, L"统一", true), "real TSF lost a confirmed phrase prefix");
            check(candidate(phrase_ime, L"后台", true) && phrase_ime.store->text == L"统一统一后台" &&
                read_user_dictionary(user).at({"tong yi", "统一"}) == 2,
                "real TSF lost a selected word when the full phrase committed");
            phrase_ime.close(); check(phrase_ime.unload_result == S_OK, "phrase learning leaked DLL references");
        }
        {
            Harness restarted(argv[1]); restarted.type("tongyi");
            check(restarted.key(VK_SPACE) && restarted.store->text == L"统一",
                "real TSF did not retain the learned short word in a new application");
            restarted.close(); check(restarted.unload_result == S_OK, "restarted phrase learning leaked DLL references");
        }
        {
            TestWorkspace history;
            const auto path = default_user_path();
            const auto base = std::filesystem::path(argv[1]).parent_path() / L"data" / L"base.tsv";
            std::filesystem::create_directories(path.parent_path());
            { std::ofstream old(path.parent_path()/L"main.tsv",std::ios::binary);
              old << "请统一格式\tqing tong yi ge shi\t12000\n我们统一设置\two men tong yi she zhi\t12000\n"; }
            Harness app(argv[1]); app.type("tongyi");
            check(read_user_dictionary(path).empty() && app.key(VK_SPACE) && app.store->text == L"统一" &&
                read_user_dictionary(path) == UserDictionary{{{"tong yi", "统一"}, 1}},
                "TSF did not offer the repeated word from merged history or invented direct selections");
            app.close(); check(app.unload_result == S_OK, "merged history test leaked DLL references");
        }
        // A focused runtime keeps segment selection independent of top-15 ranking.
        {
            TestWorkspace segment_workspace;
            const auto user = default_user_path();
            const auto segment_runtime = workspace.root / L"segments";
            std::filesystem::create_directories(segment_runtime / L"data");
            const auto segment_dll = segment_runtime / L"private_pinyin_ime.dll";
            std::filesystem::copy_file(argv[1], segment_dll);
            { std::ofstream file(segment_runtime / L"data" / L"base.tsv", std::ios::binary);
              file << "技\tji\t10\n术\tshu\t10\n技术\tji shu\t20\n"; }
            {
                Harness spelling(segment_dll.c_str()); spelling.type("jishu");
                check(candidate(spelling, L"技", true), "cannot select the first character of jishu");
                check(candidate(spelling, L"术", true) && spelling.store->text == L"技术" &&
                    spelling.compositions() == 0, "segmented jishu did not commit as one word");
                check(read_user_dictionary(user).at({"ji shu", "技术"}) == 1,
                    "confirmed single-character segments lost the complete word reading");
                spelling.type("jishu");
                check(spelling.key(VK_SPACE) && spelling.store->text == L"技术技术" &&
                    read_user_dictionary(user).at({"ji shu", "技术"}) == 2,
                    "the next composition did not offer or relearn the confirmed word");
                spelling.close(); check(spelling.unload_result == S_OK, "segmented learning leaked DLL references");
            }
            {
                Harness restarted(segment_dll.c_str()); restarted.type("jishu");
                check(restarted.key(VK_SPACE) && restarted.store->text == L"技术" &&
                    read_user_dictionary(user).at({"ji shu", "技术"}) == 3,
                    "a restarted TSF service lost the confirmed word");
                restarted.close(); check(restarted.unload_result == S_OK, "word learning restart leaked DLL references");
            }
        }
        CoUninitialize(); std::cout << "PASS: " << checks << " real TSF supplementary dictionary checks\n"; return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n';
        if (SUCCEEDED(initialized)) CoUninitialize(); return 1;
    }
}
