#include "windows_main_toolbar.hpp"

#include "../ui/toolbar_pictures.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

namespace creatures1::platform {
namespace {

using creatures1::ui::ToolbarColours;
using creatures1::ui::ToolbarPicture;

// The speech box's parts at the original size: its sunken frame, the arrow's
// button (a scroll bar's width at 96 DPI), and the room left of the text,
// half of it the edit window's margin.
constexpr int kFrame = 2;
constexpr int kArrowButton = 17;
constexpr int kTextIndent = 6;
// The height the dropped list is given (MyToolBar::Create @ 00421c00).
constexpr int kDroppedHeight = 100;
// The icon of a kit's program.
constexpr WORD kKitIcon = 128;

BITMAPINFO picture_format(int width, int height) {
    BITMAPINFO format{};
    format.bmiHeader.biSize = sizeof(format.bmiHeader);
    format.bmiHeader.biWidth = width;
    format.bmiHeader.biHeight = -height;  // top row first
    format.bmiHeader.biPlanes = 1;
    format.bmiHeader.biBitCount = 32;
    format.bmiHeader.biCompression = BI_RGB;
    return format;
}

// The bitmap's pixels as 0xAARRGGBB, or an empty picture.
ToolbarPicture read_pixels(HBITMAP bitmap) {
    ToolbarPicture picture;
    BITMAP info{};
    if (bitmap == nullptr ||
        ::GetObject(bitmap, sizeof(info), &info) != sizeof(info) ||
        info.bmWidth <= 0 || info.bmHeight <= 0) {
        return picture;
    }
    const HDC screen = ::GetDC(nullptr);
    if (screen == nullptr) {
        return picture;
    }
    BITMAPINFO format = picture_format(info.bmWidth, info.bmHeight);
    std::vector<std::uint32_t> pixels(
        static_cast<std::size_t>(info.bmWidth) *
        static_cast<std::size_t>(info.bmHeight));
    const int rows =
        ::GetDIBits(screen, bitmap, 0, static_cast<UINT>(info.bmHeight),
                    pixels.data(), &format, DIB_RGB_COLORS);
    ::ReleaseDC(nullptr, screen);
    if (rows != info.bmHeight) {
        return picture;
    }
    picture.width = info.bmWidth;
    picture.height = info.bmHeight;
    picture.pixels = std::move(pixels);
    return picture;
}

// The same without the transparency.
ToolbarPicture read_bitmap(HBITMAP bitmap) {
    ToolbarPicture picture = read_pixels(bitmap);
    for (std::uint32_t& pixel : picture.pixels) {
        pixel &= 0xffffff;
    }
    return picture;
}

// The icon of a kit's program as a detailed picture, or an empty one.  The
// 1996 kits have there what their toolbar picture shows, drawn at 32 x 32
// pixels.  The program is only read, not run.
ToolbarPicture read_kit_icon(const std::string& program) {
    ToolbarPicture picture;
    const HMODULE file =
        ::LoadLibraryExA(program.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
    if (file == nullptr) {
        return picture;
    }
    constexpr int kSize = creatures1::ui::kDetailedPictureSize;
    const HICON icon = static_cast<HICON>(
        ::LoadImage(file, MAKEINTRESOURCE(kKitIcon), IMAGE_ICON, kSize, kSize,
                    LR_DEFAULTCOLOR));
    ICONINFO parts{};
    if (icon != nullptr && ::GetIconInfo(icon, &parts) != FALSE) {
        picture = read_pixels(parts.hbmColor);
        const ToolbarPicture mask = read_bitmap(parts.hbmMask);
        ::DeleteObject(parts.hbmColor);
        ::DeleteObject(parts.hbmMask);
        if (picture.width != kSize || picture.height != kSize ||
            mask.pixels.size() != picture.pixels.size()) {
            picture = {};
        }
        // An icon of 32 bits has its transparency in its pixels, and not
        // always in the mask as well.
        const bool blended = std::any_of(
            picture.pixels.begin(), picture.pixels.end(),
            [](std::uint32_t pixel) { return pixel >> 24 != 0; });
        for (std::size_t at = 0; at < picture.pixels.size(); ++at) {
            std::uint32_t& pixel = picture.pixels[at];
            const bool opaque = mask.pixels[at] == 0 &&
                                (!blended || pixel >> 24 >= 0x80);
            pixel = opaque ? pixel & 0xffffff : creatures1::ui::kFacePixel;
        }
    }
    if (icon != nullptr) {
        ::DestroyIcon(icon);
    }
    ::FreeLibrary(file);
    return picture;
}

// Pictures hold 0x00RRGGBB, a COLORREF is 0x00BBGGRR.
std::uint32_t system_pixel(int index) {
    const COLORREF colour = ::GetSysColor(index);
    return static_cast<std::uint32_t>(GetRValue(colour)) << 16 |
           static_cast<std::uint32_t>(GetGValue(colour)) << 8 |
           static_cast<std::uint32_t>(GetBValue(colour));
}

ToolbarColours system_colours() {
    return {system_pixel(COLOR_BTNTEXT), system_pixel(COLOR_BTNSHADOW),
            system_pixel(COLOR_3DLIGHT), system_pixel(COLOR_BTNFACE),
            system_pixel(COLOR_BTNHIGHLIGHT)};
}

// Adds a picture to an image list, which the first one creates.  The button
// face is transparent.
bool add_image(CImageList& images, const ToolbarPicture& picture, int count) {
    if (images.GetSafeHandle() == nullptr &&
        images.Create(picture.width, picture.height, ILC_COLOR24 | ILC_MASK,
                      count, 1) == FALSE) {
        return false;
    }
    const BITMAPINFO format = picture_format(picture.width, picture.height);
    void* bits = nullptr;
    const HBITMAP bitmap = ::CreateDIBSection(nullptr, &format, DIB_RGB_COLORS,
                                              &bits, nullptr, 0);
    if (bitmap == nullptr) {
        return false;
    }
    std::memcpy(bits, picture.pixels.data(),
                picture.pixels.size() * sizeof(picture.pixels[0]));
    const bool added = images.Add(CBitmap::FromHandle(bitmap),
                                  ::GetSysColor(COLOR_BTNFACE)) >= 0;
    ::DeleteObject(bitmap);
    return added;
}

COMBOBOXINFO combo_info(const CComboBox& combo) {
    COMBOBOXINFO info{};
    info.cbSize = sizeof(info);
    if (::GetComboBoxInfo(combo.GetSafeHwnd(), &info) == FALSE) {
        info = {};
    }
    return info;
}

} // namespace

BEGIN_MESSAGE_MAP(C1SpeechBox, CComboBox)
    ON_WM_ERASEBKGND()
    ON_WM_PAINT()
END_MESSAGE_MAP()

void C1SpeechBox::place(const CRect& slot, int multiple) {
    if (GetSafeHwnd() == nullptr) {
        return;
    }
    // Windows selects a combo's text when its size changes.
    const DWORD selection = GetEditSel();
    if (multiple != multiple_) {
        set_multiple(multiple);
    }
    // At the original size the box hangs from the toolbar's top and its font
    // gives it its height, as in the original.  An enlarged one is as tall
    // as the buttons beside it.
    SetWindowPos(nullptr, slot.left, multiple == 1 ? 0 : slot.top,
                 slot.Width(), kDroppedHeight * multiple,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    // The list keeps the original's width when the box is shorter.  A value
    // below the list's present width only makes it as wide as the box in
    // Wine, so that comes first.  Windows gives the box back its font's
    // height when the list's width changes.
    SetDroppedWidth(1);
    SetDroppedWidth(static_cast<UINT>(
        creatures1::ui::ToolbarLayout{}.box_width * multiple));
    if (multiple > 1) {
        set_height(slot.Height());
    } else if (normal_height_ > 0) {
        set_height(normal_height_);
    }
    place_edit();
    // By way of the text's start: Wine leaves a text that did not fit
    // scrolled when the box has grown.
    SetEditSel(0, 0);
    SetEditSel(LOWORD(selection), HIWORD(selection));
    Invalidate();
}

void C1SpeechBox::set_multiple(int multiple) {
    if (multiple_ == 1) {
        CFont* const font = GetFont();
        if (font == nullptr || font->GetLogFont(&normal_font_) == 0) {
            normal_font_ = {};
        }
        CRect box;
        GetWindowRect(&box);
        normal_height_ = box.Height();
    }
    multiple_ = multiple;
    if (normal_font_.lfHeight != 0) {
        LOGFONT description = normal_font_;
        description.lfHeight *= multiple;
        description.lfWidth *= multiple;
        CFont font;
        if (font.CreateFontIndirect(&description) != FALSE) {
            SetFont(&font, FALSE);
            font_.DeleteObject();
            font_.Attach(font.Detach());
        }
    }
}

// The height of the box follows that of the field in it, which Wine's combo
// does not report as it was set: a second try goes by what the first did.
void C1SpeechBox::set_height(int height) {
    int field = GetItemHeight(-1);
    for (int tries = 0; tries < 2; ++tries) {
        CRect box;
        GetWindowRect(&box);
        field += height - box.Height();
        if (box.Height() == height || field <= 0) {
            return;
        }
        SetItemHeight(-1, static_cast<UINT>(field));
    }
}

CRect C1SpeechBox::button_rect() const {
    CRect button;
    GetClientRect(&button);
    button.DeflateRect(kFrame * multiple_, kFrame * multiple_);
    button.left = button.right - kArrowButton * multiple_;
    return button;
}

// The system lays the text's edit window over the whole field, up to its own
// narrow button, and an edit window shows its text at the top.
void C1SpeechBox::place_edit() {
    const HWND edit = combo_info(*this).hwndItem;
    if (multiple_ == 1 || edit == nullptr) {
        return;
    }
    CClientDC dc(this);
    TEXTMETRIC metrics{};
    CFont* const old_font = dc.SelectObject(GetFont());
    const BOOL measured = dc.GetTextMetrics(&metrics);
    dc.SelectObject(old_font);
    if (measured == FALSE) {
        return;
    }
    const CRect button = button_rect();
    const int left = kTextIndent / 2 * multiple_;
    ::SendMessage(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                  MAKELPARAM(left, left));
    const int width = (std::max)(static_cast<int>(button.left) - left, 0);
    const int height =
        (std::min)(static_cast<int>(metrics.tmHeight), button.Height());
    ::SetWindowPos(edit, nullptr, left,
                   button.top + (button.Height() - height) / 2, width, height,
                   SWP_NOZORDER | SWP_NOACTIVATE);
}

LRESULT C1SpeechBox::WindowProc(UINT message, WPARAM w_param, LPARAM l_param) {
    // The system answers clicks on its own narrow button only: one anywhere
    // on the enlarged button is passed on as a click there.
    if (multiple_ > 1 &&
        (message == WM_MOUSEMOVE || message == WM_LBUTTONDOWN ||
         message == WM_LBUTTONUP || message == WM_LBUTTONDBLCLK)) {
        const CPoint point(static_cast<DWORD>(l_param));
        const LONG system_button = combo_info(*this).rcButton.left;
        if (point.x < system_button && button_rect().PtInRect(point)) {
            l_param = MAKELPARAM(system_button, point.y);
        }
    }
    const LRESULT result = CComboBox::WindowProc(message, w_param, l_param);
    // After each of these the system has laid the edit window out again.
    if (message == WM_SIZE || message == WM_SETFONT ||
        message == CB_SETITEMHEIGHT) {
        place_edit();
    }
    return result;
}

BOOL C1SpeechBox::OnEraseBkgnd(CDC* dc) {
    // OnPaint covers the whole of an enlarged box.
    return multiple_ > 1 ? TRUE : CComboBox::OnEraseBkgnd(dc);
}

void C1SpeechBox::OnPaint() {
    if (multiple_ == 1) {
        Default();
        return;
    }
    const COMBOBOXINFO info = combo_info(*this);
    const bool pressed = (info.stateButton & STATE_SYSTEM_PRESSED) != 0;
    if (pressed != drawn_pressed_) {
        // The system asks for its own narrow button only.
        drawn_pressed_ = pressed;
        InvalidateRect(button_rect(), FALSE);
    }

    CPaintDC dc(this);
    if (info.hwndItem != nullptr) {
        CRect edit;
        ::GetWindowRect(info.hwndItem, &edit);
        ScreenToClient(&edit);
        dc.ExcludeClipRect(&edit);
    }
    CRect client;
    GetClientRect(&client);
    // The system draws the box at the original size; enlarging that keeps
    // every pixel of it as large as a picture's.
    const CSize size((client.Width() + multiple_ - 1) / multiple_,
                     (client.Height() + multiple_ - 1) / multiple_);
    const bool enabled = IsWindowEnabled() != FALSE;
    const COLORREF field =
        ::GetSysColor(enabled ? COLOR_WINDOW : COLOR_BTNFACE);
    CDC memory;
    CBitmap bitmap;
    CBitmap* old_bitmap = nullptr;
    if (size.cx > 0 && size.cy > 0 && memory.CreateCompatibleDC(&dc) != FALSE &&
        bitmap.CreateCompatibleBitmap(&dc, size.cx, size.cy) != FALSE) {
        old_bitmap = memory.SelectObject(&bitmap);
    }
    bool drawn = false;
    if (old_bitmap != nullptr) {
        CRect box(CPoint(0, 0), size);
        memory.DrawEdge(&box, EDGE_SUNKEN, BF_RECT);
        box.DeflateRect(kFrame, kFrame);
        memory.FillSolidRect(&box, field);
        box.left = box.right - kArrowButton;
        memory.DrawFrameControl(&box, DFC_SCROLL,
                                DFCS_SCROLLCOMBOBOX |
                                    (pressed ? DFCS_PUSHED : 0u) |
                                    (enabled ? 0u : DFCS_INACTIVE));
        dc.SetStretchBltMode(COLORONCOLOR);
        drawn = dc.StretchBlt(0, 0, size.cx * multiple_, size.cy * multiple_,
                              &memory, 0, 0, size.cx, size.cy,
                              SRCCOPY) != FALSE;
        memory.SelectObject(old_bitmap);
    }
    if (!drawn) {
        dc.FillSolidRect(&client, field);
    }
}

BEGIN_MESSAGE_MAP(C1MainToolBar, CToolBar)
    ON_WM_ERASEBKGND()
    ON_WM_SYSCOLORCHANGE()
END_MESSAGE_MAP()

BOOL C1MainToolBar::OnEraseBkgnd(CDC* dc) {
    // Native's MyToolBar leaves erasing to the system ToolbarWindow32 class,
    // which on Windows fills COLOR_BTNFACE.  Wine's comctl32 toolbar erases
    // nothing, so the bar showed black and a button changing state (the eye
    // view check) kept its old pixels under the new glyph.  Fill explicitly.
    // CControlBar::EraseNonClient sends this with a window DC clipped to
    // the border area, so fill whatever the DC exposes, not just the client.
    CRect exposed;
    dc->GetClipBox(&exposed);
    dc->FillSolidRect(&exposed, ::GetSysColor(COLOR_BTNFACE));
    return TRUE;
}

void C1MainToolBar::OnSysColorChange() {
    CToolBar::OnSysColorChange();
    // CToolBar keeps the message to itself; without it the control goes on
    // painting the buttons' faces and edges in the old colours.
    Default();
    renew_pictures();
}

bool C1MainToolBar::load_pictures(UINT resource_id) {
    const LPCTSTR name = MAKEINTRESOURCE(resource_id);
    const HBITMAP bitmap = static_cast<HBITMAP>(
        ::LoadImage(AfxFindResourceHandle(name, RT_BITMAP), name, IMAGE_BITMAP,
                    0, 0, LR_CREATEDIBSECTION));
    const ToolbarPicture strip = read_bitmap(bitmap);
    if (bitmap != nullptr) {
        ::DeleteObject(bitmap);
    }
    constexpr int kWidth = creatures1::ui::kToolbarPictureWidth;
    if (strip.width < kWidth) {
        return false;
    }
    for (int left = 0; left + kWidth <= strip.width; left += kWidth) {
        ToolbarPicture picture;
        picture.width = kWidth;
        picture.height = strip.height;
        for (int y = 0; y < strip.height; ++y) {
            const auto row = strip.pixels.begin() +
                             static_cast<std::ptrdiff_t>(y) * strip.width + left;
            picture.pixels.insert(picture.pixels.end(), row, row + kWidth);
        }
        pictures_.push_back(
            {picture, creatures1::ui::detailed_toolbar_picture(picture)});
    }
    return true;
}

int C1MainToolBar::add_picture(HBITMAP bitmap) {
    const ToolbarPicture picture = read_bitmap(bitmap);
    if (picture.width <= 0) {
        return -1;
    }
    return add({picture, creatures1::ui::detailed_toolbar_picture(picture)});
}

int C1MainToolBar::add_kit_icon(int index, const std::string& program) {
    if (index < 0 || index >= static_cast<int>(pictures_.size()) ||
        !pictures_[index].detailed.pixels.empty()) {
        return index;
    }
    const ToolbarPicture icon = read_kit_icon(program);
    if (icon.pixels.empty()) {
        return index;
    }
    return add({pictures_[index].original, icon});
}

int C1MainToolBar::add(Picture picture) {
    // The game asks for every kit's picture again when one more kit is
    // registered while it runs.
    const auto same = std::find_if(
        pictures_.begin(), pictures_.end(), [&](const Picture& other) {
            return other.original.pixels == picture.original.pixels &&
                   other.detailed.pixels == picture.detailed.pixels;
        });
    if (same != pictures_.end()) {
        return static_cast<int>(same - pictures_.begin());
    }
    pictures_.push_back(std::move(picture));
    // The new one joins the pictures in use.
    renew_pictures();
    return static_cast<int>(pictures_.size()) - 1;
}

void C1MainToolBar::renew_pictures() {
    if (laid_out_ && use_pictures(layout_, detailed_)) {
        size_buttons();
    }
}

void C1MainToolBar::size_buttons() {
    SendMessage(TB_SETBUTTONSIZE, 0,
                MAKELPARAM(layout_.button_width, layout_.button_height));
}

bool C1MainToolBar::use_pictures(const creatures1::ui::ToolbarLayout& layout,
                                 bool detailed) {
    // The common controls put a picture's rectangle half of the padding
    // below its button's top, or centre it, and may paint all of it, so it
    // must end inside the button's raised edges.  Wine takes no more than
    // two pixels for a padding, but paints nothing round a picture: the
    // rectangle is made for the padding that was taken.
    const int most = creatures1::ui::kToolbarPadding * layout.multiple;
    const LRESULT old_padding = SendMessage(
        TB_SETPADDING, 0,
        MAKELPARAM(2 * ::GetSystemMetrics(SM_CXEDGE), most));
    const int padding = (std::min)(
        static_cast<int>(HIWORD(SendMessage(TB_GETPADDING))), most);
    const ToolbarColours colours = system_colours();
    const int count = static_cast<int>(pictures_.size());
    CImageList images;
    CImageList disabled_images;
    for (const Picture& picture : pictures_) {
        const ToolbarPicture& shown =
            detailed && layout.multiple % 2 == 0 &&
                    !picture.detailed.pixels.empty()
                ? picture.detailed
                : picture.original;
        if (!add_image(images,
                       creatures1::ui::toolbar_button_picture(
                           shown, colours, layout, padding, false),
                       count) ||
            !add_image(disabled_images,
                       creatures1::ui::toolbar_button_picture(
                           shown, colours, layout, padding, true),
                       count)) {
            SendMessage(TB_SETPADDING, 0, static_cast<LPARAM>(old_padding));
            return false;
        }
    }
    // The control uses the lists but does not own them: the old ones go once
    // it has the new ones.
    CToolBarCtrl& control = GetToolBarCtrl();
    control.SetImageList(&images);
    control.SetDisabledImageList(&disabled_images);
    images_.DeleteImageList();
    images_.Attach(images.Detach());
    disabled_images_.DeleteImageList();
    disabled_images_.Attach(disabled_images.Detach());
    return true;
}

creatures1::ui::ToolbarItems C1MainToolBar::items() const {
    creatures1::ui::ToolbarItems items;
    // Item 0 is the speech box's place.
    const int count = GetToolBarCtrl().GetButtonCount();
    for (int index = 1; index < count; ++index) {
        ++((GetButtonStyle(index) & TBBS_SEPARATOR) != 0 ? items.separators
                                                         : items.buttons);
    }
    return items;
}

void C1MainToolBar::fit(CSize frame, int multiple, bool detailed,
                        C1SpeechBox& speech_box) {
    if (GetSafeHwnd() == nullptr || pictures_.empty()) {
        return;
    }
    CRect inside(CPoint(0, 0), frame);
    CalcInsideRect(inside, TRUE);
    const creatures1::ui::ToolbarLayout layout =
        creatures1::ui::lay_out_toolbar(items(), inside.Width(), multiple);
    if (laid_out_ && layout == layout_ && detailed == detailed_) {
        return;
    }
    if ((!laid_out_ || layout.multiple != layout_.multiple ||
         layout.button_width != layout_.button_width ||
         detailed != detailed_) &&
        !use_pictures(layout, detailed)) {
        return;
    }
    layout_ = layout;
    detailed_ = detailed;
    laid_out_ = true;
    size_buttons();
    const int count = GetToolBarCtrl().GetButtonCount();
    for (int index = 0; index < count; ++index) {
        const UINT style = GetButtonStyle(index);
        if ((style & TBBS_SEPARATOR) != 0) {
            // A separator's "image" is its width.
            SetButtonInfo(index, GetItemID(index), style,
                          index == 0 ? layout.box_width
                                     : layout.separator_width);
        }
    }
    CRect slot;
    GetItemRect(0, &slot);
    speech_box.place(slot, layout.multiple);
    Invalidate();
}

} // namespace creatures1::platform
