#pragma once

// Widgets for kit pages laid out in code: a page base whose controls are
// made and placed in code (so it can grow with the window), and a
// flicker-free view drawn by a callback.  Not in the 1996 kits, whose pages
// were fixed dialog templates.

#include "c1kitshell/kit_shell.hpp"

#include <functional>

namespace c1kitshell {

// A child window drawn by a callback into an off-screen bitmap, so it never
// flickers; mouse movement (and leaving, as (-1, -1)) and clicks are passed
// on.
class PaintedView : public CWnd {
public:
    using Painter = std::function<void(CDC&, const CRect&)>;
    using MouseHandler = std::function<void(CPoint, bool clicked)>;

    bool create(CWnd& parent, UINT id, Painter painter);
    void set_mouse_handler(MouseHandler handler) { mouse_ = std::move(handler); }
    void set_double_click_handler(std::function<void(CPoint)> handler) {
        double_click_ = std::move(handler);
    }
    void redraw() { if (GetSafeHwnd() != nullptr) Invalidate(FALSE); }
    // A painting larger than the view scrolls: `size` is how large it is
    // (scroll bars appear when it does not fit; (0, 0) for none), and the
    // painter shifts what it draws by scroll_position().
    void set_content_size(CSize size);
    CPoint scroll_position() const { return scroll_; }

protected:
    afx_msg void OnPaint();
    afx_msg void OnSize(UINT type, int cx, int cy);
    afx_msg void OnHScroll(UINT code, UINT position, CScrollBar* bar);
    afx_msg void OnVScroll(UINT code, UINT position, CScrollBar* bar);
    afx_msg BOOL OnMouseWheel(UINT flags, short delta, CPoint point);
    afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg void OnLButtonDown(UINT flags, CPoint point);
    afx_msg void OnLButtonDblClk(UINT flags, CPoint point);
    afx_msg void OnMouseLeave();
    DECLARE_MESSAGE_MAP()

private:
    Painter painter_;
    MouseHandler mouse_;
    std::function<void(CPoint)> double_click_;
    bool tracking_ = false;
    CSize content_{0, 0};
    CPoint scroll_{0, 0};
    void update_scroll_bars();
    void scroll_to(int bar, int position);
};

// Distinct colours: for plotted lines (the 1996 kits' red, blue, green and
// purple first), and one per standard brain lobe.
COLORREF series_colour(int index);
COLORREF lobe_colour(int lobe);
// `b_percent` of b over a.
COLORREF blend(COLORREF a, COLORREF b, int b_percent);

// A property page on a blank dialog template, whose controls are made in
// create_controls() and placed in layout() whenever the page changes size.
// It has a Close button (IDCLOSE) that asks the game to close the kit.
class LayoutPage : public CPropertyPage {
public:
    LayoutPage(KitSheet& sheet, UINT blank_dialog, UINT title_string);

protected:
    BOOL OnInitDialog() override;
    BOOL OnSetActive() override;
    virtual void create_controls() = 0;
    virtual void layout(int width, int height) = 0;
    afx_msg void OnSize(UINT type, int cx, int cy);
    afx_msg void OnCloseKit();
    DECLARE_MESSAGE_MAP()

    // Makes a control with the page's font.
    CWnd* make(CWnd& control, LPCTSTR window_class, LPCTSTR text, DWORD style,
               UINT id, DWORD ex_style = 0);
    void place(CWnd& control, int x, int y, int width, int height);
    // The same in the page's dialog units (the classic look places controls
    // where the 1996 templates had them).
    void place_dlu(CWnd& control, int x, int y, int width, int height);
    // A line of text in the page's font, plus a little.
    int text_height() const { return text_height_; }
    // The same, measured on any page (a page has its own only once it is
    // first shown).
    static int measure_text_height(const CWnd& page);
    // The usual gap and button height.
    static constexpr int kMargin = 7;
    static constexpr int button_height(int text_height) { return text_height + 8; }
    int button_height() const { return button_height(text_height_); }
    // The Close button, bottom right.
    void place_close(int width, int height);

    KitSheet& kit_sheet_;
    CString title_;
    CButton close_;
    bool created_ = false;

private:
    int text_height_ = 13;
};

// A dialog made by hand as a page's child (a 1996 page inside a modern
// one) gets a themed tab page's background, as the sheet's own pages do.
// Nothing where the theme library is missing.
void theme_as_tab_page(CWnd& dialog);

// The modern injection pages' reading, on a pale card: the chemical's name,
// a 0..255 bar with its level in the creature now in the liquid's colour
// and, paler, where `dose` would take it (the game adds the dose and stops
// at 255), and the two numbers.  `now` below 0: no creature to read.
void draw_dose_reading(CDC& dc, const CRect& rect, CFont* font, const CString& name, int now,
                       int dose, COLORREF liquid);

} // namespace c1kitshell
