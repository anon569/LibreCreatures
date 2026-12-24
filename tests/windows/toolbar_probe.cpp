// Shows the main toolbar on a real desktop in windows of several sizes,
// compares its normal size with a plain CToolBar and writes pictures of it.
// Built by hand in the workflow, with a strip of made-up pictures.

#include "../../src/c1/platform/windows_prelude.hpp"

#include "../../src/c1/platform/windows_main_toolbar.hpp"

#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace creatures1::platform;

CWinApp application;

namespace {

constexpr UINT kStrip = 128;

struct Shot {
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;
};

void pump(DWORD milliseconds) {
    const DWORD end = ::GetTickCount() + milliseconds;
    MSG message;
    do {
        while (::PeekMessage(&message, nullptr, 0, 0, PM_REMOVE)) {
            ::TranslateMessage(&message);
            ::DispatchMessage(&message);
        }
        ::Sleep(5);
    } while (static_cast<LONG>(end - ::GetTickCount()) > 0);
}

bool blank(const std::uint32_t* pixels, int count) {
    for (int i = 1; i < count; ++i) {
        if (((pixels[i] ^ pixels[0]) & 0xffffff) != 0) {
            return false;
        }
    }
    return true;
}

// The client area's upper `height` rows, as the desktop shows them.
Shot capture(CWnd& window, int height, const std::string& name) {
    window.RedrawWindow(nullptr, nullptr,
                        RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    pump(150);
    CRect client;
    window.GetClientRect(&client);
    BITMAPINFO format{};
    format.bmiHeader.biSize = sizeof(format.bmiHeader);
    format.bmiHeader.biWidth = client.Width();
    format.bmiHeader.biHeight = -client.Height();
    format.bmiHeader.biPlanes = 1;
    format.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HBITMAP bitmap =
        ::CreateDIBSection(nullptr, &format, DIB_RGB_COLORS, &bits, nullptr, 0);
    const HDC memory = ::CreateCompatibleDC(nullptr);
    const HGDIOBJ old = ::SelectObject(memory, bitmap);
    BOOL printed = ::PrintWindow(window, memory, 1 | 2);
    ::GdiFlush();
    if (blank(static_cast<const std::uint32_t*>(bits),
              client.Width() * client.Height())) {
        // Wine prints nothing; its window's own surface holds the children.
        const HDC dc = ::GetDC(window);
        printed = ::BitBlt(memory, 0, 0, client.Width(), client.Height(), dc,
                           0, 0, SRCCOPY);
        ::ReleaseDC(window, dc);
        ::GdiFlush();
    }
    Shot shot;
    shot.width = client.Width();
    shot.height = height < client.Height() ? height : client.Height();
    const auto* const pixels = static_cast<const std::uint32_t*>(bits);
    for (int i = 0; i < shot.width * shot.height; ++i) {
        shot.pixels.push_back(pixels[i] & 0xffffff);
    }
    ::SelectObject(memory, old);
    ::DeleteDC(memory);
    ::DeleteObject(bitmap);
    if (FILE* const file = std::fopen((name + ".ppm").c_str(), "wb")) {
        std::fprintf(file, "P6\n%d %d\n255\n", shot.width, shot.height);
        for (const std::uint32_t pixel : shot.pixels) {
            std::fputc(pixel >> 16 & 255, file);
            std::fputc(pixel >> 8 & 255, file);
            std::fputc(pixel & 255, file);
        }
        std::fclose(file);
    }
    std::printf("%s: %d x %d%s\n", name.c_str(), shot.width, shot.height,
                printed ? "" : " PRINT FAILED");
    return shot;
}

void compare(const char* what, const Shot& a, const Shot& b) {
    int count = 0;
    CRect where(0, 0, 0, 0);
    if (a.width != b.width || a.height != b.height) {
        std::printf("COMPARE %s: sizes differ\n", what);
        return;
    }
    if (blank(a.pixels.data(), a.width * a.height) ||
        blank(b.pixels.data(), b.width * b.height)) {
        std::printf("COMPARE %s: BLANK\n", what);
        return;
    }
    for (int y = 0; y < a.height; ++y) {
        for (int x = 0; x < a.width; ++x) {
            const std::size_t i = static_cast<std::size_t>(y * a.width + x);
            if (a.pixels[i] != b.pixels[i]) {
                ++count;
                where.UnionRect(where, CRect(x, y, x + 1, y + 1));
            }
        }
    }
    std::printf("COMPARE %s: %d pixels differ, in %ld,%ld-%ld,%ld\n", what,
                count, where.left, where.top, where.right, where.bottom);
}

void fill(CToolBar& bar) {
    struct Button {
        int index;
        UINT id;
        UINT style;
        int image;
    };
    constexpr int kCount = 25;
    bar.SetButtons(nullptr, kCount);
    for (int i = 0; i < kCount; ++i) {
        bar.SetButtonInfo(i, 0, TBBS_SEPARATOR, 10);
    }
    for (const Button& button :
         {Button{0, 0xe803, TBBS_SEPARATOR, 150}, Button{2, 0xe802, 0, 0},
          Button{4, 0xe145, 0, 1}, Button{6, 0x8040, 0, 0x13},
          Button{8, 0x8045, 0, 0x14}, Button{9, 0x8046, 0, 0x15},
          Button{11, 0x800f, 0, 3}, Button{12, 0x71, 0, 5},
          Button{13, 0x8003, TBBS_CHECKBOX, 4}}) {
        bar.SetButtonInfo(button.index, button.id, button.style, button.image);
    }
    for (int kit = 0; kit < 10; ++kit) {
        bar.SetButtonInfo(15 + kit, 0x9000u + static_cast<UINT>(kit), 0,
                          6 + kit);
    }
}

void enable(CToolBar& bar, CComboBox& box, bool on) {
    for (int i = 0; i < 25; ++i) {
        if ((bar.GetButtonStyle(i) & TBBS_SEPARATOR) == 0) {
            bar.GetToolBarCtrl().EnableButton(static_cast<int>(bar.GetItemID(i)),
                                              on ? TRUE : FALSE);
        }
    }
    box.EnableWindow(on ? TRUE : FALSE);
}

// One button checked, one pressed and one both.
void hold(CToolBar& bar, bool on) {
    CToolBarCtrl& control = bar.GetToolBarCtrl();
    control.CheckButton(0x8003, on ? TRUE : FALSE);
    control.PressButton(0x8046, on ? TRUE : FALSE);
    control.CheckButton(0x9002, on ? TRUE : FALSE);
    control.PressButton(0x9002, on ? TRUE : FALSE);
}

class PlainFrame : public CFrameWnd {
public:
    CToolBar bar;
    CComboBox box;
    CFont font;

    bool make() {
        if (!Create(nullptr, _T("plain"), WS_OVERLAPPEDWINDOW,
                    CRect(0, 0, 640, 480)) ||
            !bar.Create(this, 0x50002830, 0xe800) || !bar.LoadBitmap(kStrip)) {
            return false;
        }
        fill(bar);
        return finish(bar, box, false);
    }

    // The game's box scrolls and takes 24 characters; the original's takes
    // what fits into it.
    bool finish(CToolBar& toolbar, CComboBox& combo, bool scrolls) {
        CRect slot;
        toolbar.GetItemRect(0, &slot);
        slot.top = 0;
        slot.bottom = 100;
        if (!combo.Create(WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWN |
                              (scrolls ? CBS_AUTOHSCROLL : 0),
                          slot, &toolbar, 0xe803)) {
            return false;
        }
        if (scrolls) {
            combo.LimitText(24);
        }
        font.CreateFontA(-12, 0, 0, 0, 700, FALSE, FALSE, 0, ANSI_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         DEFAULT_QUALITY, FF_DONTCARE, "Arial");
        combo.SetFont(&font);
        combo.AddString(_T("push toy"));
        combo.AddString(_T("hello norn"));
        return true;
    }

    // A client area of this size, larger than the desktop if need be.
    void size(int width, int height) {
        CRect window(0, 0, width, height);
        ::AdjustWindowRect(&window, GetStyle(), FALSE);
        SetWindowPos(nullptr, 0, 0, window.Width(), window.Height(),
                     SWP_NOZORDER);
        pump(50);
    }

protected:
    afx_msg void OnGetMinMaxInfo(MINMAXINFO* info) {
        info->ptMaxTrackSize = CPoint(10000, 10000);
    }
    DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(PlainFrame, CFrameWnd)
    ON_WM_GETMINMAXINFO()
END_MESSAGE_MAP()

class GameFrame : public PlainFrame {
public:
    C1MainToolBar toolbar;
    C1SpeechBox speech;

    bool make_game() {
        if (!Create(nullptr, _T("game"), WS_OVERLAPPEDWINDOW,
                    CRect(0, 0, 640, 480)) ||
            !toolbar.Create(this, 0x50002830, 0xe800) ||
            !toolbar.load_pictures(kStrip)) {
            return false;
        }
        fill(toolbar);
        return finish(toolbar, speech, true);
    }

    void RecalcLayout(BOOL notify) override {
        CRect client;
        GetClientRect(&client);
        if (!client.IsRectEmpty()) {
            toolbar.fit(client.Size(), multiple_, speech);
        }
        CFrameWnd::RecalcLayout(notify);
    }

    void choose(int multiple) {
        multiple_ = multiple;
        RecalcLayout(TRUE);
        pump(50);
    }

private:
    int multiple_ = 1;
};

void report(const char* what, CToolBar& bar, CComboBox& box) {
    CRect rect;
    bar.GetWindowRect(&rect);
    std::printf("%s: bar %d x %d", what, rect.Width(), rect.Height());
    for (const int index : {0, 1, 2, 24}) {
        bar.GetItemRect(index, &rect);
        std::printf(", item %d %ld,%ld-%ld,%ld", index, rect.left, rect.top,
                    rect.right, rect.bottom);
    }
    box.GetWindowRect(&rect);
    bar.ScreenToClient(&rect);
    std::printf("\n  box %ld,%ld-%ld,%ld", rect.left, rect.top, rect.right,
                rect.bottom);
    COMBOBOXINFO info{};
    info.cbSize = sizeof(info);
    ::GetComboBoxInfo(box, &info);
    CRect edit;
    ::GetWindowRect(info.hwndItem, &edit);
    box.ScreenToClient(&edit);
    const DWORD margins =
        static_cast<DWORD>(::SendMessage(info.hwndItem, EM_GETMARGINS, 0, 0));
    const LRESULT first =
        ::SendMessage(info.hwndItem, EM_POSFROMCHAR, 0, 0);
    LOGFONT font{};
    box.GetFont()->GetLogFont(&font);
    std::printf(", edit %ld,%ld-%ld,%ld, margins %d %d, first letter %d,%d, "
                "arrow %ld,%ld-%ld,%ld, field %d, font %ld\n",
                edit.left, edit.top, edit.right, edit.bottom, LOWORD(margins),
                HIWORD(margins), static_cast<short>(LOWORD(first)),
                static_cast<short>(HIWORD(first)), info.rcButton.left,
                info.rcButton.top, info.rcButton.right, info.rcButton.bottom,
                box.GetItemHeight(-1), font.lfHeight);
}

// Where the buttons have their pictures, whose edges are black, and how many
// of the pictures' enlarged pixels are not of one colour.
void grid(const Shot& shot, CWnd& frame, CToolBar& bar, int multiple) {
    std::set<std::pair<int, int>> places;
    std::set<int> corners;
    int uneven = 0;
    int shown = 0;
    for (int i = 1; i < 25; ++i) {
        CRect item;
        bar.GetItemRect(i, &item);
        bar.MapWindowPoints(&frame, &item);
        if ((bar.GetButtonStyle(i) & TBBS_SEPARATOR) != 0 ||
            item.right > shot.width) {
            continue;
        }
        const auto at = [&](int x, int y) {
            return shot.pixels[static_cast<std::size_t>(
                (item.top + y) * shot.width + item.left + x)];
        };
        int left = 2;
        while (left < item.Width() - 2 && at(left, item.Height() / 2) != 0) {
            ++left;
        }
        int top = 2;
        while (top < item.Height() - 2 && at(item.Width() / 2, top) != 0) {
            ++top;
        }
        ++shown;
        places.insert({left, top});
        corners.insert(item.left % multiple);
        for (int y = 0; y < 15 * multiple; ++y) {
            for (int x = 0; x < 16 * multiple; ++x) {
                const int px = left + x;
                const int py = top + y;
                if (px >= item.Width() || py >= item.Height() ||
                    at(px, py) != at(left + x / multiple * multiple,
                                     top + y / multiple * multiple)) {
                    ++uneven;
                }
            }
        }
    }
    std::printf("GRID %d buttons, %d uneven pixels, pictures at", shown,
                uneven);
    for (const auto& [left, top] : places) {
        std::printf(" %d,%d", left, top);
    }
    std::printf(", corners at");
    for (const int corner : corners) {
        std::printf(" %dn+%d", multiple, corner);
    }
    std::printf("\n");
}

// How much of the raised or sunken edges the buttons' pictures cover: the
// inner line at the right and at the bottom of every button should be of one
// colour, and not the button's face.
void edges(const char* what, const Shot& shot, CWnd& frame, CToolBar& bar) {
    const COLORREF system = ::GetSysColor(COLOR_BTNFACE);
    const std::uint32_t face = static_cast<std::uint32_t>(
        GetRValue(system) << 16 | GetGValue(system) << 8 | GetBValue(system));
    int right = 0;
    int bottom = 0;
    std::string where;
    for (int i = 1; i < 25; ++i) {
        CRect item;
        bar.GetItemRect(i, &item);
        bar.MapWindowPoints(&frame, &item);
        if ((bar.GetButtonStyle(i) & TBBS_SEPARATOR) != 0 ||
            item.right > shot.width) {
            continue;
        }
        const auto at = [&](int x, int y) {
            return shot.pixels[static_cast<std::size_t>(
                (item.top + y) * shot.width + item.left + x)];
        };
        int here = 0;
        for (int y = 3; y < item.Height() - 3; ++y) {
            here += at(item.Width() - 2, y) == face;
        }
        right += here;
        int below = 0;
        for (int x = 3; x < item.Width() - 3; ++x) {
            below += at(x, item.Height() - 2) == face;
        }
        bottom += below;
        if (here + below > 0) {
            where += " " + std::to_string(i);
        }
    }
    std::printf("EDGES %s: %d pixels covered at the right, %d at the bottom%s%s\n",
                what, right, bottom, where.empty() ? "" : ", buttons",
                where.c_str());
}

// A disabled button's black frame has a white edge to its right that is one
// picture pixel wide: how many of its rows are not.
void etched(const Shot& shot, CWnd& frame, CToolBar& bar, int multiple) {
    const COLORREF system = ::GetSysColor(COLOR_BTNHIGHLIGHT);
    const std::uint32_t white = static_cast<std::uint32_t>(
        GetRValue(system) << 16 | GetGValue(system) << 8 | GetBValue(system));
    int wrong = 0;
    int rows = 0;
    for (int i = 1; i < 25; ++i) {
        CRect item;
        bar.GetItemRect(i, &item);
        bar.MapWindowPoints(&frame, &item);
        if ((bar.GetButtonStyle(i) & TBBS_SEPARATOR) != 0 ||
            item.right > shot.width) {
            continue;
        }
        const int left =
            (item.Width() / multiple - 16) / 2 * multiple + 16 * multiple;
        for (int y = 4 * multiple; y < 19 * multiple; ++y) {
            int wide = 0;
            for (int x = left; x < item.Width() - 2; ++x) {
                wide += shot.pixels[static_cast<std::size_t>(
                            (item.top + y) * shot.width + item.left + x)] ==
                        white;
            }
            ++rows;
            wrong += wide != multiple;
        }
    }
    std::printf("ETCHED %d of %d rows without a whole white edge\n", wrong,
                rows);
}

void type(CComboBox& box, const char* text) {
    COMBOBOXINFO info{};
    info.cbSize = sizeof(info);
    ::GetComboBoxInfo(box, &info);
    ::SetWindowText(info.hwndItem, "");
    ::SetFocus(info.hwndItem);
    for (const char* letter = text; *letter != 0; ++letter) {
        ::SendMessage(info.hwndItem, WM_CHAR, static_cast<WPARAM>(*letter), 1);
    }
    char read[100] = "";
    ::GetWindowText(box, read, sizeof(read));
    std::printf("  typed \"%s\"\n", read);
}

// A long text in the box: how much of it was taken, where it stands, and how
// wide the list is.
void long_text(const char* what, CComboBox& box, bool typed) {
    if (typed) {
        type(box, "Alice push food please now");
    }
    COMBOBOXINFO info{};
    info.cbSize = sizeof(info);
    ::GetComboBoxInfo(box, &info);
    char read[100] = "";
    const int length = ::GetWindowText(box, read, sizeof(read));
    CRect edit;
    ::GetClientRect(info.hwndItem, &edit);
    const auto letter = [&](int index) {
        return static_cast<int>(static_cast<short>(LOWORD(::SendMessage(
            info.hwndItem, EM_POSFROMCHAR, static_cast<WPARAM>(index), 0))));
    };
    CRect list;
    box.GetDroppedControlRect(&list);
    CRect outside;
    box.GetWindowRect(&outside);
    // The arrow's button: 17 of the bar's 150 pixels, and 2 of the frame.
    CRect inner;
    ::GetWindowRect(info.hwndItem, &inner);
    const int multiple = list.Width() / 150;
    const int room =
        outside.right - 19 * multiple - static_cast<int>(inner.right);
    std::printf("LONG %s: %d letters, box %d x %d%s, edit %d, first letter "
                "at %d, last at %d, list %d, %s\n",
                what, length, outside.Width(), outside.Height(),
                multiple == 1 || outside.Height() == 22 * multiple
                    ? ""
                    : " NOT AS TALL AS THE BUTTONS",
                edit.Width(), letter(0), letter(length - 1), list.Width(),
                room >= 0 ? "clear of the arrow" : "OVER THE ARROW");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!AfxWinInit(::GetModuleHandle(nullptr), nullptr, ::GetCommandLine(),
                    SW_SHOW)) {
        std::puts("AfxWinInit failed");
        return 1;
    }
    std::printf("desktop %d x %d, scroll bar %d, menu font box %d, DBCS %d\n",
                ::GetSystemMetrics(SM_CXSCREEN), ::GetSystemMetrics(SM_CYSCREEN),
                ::GetSystemMetrics(SM_CXVSCROLL), ::GetSystemMetrics(SM_CYMENU),
                ::GetSystemMetrics(SM_DBCSENABLED));

    // Frame windows delete themselves when they are destroyed.
    PlainFrame& plain = *new PlainFrame;
    GameFrame& game = *new GameFrame;
    if (!plain.make() || !game.make_game()) {
        std::puts("no toolbar");
        return 1;
    }
    plain.ShowWindow(SW_SHOWNOACTIVATE);
    plain.size(640, 420);
    report("plain", plain.bar, plain.box);
    type(plain.box, "hello norn");
    const Shot plain_on = capture(plain, 40, "plain-on");
    ::SetFocus(plain);  // no caret
    const Shot plain_idle = capture(plain, 40, "plain-idle");
    hold(plain.bar, true);
    const Shot plain_held = capture(plain, 40, "plain-held");
    edges("plain held", plain_held, plain, plain.bar);
    hold(plain.bar, false);
    enable(plain.bar, plain.box, false);
    const Shot plain_off = capture(plain, 40, "plain-off");

    game.ShowWindow(SW_SHOWNOACTIVATE);
    game.size(640, 420);
    report("game, normal at 640", game.toolbar, game.speech);
    type(game.speech, "hello norn");
    compare("normal, enabled", plain_on, capture(game, 40, "game-1-on"));
    hold(game.toolbar, true);
    compare("normal, checked and pressed", plain_held,
            capture(game, 40, "game-1-held"));
    hold(game.toolbar, false);
    enable(game.toolbar, game.speech, false);
    compare("normal, disabled", plain_off, capture(game, 40, "game-1-off"));
    enable(game.toolbar, game.speech, true);

    struct Size {
        int width;
        int height;
        int choice;
    };
    for (const Size& size :
         {Size{500, 420, 1}, Size{590, 420, 1}, Size{972, 694, 1},
          Size{700, 500, 2}, Size{888, 694, 2}, Size{972, 694, 2},
          Size{1024, 700, 2}, Size{1050, 700, 2}, Size{1100, 700, 2},
          Size{1200, 700, 2}, Size{1272, 934, 2}, Size{1440, 1100, 3},
          Size{1600, 1100, 3}, Size{1920, 1100, 3}}) {
        game.size(size.width, size.height);
        game.choose(size.choice);
        const std::string name = "game-" + std::to_string(size.choice) + "-" +
                                 std::to_string(size.width);
        report(name.c_str(), game.toolbar, game.speech);
        grid(capture(game, 80, name), game, game.toolbar, size.choice);
    }

    // The enlarged arrow's button answers over its whole width.
    game.size(972, 694);
    game.choose(2);
    CRect box;
    game.speech.GetClientRect(&box);
    const CPoint arrow(box.right - 4 - 30, box.bottom / 2);
    const LPARAM at = MAKELPARAM(arrow.x, arrow.y);
    game.speech.SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, at);
    pump(100);
    std::printf("pressed at %ld of %ld: list %s\n", arrow.x, box.right,
                game.speech.GetDroppedState() ? "open" : "CLOSED");
    CRect list;
    game.speech.GetDroppedControlRect(&list);
    std::printf("  list %d x %d\n", list.Width(), list.Height());
    capture(game, 80, "game-pressed");
    game.speech.SendMessage(WM_LBUTTONUP, 0, at);
    pump(100);
    std::printf("released: list %s\n",
                game.speech.GetDroppedState() ? "open" : "closed");
    capture(game, 80, "game-released");
    game.speech.ShowDropDown(FALSE);
    pump(100);

    enable(game.toolbar, game.speech, false);
    capture(game, 80, "game-2-off");
    enable(game.toolbar, game.speech, true);
    hold(game.toolbar, true);
    capture(game, 80, "game-2-held");
    hold(game.toolbar, false);

    // Pressed, checked and disabled buttons, tight and with all their room.
    for (const auto& [width, choice] :
         {std::pair{500, 1}, {972, 1}, {972, 2}, {1272, 2}, {1440, 3},
          {1920, 3}}) {
        game.size(width, 694);
        game.choose(choice);
        hold(game.toolbar, true);
        const std::string name =
            "game-" + std::to_string(choice) + "-" + std::to_string(width);
        edges((name + " held").c_str(), capture(game, 80, name + "-held"),
              game, game.toolbar);
        hold(game.toolbar, false);
        edges((name + " raised").c_str(),
              capture(game, 80, name + "-raised"), game, game.toolbar);
        enable(game.toolbar, game.speech, false);
        const Shot off = capture(game, 80, name + "-disabled");
        edges((name + " disabled").c_str(), off, game, game.toolbar);
        etched(off, game, game.toolbar, choice);
        enable(game.toolbar, game.speech, true);
    }
    game.size(972, 694);
    game.choose(2);

    // Back at the original size everything is as it was, however often.
    game.size(640, 420);
    for (const int choice : {2, 1, 2, 1}) {
        game.choose(choice);
    }
    ::SetFocus(game);
    report("game, normal again", game.toolbar, game.speech);
    compare("normal again", plain_idle, capture(game, 40, "game-1-again"));

    // A kit's picture that joins later, and new system colours, move
    // nothing at any size.
    const HBITMAP kit = ::CreateBitmap(16, 16, 1, 32, nullptr);
    std::printf("kit picture %d\n", game.toolbar.add_picture(kit));
    compare("normal, picture added", plain_idle,
            capture(game, 40, "game-1-added"));
    game.toolbar.SendMessage(WM_SYSCOLORCHANGE);
    compare("normal, colours renewed", plain_idle,
            capture(game, 40, "game-1-colours"));
    game.size(972, 694);
    game.choose(2);
    ::SetFocus(game);
    const Shot twice = capture(game, 80, "game-2-idle");
    std::printf("kit picture %d\n", game.toolbar.add_picture(kit));
    game.toolbar.SendMessage(WM_SYSCOLORCHANGE);
    compare("double, added and renewed", twice,
            capture(game, 80, "game-2-added"));
    ::DeleteObject(kit);

    // A hidden toolbar follows the window's size without showing.
    game.ShowControlBar(&game.toolbar, FALSE, FALSE);
    game.size(640, 420);
    for (const int choice : {1, 2, 1}) {
        game.choose(choice);
        std::printf("hidden toolbar %s\n",
                    game.toolbar.IsWindowVisible() ? "SHOWS" : "stays hidden");
    }
    game.ShowControlBar(&game.toolbar, TRUE, FALSE);
    pump(100);
    ::SetFocus(game);
    compare("normal, shown again", plain_idle,
            capture(game, 40, "game-1-shown"));

    // A text longer than the box, and the list's width.
    enable(plain.bar, plain.box, true);
    long_text("plain", plain.box, true);
    for (const auto& [width, choice] :
         {std::pair{640, 1}, {500, 1}, {486, 1}, {1272, 2}, {972, 2}, {888, 2},
          {1920, 3}, {1326, 3}}) {
        game.size(width, 420);
        game.choose(choice);
        const std::string name =
            "long-" + std::to_string(choice) + "-" + std::to_string(width);
        long_text(name.c_str(), game.speech, true);
        capture(game, 80, name);
    }
    // It keeps its place in the text as the box grows and shrinks.
    for (const auto& [width, choice] :
         {std::pair{888, 2}, {1272, 2}, {888, 2}, {486, 1}, {640, 1}}) {
        game.size(width, 420);
        game.choose(choice);
        const std::string name =
            "moved-" + std::to_string(choice) + "-" + std::to_string(width);
        long_text(name.c_str(), game.speech, false);
        capture(game, 80, name);
    }
    game.size(888, 420);
    game.choose(2);
    game.speech.ShowDropDown(TRUE);
    pump(100);
    CRect dropped;
    COMBOBOXINFO open{};
    open.cbSize = sizeof(open);
    ::GetComboBoxInfo(game.speech, &open);
    ::GetWindowRect(open.hwndList, &dropped);
    std::printf("LONG open list: %d x %d\n", dropped.Width(),
                dropped.Height());
    long_text("list open", game.speech, false);
    capture(game, 80, "long-open");
    game.speech.ShowDropDown(FALSE);
    pump(50);
    long_text("list closed", game.speech, false);

    game.DestroyWindow();
    plain.DestroyWindow();
    return 0;
}
