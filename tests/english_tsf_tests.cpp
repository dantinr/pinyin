#include "tsf_text_store.hpp"
#include "test_workspace.hpp"
#include "language_bar.hpp"
#include <iostream>

namespace {
using namespace pinyin;
using namespace pinyin::ime;
using namespace pinyin::testing;
int checks = 0;
void check(bool condition, const char* message) { ++checks; if (!condition) throw std::runtime_error(message); }
UserDictionary words(const std::filesystem::path& path) { UserStore store(path); return store.load(); }
BOOL probe_key(Harness& ime, WPARAM key, std::initializer_list<int> modifiers = {}) {
    BYTE previous[256]{}, neutral[256]{};
    if (!GetKeyboardState(previous)) throw std::runtime_error("cannot read probe keyboard state");
    struct Restore {
        BYTE* previous;
        ~Restore() { SetKeyboardState(previous); }
    } restore{previous};
    for (const auto modifier : modifiers) neutral[modifier] = modifier == VK_CAPITAL ? 1 : 0x80;
    if (!SetKeyboardState(neutral)) throw std::runtime_error("cannot isolate probe keyboard state");
    BOOL eaten = FALSE;
    Harness::require(ime.keys->OnTestKeyDown(ime.context.Get(), key, 0, &eaten), "probe key with isolated modifiers");
    return eaten;
}
ComPtr<ITfLangBarItemButton> button(Harness& ime) {
    ComPtr<ITfLangBarItemMgr> manager; ComPtr<ITfLangBarItem> item;
    Harness::require(ime.manager.As(&manager), "get language bar manager");
    Harness::require(manager->GetItem(GUID_LBI_INPUTMODE, &item), "get language bar item");
    ComPtr<ITfLangBarItemButton> result; Harness::require(item.As(&result), "get language bar button"); return result;
}
std::wstring label(ITfLangBarItemButton* bar, bool tooltip = false) {
    BSTR value = nullptr;
    Harness::require(tooltip ? bar->GetTooltipString(&value) : bar->GetText(&value), "get language bar text");
    std::wstring result(value, SysStringLen(value)); SysFreeString(value); return result;
}
// A real TSF host receives keys the IME declines. This simulates the host's
// resulting text edits without injecting keys into any desktop application.
void type_app(Harness& ime, const std::string& text) {
    for (const char letter : text) {
        bool handled;
        if (letter >= 'a' && letter <= 'z') handled = ime.key(letter - 'a' + 'A');
        else if (letter >= 'A' && letter <= 'Z') handled = ime.modified_key(letter, {VK_SHIFT});
        else if (letter >= '0' && letter <= '9') handled = ime.key(letter);
        else switch (letter) {
        case ' ': handled = ime.key(VK_SPACE); break;
        case ',': handled = ime.key(VK_OEM_COMMA); break;
        case '.': handled = ime.key(VK_OEM_PERIOD); break;
        case '-': handled = ime.key(VK_OEM_MINUS); break;
        case '\'': handled = ime.key(VK_OEM_7); break;
        case '?': handled = ime.modified_key(VK_OEM_2, {VK_SHIFT}); break;
        case '!': handled = ime.modified_key('1', {VK_SHIFT}); break;
        case ':': handled = ime.modified_key(VK_OEM_1, {VK_SHIFT}); break;
        default: throw std::runtime_error("unsupported host test character");
        }
        if (!handled) { ime.store->insert_external(std::wstring(1, static_cast<wchar_t>(letter))); Harness::pump(); }
    }
}
}
int wmain(int argc, wchar_t* argv[]) {
    const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    try {
        check(argc == 2 && SUCCEEDED(initialized), "test setup failed");
        {
            TestWorkspace workspace;
            Harness ime(argv[1]);
            auto bar = button(ime);
            check(ime.key(VK_LSHIFT) && ime.key_up(VK_LSHIFT) && label(bar.Get()) == L"英",
                "solo Shift did not enable manual English");
            type_app(ime, "sdlfksdf");

            check(ime.key(VK_LSHIFT), "missed Shift down before the opening parenthesis");
            // A host can deliver the real key event without a preceding probe.
            BOOL eaten = TRUE;
            Harness::require(ime.keys->OnKeyDown(ime.context.Get(), '9', 0, &eaten), "handle Shift+9 without a probe");
            check(!eaten, "manual English swallowed Shift+9");
            ime.store->insert_external(L"(");
            check(!ime.key_up(VK_LSHIFT) && label(bar.Get()) == L"英",
                "typing an opening parenthesis switched manual English to Chinese");
            type_app(ime, "asdf");
            check(ime.store->text == L"sdlfksdf(asdf" && ime.compositions() == 0,
                "letters after an opening parenthesis did not pass through in manual English");

            check(ime.key(VK_RSHIFT), "missed Shift down before the closing parenthesis");
            check(!ime.modified_key('0', {VK_SHIFT}), "manual English swallowed Shift+0");
            ime.store->insert_external(L")");
            constexpr LPARAM previous_key_down = 1L << 30;
            Harness::require(ime.keys->OnKeyDown(ime.context.Get(), VK_RSHIFT, previous_key_down, &eaten),
                "handle repeated Shift after the chord");
            check(!ime.key_up(VK_RSHIFT) && label(bar.Get()) == L"英",
                "a repeated Shift press re-armed the switch after a closing parenthesis");

            check(ime.key(VK_RSHIFT) && ime.key_up(VK_RSHIFT) && label(bar.Get()) == L"中",
                "solo Shift did not restore Chinese after a chord");
            ime.type("nihao");
            check(ime.key(VK_SPACE) && ime.store->text == L"sdlfksdf(asdf)你好" && ime.compositions() == 0,
                "pinyin did not commit after explicitly switching back to Chinese");
            bar.Reset();
            ime.close();
            check(ime.unload_result == S_OK, "manual English test leaked DLL references");
        }
        {
            TestWorkspace priority_workspace; const auto path = default_user_path();
            for (const auto chinese_punctuation : {true, false}) {
                set_chinese_punctuation(path, chinese_punctuation);
                for (const auto* spelling : {"wenti", "went", "wt"}) {
                    for (const auto ending : {VK_SPACE, VK_OEM_COMMA}) {
                        Harness ime(argv[1]); auto bar = button(ime); auto expected = words(path);
                        ime.type(spelling);
                        check(ime.store->text == wide(spelling) && ime.compositions() == 1 && label(bar.Get()) == L"中",
                            "typing a full or mixed pinyin word committed it before confirmation");
                        check(probe_key(ime, ending) && probe_key(ime, ending) && ime.store->text == wide(spelling) &&
                            label(bar.Get()) == L"中", "confirmation probing changed mixed-pinyin text or language mode");
                        const auto suffix = ending == VK_SPACE ? L"" : chinese_punctuation ? L"，" : L",";
                        ++expected[{"wen ti", "问题"}];
                        check(ime.key(ending) && ime.store->text == std::wstring(L"问题") + suffix && ime.compositions() == 0 &&
                            label(bar.Get()) == L"中" && words(path) == expected,
                            "automatic English displaced or failed to learn the confirmed Chinese mixed-pinyin word");
                        bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "mixed-pinyin priority leaked DLL references");
                    }
                }
            }
            {
                Harness ime(argv[1]); auto bar = button(ime); const auto previous = words(path);
                ime.type("went");
                check(ime.key(VK_RETURN) && ime.store->text == L"went" && ime.compositions() == 0 &&
                    label(bar.Get()) == L"中" && words(path) == previous,
                    "raw Enter submission of mixed pinyin unexpectedly enabled English or learned text");
                ime.store->insert_external(L" "); type_app(ime, "Went");
                check(ime.key(VK_SPACE) && ime.store->text == L"went Went " && label(bar.Get()) == L"英" &&
                    words(path) == previous, "explicit capitalized English was blocked by Chinese mixed-pinyin priority");
                bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "explicit English priority leaked DLL references");
            }
        }
        TestWorkspace workspace; const auto path = default_user_path();
        for (const auto automatic : {true, false}) {
            set_automatic_english(path, automatic);
            for (const auto chinese_punctuation : {true, false}) {
                set_chinese_punctuation(path, chinese_punctuation);
                for (const auto* example : {"chatGPT", "openAI", "userID", "aBcD"}) {
                    for (const auto ending : {VK_RETURN, VK_SPACE, VK_OEM_MINUS}) {
                        Harness ime(argv[1]); const auto previous = words(path);
                        type_app(ime, example);
                        check(ime.store->text == wide(example) && ime.compositions() == 1,
                            "a mixed-case word was split between the host and the IME");
                        const auto suffix = ending == VK_SPACE ? L" " : ending == VK_OEM_MINUS ? L"-" : L"";
                        check(ime.key(ending) && ime.store->text == wide(example) + suffix && ime.compositions() == 0 &&
                            words(path) == previous, "mixed-case confirmation reordered, converted or learned English");
                        ime.close(); check(ime.unload_result == S_OK, "mixed-case word leaked DLL references");
                    }
                }
            }
        }
        set_automatic_english(path, true); set_chinese_punctuation(path, true);
        {
            Harness ime(argv[1]); auto bar = button(ime); const auto previous = words(path);
            ime.type("chat");
            check(probe_key(ime, 'G', {VK_SHIFT}) && probe_key(ime, 'G', {VK_SHIFT}) &&
                ime.store->text == L"chat" && ime.compositions() == 1 && label(bar.Get()) == L"中",
                "uppercase probing changed text or passed through before its lowercase prefix");
            ime.store->reject_writes = true;
            check(!ime.modified_key('G', {VK_SHIFT}) && ime.store->text == L"chat" && ime.compositions() == 1,
                "rejected uppercase edit consumed or altered the pending word");
            ime.store->reject_writes = false;
            ime.key(VK_SHIFT); type_app(ime, "GPT");
            check(!ime.key_up(VK_SHIFT) && ime.store->text == L"chatGPT" && ime.compositions() == 1 &&
                ime.key(VK_RETURN) && ime.store->text == L"chatGPT" && words(path) == previous,
                "held Shift, rollback or uppercase release reordered a mixed-case word");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "mixed-case rollback leaked DLL references");
        }
        {
            Harness ime(argv[1]); const auto previous = words(path); ime.type("chat");
            check(ime.modified_key('G', {VK_CAPITAL}) && ime.modified_key('P', {VK_CAPITAL}) &&
                ime.modified_key('T', {VK_CAPITAL}) && ime.store->text == L"chatGPT" &&
                ime.modified_key(VK_RETURN, {VK_CAPITAL}) && ime.compositions() == 0 && words(path) == previous,
                "CapsLock suffix escaped its pending lowercase composition");
            ime.close(); check(ime.unload_result == S_OK, "CapsLock mixed-case word leaked DLL references");
        }
        {
            Harness ime(argv[1]); type_app(ime, "chatG");
            check(ime.modified_key('P', {VK_CAPITAL, VK_SHIFT}) && ime.modified_key('T', {VK_CAPITAL}) &&
                ime.store->text == L"chatGpT" && ime.key(VK_RETURN),
                "Shift and CapsLock did not combine correctly inside literal composition");
            type_app(ime, "chatGPT"); check(ime.key(VK_ESCAPE) && ime.store->text == L"chatGpT" && ime.compositions() == 0,
                "mixed-case Escape retained an unfinished suffix");
            ime.close(); check(ime.unload_result == S_OK, "mixed-case cancellation leaked DLL references");
        }
        for (const auto automatic : {true, false}) {
            set_automatic_english(path, automatic);
            for (const auto chinese_punctuation : {true, false}) {
                set_chinese_punctuation(path, chinese_punctuation);
                for (const auto& prefix : {"user", "User", "qwerty", "can"}) {
                    Harness ime(argv[1]); const auto previous = words(path);
                    type_app(ime, prefix);
                    BOOL eaten = FALSE;
                    eaten = probe_key(ime, VK_OEM_MINUS);
                    eaten = probe_key(ime, VK_OEM_MINUS);
                    check(eaten && ime.store->text == wide(prefix) && ime.compositions() == 1,
                        "hyphen probing passed through or changed the pending English word");
                    check(ime.key(VK_OEM_MINUS) && ime.store->text == wide(std::string(prefix) + '-') && ime.compositions() == 0,
                        "hyphen did not atomically commit the preceding English word in order");
                    type_app(ime, "agent"); ime.key(VK_RETURN);
                    check(ime.store->text == wide(std::string(prefix) + "-agent") && ime.compositions() == 0 && words(path) == previous,
                        "hyphenated English was reordered, converted to Chinese, or learned");
                    ime.close(); check(ime.unload_result == S_OK, "hyphenated English leaked DLL references");
                }
            }
        }
        set_automatic_english(path, true); set_chinese_punctuation(path, true);
        {
            Harness ime(argv[1]); auto bar = button(ime); const auto previous = words(path);
            ime.type("user"); ime.store->reject_writes = true;
            check(!ime.key(VK_OEM_MINUS) && ime.store->text == L"user" && ime.compositions() == 1 && label(bar.Get()) == L"中" &&
                words(path) == previous, "rejected hyphen commit consumed the word or changed English mode");
            ime.store->reject_writes = false;
            type_app(ime, "--agent-");
            check(ime.store->text == L"user--agent-" && ime.compositions() == 0 && words(path) == previous,
                "consecutive or trailing hyphens moved after a rejected commit");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "rejected hyphen commit leaked DLL references");
        }
        {
            Harness ime(argv[1]); auto bar = button(ime);
            ime.type("hello");
            check(ime.store->text == L"hello" && ime.compositions() == 1 && label(bar.Get()) == L"中",
                "English was confirmed before its delimiter");
            BOOL eaten = FALSE;
            eaten = probe_key(ime, VK_SPACE);
            eaten = probe_key(ime, VK_SPACE);
            check(label(bar.Get()) == L"中" && ime.store->text == L"hello", "key probing changed English state or text");
            check(ime.key(VK_SPACE) && ime.store->text == L"hello " && ime.compositions() == 0 && label(bar.Get()) == L"英",
                "English space selected Chinese or lost its space");
            check(label(bar.Get(), true).find(L"自动识别") != std::wstring::npos, "automatic English tooltip missing");
            type_app(ime, "world, how are you? I'm fine.  2026!");
            check(ime.store->text == L"hello world, how are you? I'm fine.  2026!" && ime.compositions() == 0 && words(path).empty(),
                "English sentence lost spaces, case, punctuation, digits, or learned application text");
            eaten = probe_key(ime, VK_RETURN);
            check(eaten && label(bar.Get()) == L"英", "Return probing ended the English segment");
            check(!ime.key(VK_RETURN) && label(bar.Get()) == L"中", "English Return was swallowed or did not restore Chinese");
            ime.store->insert_external(L"\n"); ime.type("nh"); ime.key(VK_SPACE);
            check(ime.store->text == L"hello world, how are you? I'm fine.  2026!\n你好" && words(path).at({"ni hao", "你好"}) == 1,
                "Chinese input or learning did not resume after the English sentence");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "English sentence leaked DLL references");
        }
        for (const auto& example : {std::string("Hello world!"), std::string("HELLO world!"),
                                    std::string("I am happy."), std::string("You are welcome."), std::string("don't do that!"),
                                    std::string("hello, world!")}) {
            Harness ime(argv[1]); auto bar = button(ime); const auto previous = words(path);
            type_app(ime, example);
            check(ime.store->text == std::wstring(example.begin(), example.end()) && ime.compositions() == 0 &&
                label(bar.Get()) == L"英" && words(path) == previous, "capitalized word, contraction, or initial English punctuation failed");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "capitalized English leaked DLL references");
        }
        for (const auto* seed : {"Hello", "hello", "HELLO"}) {
            Harness ime(argv[1]); auto bar = button(ime); const auto previous = words(path);
            const auto expected = wide(seed); type_app(ime, seed);
            ime.store->reject_writes = true;
            check(!ime.key(VK_RETURN) && ime.store->text == expected && ime.compositions() == 1 && label(bar.Get()) == L"中",
                "failed English Enter confirmation consumed the word or changed mode");
            ime.store->reject_writes = false;
            check(ime.key(VK_RETURN) && ime.store->text == expected && ime.compositions() == 0 && label(bar.Get()) == L"英",
                "Enter-confirmed English did not enter the same automatic mode as Space confirmation");
            BOOL eaten = FALSE;
            eaten = probe_key(ime, VK_SPACE);
            eaten = probe_key(ime, VK_SPACE);
            check(!eaten && ime.store->text == expected && label(bar.Get()) == L"英",
                "Enter-confirmed English intercepted a space or wrote during probing");
            type_app(ime, " world  ");
            check(ime.store->text == expected + L" world  " && ime.compositions() == 0 && words(path) == previous,
                "Enter-confirmed English lost subsequent spaces or restarted pinyin");
            check(!ime.key_up(VK_SPACE) && !ime.key(VK_RETURN) && label(bar.Get()) == L"中",
                "English sentence boundary swallowed a key or retained automatic English");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "Enter-confirmed English leaked DLL references");
        }
        {
            Harness ime(argv[1]); auto bar = button(ime);
            BOOL eaten = TRUE;
            eaten = probe_key(ime, VK_SPACE);
            check(!eaten && !ime.key(VK_SPACE) && ime.store->text.empty(), "idle Chinese mode claimed an unhandled space");
            ime.type("nh"); ime.key(VK_RETURN);
            eaten = probe_key(ime, VK_SPACE);
            check(!eaten && label(bar.Get()) == L"中", "raw-pinyin Enter left Space claimed as candidate selection");
            type_app(ime, " ");
            check(ime.store->text == L"nh " && ime.compositions() == 0, "raw-pinyin Enter lost its following space");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "idle-space handling leaked DLL references");
        }
        {
            Harness ime(argv[1]); auto bar = button(ime); const auto previous = words(path);
            check(ime.key(VK_SHIFT) && ime.modified_key('H', {VK_SHIFT}) && !ime.key_up(VK_SHIFT) &&
                ime.store->text == L"H" && ime.compositions() == 1 && label(bar.Get()) == L"中",
                "initial Shift+letter was committed or toggled the mode");
            check(ime.key(VK_ESCAPE) && ime.store->text.empty() && ime.compositions() == 0,
                "Escape left the initial uppercase letter committed");
            type_app(ime, "Hello"); ime.key(VK_HOME); ime.key(VK_DELETE);
            check(ime.store->text == L"ello" && ime.compositions() == 1, "literal caret editing split the word");
            check(ime.modified_key('H', {VK_SHIFT}), "uppercase insertion at the literal caret was passed to the host");
            ime.key(VK_END); ime.key(VK_BACK); type_app(ime, "o");
            check(ime.store->text == L"Hello" && ime.compositions() == 1, "literal backspace committed the initial capital");
            ime.store->reject_writes = true;
            check(!ime.key(VK_SPACE) && ime.store->text == L"Hello" && ime.compositions() == 1 && label(bar.Get()) == L"中",
                "failed literal commit consumed the word or enabled automatic English");
            ime.store->reject_writes = false;
            check(ime.key(VK_SPACE) && ime.store->text == L"Hello " && ime.compositions() == 0 && label(bar.Get()) == L"英" &&
                words(path) == previous, "literal commit did not preserve the whole word, space, or learning state");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "literal editing leaked DLL references");
        }
        {
            set_automatic_english(path, false);
            Harness ime(argv[1]); auto bar = button(ime); const auto previous = words(path);
            type_app(ime, "You");
            check(ime.store->text == L"You" && ime.compositions() == 1, "automatic-English opt-out bypassed uppercase composition");
            ime.key(VK_SPACE);
            check(ime.store->text == L"You " && ime.compositions() == 0 && label(bar.Get()) == L"中",
                "uppercase word became Chinese or lost its space with automatic English disabled");
            type_app(ime, "Version2026");
            check(ime.store->text == L"You Version2026" && ime.compositions() == 1, "literal digits split or committed the uppercase word");
            ime.key(VK_RETURN); type_app(ime, "I'm!");
            check(ime.store->text == L"You Version2026I'm!" && ime.compositions() == 0 && words(path) == previous,
                "uppercase contraction used Chinese punctuation or became learnable");
            type_app(ime, "H"); ime.key(VK_BACK); ime.type("nh"); ime.key(VK_SPACE);
            check(ime.store->text == L"You Version2026I'm!你好", "deleting the final uppercase character did not restore Chinese input");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "disabled automatic-English literal input leaked references");
            set_automatic_english(path, true);
        }
        for (const auto& spelling : {"you", "he", "she", "can", "men", "niha", "beijin", "nh"}) {
            Harness ime(argv[1]); auto bar = button(ime); ime.type(spelling); ime.key(VK_SPACE);
            check(label(bar.Get()) == L"中" && ime.store->text != wide(std::string(spelling) + ' '),
                "English detection displaced ambiguous pinyin, completion, or abbreviation");
            ime.key(VK_ESCAPE); bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "ambiguous pinyin leaked references");
        }
        {
            Harness ime(argv[1]); auto bar = button(ime); const auto previous = words(path);
            ime.type("hello"); ime.store->reject_writes = true;
            check(!ime.key(VK_SPACE) && ime.store->text == L"hello" && ime.compositions() == 1 && label(bar.Get()) == L"中" &&
                words(path) == previous, "rejected English commit consumed input or changed mode");
            ime.store->reject_writes = false; ime.key(VK_SPACE); type_app(ime, "world");
            check(ime.store->text == L"hello world" && label(bar.Get()) == L"英" && words(path) == previous,
                "English could not recover after a rejected write");
            check(ime.key(VK_SHIFT) && ime.key_up(VK_SHIFT) && label(bar.Get()) == L"中", "solo Shift did not exit automatic English");
            ime.type("nh"); ime.key(VK_SPACE);
            check(ime.store->text == L"hello world你好", "Shift exit did not restore pinyin");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "rejected English leaked references");
        }
        {
            Harness ime(argv[1]); auto bar = button(ime);
            ime.type("hello"); ime.key(VK_SPACE); ime.keys->OnSetFocus(FALSE); Harness::pump();
            check(label(bar.Get()) == L"中" && ime.store->text == L"hello ", "focus loss retained automatic English or changed text");
            ime.type("nh"); ime.key(VK_SPACE);
            check(ime.store->text == L"hello 你好", "focus return did not restore pinyin");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "English focus loss leaked references");
        }
        for (const auto key : {VK_TAB, VK_ESCAPE, VK_LEFT, VK_HOME}) {
            Harness ime(argv[1]); auto bar = button(ime); ime.type("hello"); ime.key(VK_SPACE);
            check(!ime.key(key) && label(bar.Get()) == L"中", "English boundary/navigation key was swallowed or retained the mode");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "English boundary leaked references");
        }
        {
            Harness ime(argv[1]); auto bar = button(ime); ime.type("hello"); ime.key(VK_SPACE);
            ComPtr<TextStore> next_store; next_store.Attach(new TextStore);
            ComPtr<ITfDocumentMgr> next_document; ComPtr<ITfContext> next_context; TfEditCookie cookie = 0;
            Harness::require(ime.manager->CreateDocumentMgr(&next_document), "create next input field");
            Harness::require(next_document->CreateContext(ime.client, 0, next_store.Get(), &next_context, &cookie), "create next field context");
            Harness::require(next_document->Push(next_context.Get()), "push next field context");
            Harness::require(ime.manager->SetFocus(next_document.Get()), "focus next input field"); Harness::pump();
            check(label(bar.Get()) == L"中" && ime.store->text == L"hello ", "automatic English leaked into a different input field");
            auto original_context = ime.context; ime.context = next_context;
            ime.type("nh"); ime.key(VK_SPACE);
            check(next_store->text == L"你好" && ime.compositions() == 0, "new input field did not resume Chinese composition");
            ime.context = original_context; original_context.Reset();
            Harness::require(ime.manager->SetFocus(ime.document.Get()), "restore original input field"); Harness::pump();
            next_document->Pop(TF_POPF_ALL); next_context.Reset(); next_document.Reset(); next_store.Reset();
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "English field transition leaked references");
        }
        {
            Harness ime(argv[1]); auto bar = button(ime); ime.type("hello"); ime.key(VK_SPACE);
            check(!ime.modified_key(VK_RETURN, {VK_CONTROL}) && label(bar.Get()) == L"中", "Ctrl+Enter retained automatic English");
            ime.type("hello"); ime.key(VK_ESCAPE);
            check(label(bar.Get()) == L"中", "cancelled English entered automatic mode");
            ime.type("hello"); ime.key(VK_DOWN); ime.key(VK_UP); ime.key(VK_SPACE);
            check(label(bar.Get()) == L"中", "explicit candidate navigation was overridden by English detection");
            ime.key(VK_ESCAPE); bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "explicit Chinese selection leaked references");
        }
        {
            Harness ime(argv[1]); auto bar = button(ime); ime.type("hello"); ime.key(VK_SPACE);
            set_automatic_english(path, false);
            check(!ime.key(VK_RETURN) &&
                !read_ime_settings(path).automatic_english && label(bar.Get()) == L"中",
                "external opt-out did not persist or exit automatic English");
            ime.type("hello"); ime.key(VK_SPACE);
            check(label(bar.Get()) == L"中", "disabled automatic English still changed mode");
            ime.key(VK_ESCAPE); bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "English setting leaked references");
        }
        {
            Harness ime(argv[1]); auto bar = button(ime); ime.type("hello"); ime.key(VK_SPACE);
            check(label(bar.Get()) == L"中", "restart lost the automatic English opt-out");
            ime.key(VK_ESCAPE); ime.key(VK_RETURN);
            // Earlier opt-out checks can learn a Chinese abbreviation for
            // lowercase hello. Use explicit English to isolate settings refresh.
            set_automatic_english(path, true); ime.store->insert_external(L" "); type_app(ime, "Hello"); ime.key(VK_SPACE);
            check(label(bar.Get()) == L"英", "active application did not refresh external English settings");
            set_chinese_punctuation(path, false); set_ime_learning(path, false);
            check(!ime.key(VK_RETURN), "English Enter was swallowed with other settings disabled");
            ime.store->insert_external(L"\n"); type_app(ime, "hello, world!");
            check(label(bar.Get()) == L"英", "punctuation/learning opt-out disabled English recognition");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "external English settings leaked references");
            set_chinese_punctuation(path, true); set_ime_learning(path, true);
        }
        for (const auto scope : {IS_PASSWORD, IS_NUMERIC_PIN}) {
            Harness ime(argv[1], scope); auto bar = button(ime); const auto previous = words(path);
            type_app(ime, "Hello world");
            check(ime.store->text == L"Hello world" && ime.compositions() == 0 && label(bar.Get()) == L"中" && words(path) == previous,
                "automatic English entered password/PIN composition or learning");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "password English leaked references");
        }
        for (const auto scope : {IS_URL, IS_EMAIL_SMTPEMAILADDRESS}) {
            Harness ime(argv[1], scope); auto bar = button(ime); type_app(ime, "hello,");
            check(label(bar.Get()) == L"中" && ime.store->text == L"hello,", "literal InputScope was overridden by automatic English");
            ime.type("nh"); ime.key(VK_SPACE); check(ime.store->text == L"hello,你好", "literal field lost explicit Chinese selection");
            bar.Reset(); ime.close(); check(ime.unload_result == S_OK, "literal English leaked references");
        }
        for (const auto automatic : {true, false}) {
            set_automatic_english(path, automatic);
            for (const auto scope : {IS_DEFAULT, IS_URL}) {
                for (const auto ending : {VK_RETURN, VK_SPACE, VK_OEM_MINUS}) {
                    Harness ime(argv[1], scope); const auto previous = words(path);
                    type_app(ime, "v2");
                    check(ime.store->text == L"v2" && ime.compositions() == 1,
                        "v2 was reordered or split between the pending composition and host text");
                    type_app(ime, "ray2026");
                    check(ime.store->text == L"v2ray2026" && ime.compositions() == 1,
                        "subsequent lowercase letters or digits escaped the alphanumeric composition");
                    const auto suffix = ending == VK_SPACE ? L" " : ending == VK_OEM_MINUS ? L"-" : L"";
                    check(ime.key(ending) && ime.store->text == std::wstring(L"v2ray2026") + suffix &&
                        ime.compositions() == 0 && words(path) == previous,
                        "alphanumeric confirmation reordered, converted or learned a command");
                    ime.close(); check(ime.unload_result == S_OK, "alphanumeric input leaked DLL references");
                }
            }
        }
        {
            Harness ime(argv[1]); const auto previous = words(path); ime.type("v");
            check(probe_key(ime, '2') && probe_key(ime, '2') && ime.store->text == L"v" && ime.compositions() == 1,
                "digit probing passed through or changed the pending prefix");
            ime.store->reject_writes = true;
            check(!ime.key('2') && ime.store->text == L"v" && ime.compositions() == 1,
                "failed alphanumeric update consumed a digit or changed the composition");
            ime.store->reject_writes = false;
            check(ime.key('2') && ime.store->text == L"v2", "digit retry lost the lowercase prefix");
            ime.key(VK_LEFT); check(ime.key('0') && ime.store->text == L"v02", "digit insertion ignored the composition caret");
            ime.key(VK_DELETE); ime.key(VK_END); type_app(ime, "ray");
            check(ime.store->text == L"v0ray" && ime.key(VK_ESCAPE) && ime.store->text.empty() &&
                ime.compositions() == 0 && words(path) == previous,
                "alphanumeric editing or cancellation left host text behind");
            ime.close(); check(ime.unload_result == S_OK, "alphanumeric rollback leaked DLL references");
        }
        {
            Harness ime(argv[1]); const auto previous = words(path); ime.type("v");
            check(ime.key(VK_NUMPAD2) && ime.key(VK_NUMPAD0) && ime.store->text == L"v20" &&
                ime.compositions() == 1 && ime.key(VK_RETURN) && words(path) == previous,
                "numeric keypad digits escaped the pending lowercase composition");
            type_app(ime, "nihao0");
            check(ime.store->text == L"v20nihao0" && ime.key(VK_SPACE) && ime.store->text == L"v20nihao0 " &&
                words(path) == previous, "zero beside Chinese candidates reordered or learned the raw spelling");
            ime.type("nh"); check(ime.key('1') && ime.store->text == L"v20nihao0 你好" && ime.compositions() == 0,
                "digit fallback broke normal Chinese candidate selection");
            ime.close(); check(ime.unload_result == S_OK, "numeric keypad input leaked DLL references");
        }
        {
            Harness ime(argv[1]); const auto previous = words(path); ime.type("v");
            check(probe_key(ime, '2', {VK_CAPITAL}) && ime.modified_key('2', {VK_CAPITAL}) &&
                ime.store->text == L"v2" && ime.compositions() == 1 && ime.modified_key(VK_RETURN, {VK_CAPITAL}) &&
                ime.compositions() == 0 && words(path) == previous,
                "CapsLock toggled during composition let a digit escape its lowercase prefix");
            ime.close(); check(ime.unload_result == S_OK, "CapsLock alphanumeric input leaked DLL references");
        }
        CoUninitialize(); std::cout << "PASS: " << checks << " real TSF automatic English checks\n"; return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n';
        if (SUCCEEDED(initialized)) CoUninitialize(); return 1;
    }
}
