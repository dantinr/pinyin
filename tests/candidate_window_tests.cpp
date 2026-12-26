#include "candidate_window.hpp"
#include "candidate_palette.hpp"
#include <algorithm>
#include <iostream>

namespace pinyin::ime {
HINSTANCE module = GetModuleHandleW(nullptr);
std::atomic<long> objects{0};
std::atomic<long> server_locks{0};
}
namespace {
int checks = 0;
void check(bool condition, const char* message) {
    ++checks; if (!condition) throw std::runtime_error(message);
}
struct Owner {
    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"Private Pinyin lifecycle test",
        WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, pinyin::ime::module, nullptr);
    Owner() { if (!window) throw std::runtime_error("cannot create test owner"); }
    ~Owner() { if (window) DestroyWindow(window); }
};
struct Search { HWND owner, result = nullptr; unsigned count = 0; };
BOOL CALLBACK collect(HWND window, LPARAM parameter) {
    auto& search = *reinterpret_cast<Search*>(parameter);
    wchar_t name[80]{}; GetClassNameW(window, name, 80);
    if (std::wstring(name) == L"PrivatePinyin.Candidate.4ea569f1" && GetWindow(window, GW_OWNER) == search.owner) {
        search.result = window; ++search.count;
    }
    return TRUE;
}
Search candidates(HWND owner) {
    Search search{owner}; EnumThreadWindows(GetCurrentThreadId(), collect, reinterpret_cast<LPARAM>(&search)); return search;
}
std::vector<COLORREF> marker_pixels(HWND window, bool right, bool first = false) {
    const auto dpi = GetDpiForWindow(window);
    const auto font = CreateFontW(-MulDiv(16, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    HDC dc = GetDC(window); const auto previous = SelectObject(dc, font);
    SIZE letter{}, marker{};
    GetTextExtentPoint32W(dc, L"n", 1, &letter); GetTextExtentPoint32W(dc, L"|", 1, &marker);
    RECT area{}; GetClientRect(window, &area);
    const int padding = MulDiv(10, dpi, 96);
    const int x = right ? area.right - padding - marker.cx : padding + (first ? 0 : letter.cx);
    std::vector<COLORREF> pixels;
    for (int y = padding; y < padding + MulDiv(28, dpi, 96); ++y)
        for (int column = 0; column < marker.cx; ++column) pixels.push_back(GetPixel(dc, x + column, y));
    SelectObject(dc, previous); ReleaseDC(window, dc); DeleteObject(font);
    return pixels;
}
}
int main() {
    using namespace pinyin;
    using namespace pinyin::ime;
    try {
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Lexicon lexicon;
        for (int i = 0; i < 12; ++i) lexicon.add({"词" + std::to_string(i), "ni hao", static_cast<std::uint64_t>(100 - i)});
        InputSession input; for (auto ch : std::string("nihao")) input.handle(InputKey::letter, ch, lexicon);
        RECT caret{24, 24, 28, 44};
        Owner first, second;
        {
            CandidateWindow popup, other;
            popup.show(input, caret, first.window, [](std::size_t) {}, L"无痕");
            const auto shown = candidates(first.window);
            check(shown.count == 1 && popup.visible(), "candidate popup was not created");
            RECT area{}; GetClientRect(shown.result, &area);
            const auto dpi = GetDpiForWindow(shown.result);
            const int selected_y = MulDiv(10, dpi, 96) + MulDiv(28, dpi, 96) + MulDiv(28, dpi, 96) / 2;
            HDC dc = GetDC(shown.result);
            const auto pixel = GetPixel(dc, area.right / 2, selected_y); ReleaseDC(shown.result, dc);
            check(pixel == GetSysColor(COLOR_HIGHLIGHT), "first paint did not render the selected row");
            HIGHCONTRASTW contrast{sizeof(contrast)};
            SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
            const bool high_contrast = !!(contrast.dwFlags & HCF_HIGHCONTRASTON);
            const CandidateColors custom{true, RGB(24, 30, 40), RGB(245, 195, 66)};
            popup.show(input, caret, first.window, [](std::size_t) {}, L"本地学习", custom);
            dc = GetDC(shown.result);
            const auto background = GetPixel(dc, 1, 1);
            const auto highlight = GetPixel(dc, area.right / 2, selected_y);
            ReleaseDC(shown.result, dc);
            check(background == (high_contrast ? GetSysColor(COLOR_WINDOW) : RGB(24, 30, 40)) &&
                highlight == (high_contrast ? GetSysColor(COLOR_HIGHLIGHT) : RGB(245, 195, 66)),
                "custom candidate colors were not painted or ignored high contrast mode");
            check(contrasting_text(RGB(24, 30, 40)) == RGB(255, 255, 255) &&
                contrasting_text(RGB(245, 195, 66)) == RGB(0, 0, 0), "candidate text lacks readable contrast");
            popup.show(input, caret, first.window, [](std::size_t) {}, L"本地学习");
            dc = GetDC(shown.result);
            const auto restored = GetPixel(dc, area.right / 2, selected_y); ReleaseDC(shown.result, dc);
            check(restored == GetSysColor(COLOR_HIGHLIGHT), "system candidate colors were not restored");
            popup.hide();
            check(!popup.visible() && !IsWindow(shown.result) && candidates(first.window).count == 0,
                "ending input retained a native candidate window");
            popup.hide(); check(candidates(first.window).count == 0, "repeated hide recreated a window");
            popup.show(input, caret, first.window, [](std::size_t) {}, L"无痕");
            other.show(input, caret, second.window, [](std::size_t) {}, L"无痕");
            popup.hide();
            check(other.visible() && candidates(second.window).count == 1, "closing one popup affected a different service");
            other.hide();
            popup.show(input, caret, first.window, [](std::size_t) {}, L"无痕");
            const auto owned = candidates(first.window).result;
            DestroyWindow(first.window); first.window = nullptr;
            check(!IsWindow(owned) && !popup.visible(), "owner destruction left a stale candidate HWND");
            popup.show(input, caret, second.window, [](std::size_t) {}, L"无痕");
            check(popup.visible() && candidates(second.window).count == 1, "destroyed owner prevented popup recreation");
            InputSession empty;
            popup.show(empty, caret, second.window, [](std::size_t) {}, L"无痕");
            check(candidates(second.window).count == 0, "empty input displayed a blank popup");
            bool clicked = false;
            std::optional<std::size_t> managed;
            input.handle(InputKey::page_next, 0, lexicon);
            popup.show(input, caret, second.window, [&](std::size_t) { clicked = true; }, L"本地学习", {},
                [&](HWND, POINT, std::optional<std::size_t> index) { managed = index; });
            const auto menu_window = candidates(second.window).result;
            const auto menu_dpi = GetDpiForWindow(menu_window);
            const auto menu_y = MulDiv(10, menu_dpi, 96) + 2 * MulDiv(28, menu_dpi, 96) + 3;
            SendMessageW(menu_window, WM_RBUTTONUP, 0, MAKELPARAM(30, menu_y));
            check(managed && *managed == 10 && !clicked, "right click selected a word or managed the wrong page");
            SendMessageW(menu_window, WM_RBUTTONUP, 0, MAKELPARAM(30, 10));
            check(!managed && !clicked, "the preedit row cannot restore hidden candidates");
            input.handle(InputKey::page_previous, 0, lexicon);
            popup.show(input, caret, second.window, [&](std::size_t index) { clicked = index == 0; popup.hide(); }, L"无痕");
            const auto clicked_window = candidates(second.window).result;
            const auto clicked_dpi = GetDpiForWindow(clicked_window);
            const int clicked_y = MulDiv(10, clicked_dpi, 96) + MulDiv(28, clicked_dpi, 96) + MulDiv(28, clicked_dpi, 96) / 2;
            SendMessageW(clicked_window, WM_LBUTTONDOWN, 0, MAKELPARAM(30, clicked_y));
            check(clicked && !popup.visible() && candidates(second.window).count == 0,
                "mouse commit retained a popup or invalidated its callback");
            for (int i = 0; i < 30; ++i) {
                popup.show(input, caret, second.window, [](std::size_t) {}, L"无痕"); popup.hide();
            }
            check(candidates(second.window).count == 0, "repeated compositions accumulated hidden windows");

            InputSession literal;
            literal.handle(InputKey::letter, 'H', lexicon);
            popup.show(literal, caret, second.window, [](std::size_t) {}, L"本地学习");
            check(literal.candidates().empty() && popup.visible() && candidates(second.window).count == 1,
                "initial uppercase letter had no visible composition popup");
            literal.handle(InputKey::escape, 0, lexicon);
            popup.show(literal, caret, second.window, [](std::size_t) {}, L"本地学习");
            check(candidates(second.window).count == 0, "cancelling uppercase composition left a blank popup");

            Lexicon no_words; InputSession short_input, long_input;
            short_input.handle(InputKey::letter, 'n', no_words);
            popup.show(short_input, caret, second.window, [](std::size_t) {}, L"本地学习");
            const auto reference = marker_pixels(candidates(second.window).result, false);
            check(std::any_of(reference.begin(), reference.end(), [](auto pixel) {
                return pixel != GetSysColor(COLOR_WINDOW) && pixel != CLR_INVALID;
            }), "cursor rendering fixture contains no visible marker");
            for (int i = 0; i < 1024; ++i) long_input.handle(InputKey::letter, 'n', no_words);
            popup.show(long_input, caret, second.window, [](std::size_t) {}, L"本地学习");
            check(marker_pixels(candidates(second.window).result, true) == reference,
                "long spelling scrolled its end cursor outside the popup");
            long_input.handle(InputKey::home, 0, no_words);
            popup.show(long_input, caret, second.window, [](std::size_t) {}, L"本地学习");
            check(marker_pixels(candidates(second.window).result, false, true) == reference,
                "Home did not bring the long spelling's start cursor into view");
            for (int i = 0; i < 512; ++i) long_input.handle(InputKey::right, 0, no_words);
            popup.show(long_input, caret, second.window, [](std::size_t) {}, L"本地学习");
            check(marker_pixels(candidates(second.window).result, true) == reference,
                "editing the middle of long spelling hid its cursor");
        }
        WNDCLASSEXW registered{sizeof(registered)};
        check(!GetClassInfoExW(module, L"PrivatePinyin.Candidate.4ea569f1", &registered), "candidate class was not released");
        std::cout << "PASS: " << checks << " candidate window lifecycle/paint checks\n"; return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n'; return 1;
    }
}
