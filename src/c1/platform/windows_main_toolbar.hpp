#pragma once

#include "windows_prelude.hpp"

#include <afxcmn.h>
#include <afxext.h>
#include <afxwin.h>

#include "../ui/toolbar_layout.hpp"

#include <vector>

namespace creatures1::platform {

// The speech box: the combo where words are typed for the hand to say.  At
// the original size it is the system's combo and nothing else.  Enlarged, it
// still is, but the system leaves the arrow's button as narrow as a scroll
// bar however tall the box grows, so the box draws itself: the same frame,
// button and arrow, enlarged as the buttons' pictures are.
class C1SpeechBox final : public CComboBox {
public:
    // Moves the box to `slot` of the toolbar, enlarged `multiple` times.
    void place(const CRect& slot, int multiple);

protected:
    LRESULT WindowProc(UINT message, WPARAM w_param, LPARAM l_param) override;
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnPaint();
    DECLARE_MESSAGE_MAP()

private:
    void set_multiple(int multiple);
    void set_height(int height);
    // The enlarged button, in the box's client coordinates.
    CRect button_rect() const;
    void place_edit();

    int multiple_ = 1;
    bool drawn_pressed_ = false;
    // The font and the box's height at the original size.
    LOGFONT normal_font_{};
    int normal_height_ = 0;
    CFont font_;
};

// The main toolbar: CToolBar with the button-face erase the system class
// provides on Windows, with pictures that can be enlarged at any time, and
// with spacing that follows the window's width.
class C1MainToolBar final : public CToolBar {
public:
    // Takes the button pictures from a bitmap resource, side by side.
    bool load_pictures(UINT resource_id);
    // Adds a kit's picture; its index for SetButtonInfo, or -1.
    int add_picture(HBITMAP bitmap);

    // Lays the bar and the speech box in it out for a frame of this client
    // size, enlarged `multiple` times.  One that `may_shrink` takes the next
    // smaller multiple in a frame too narrow for all of it.
    void fit(CSize frame, int multiple, bool may_shrink,
             C1SpeechBox& speech_box);

protected:
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnSysColorChange();
    DECLARE_MESSAGE_MAP()

private:
    creatures1::ui::ToolbarItems items() const;
    // Makes the image lists for this multiple and hands them to the toolbar.
    bool use_pictures(int multiple);
    // The same for pictures or colours that changed.
    void renew_pictures();
    void size_buttons();

    // As the bitmaps hold them, in the 1996 colours.
    std::vector<creatures1::ui::ToolbarPicture> pictures_;
    CImageList images_;
    CImageList disabled_images_;
    int images_multiple_ = 0;  // 0 before the first fit()
    creatures1::ui::ToolbarLayout layout_;
};

} // namespace creatures1::platform
