#pragma once

#include <cstdint>
#include <vector>

namespace creatures1::ui {

// What stands to the right of the speech box: buttons, and the separators
// between their groups.
struct ToolbarItems {
    int buttons = 0;
    int separators = 0;
};

// Sizes of the main toolbar's parts in pixels.  A default layout is the
// original's own: 23 x 22 buttons, 10 pixel separators, a 150 pixel box.
struct ToolbarLayout {
    // Every pixel of a button's picture is drawn this many pixels wide and
    // high, so that all of them have the same size at any size of the bar.
    int multiple = 1;
    int button_width = 23;
    int button_height = 22;
    int separator_width = 10;
    int box_width = 150;
};

bool operator==(const ToolbarLayout& a, const ToolbarLayout& b);

// Fits the toolbar into `width` pixels.  Pictures only grow by whole
// multiples; the room between them, and the speech box, give way when the
// bar would not fit, all in the same proportion.  A window wider than the
// bar leaves the rest empty, as the original does.
//
// `multiple` is the size asked for, or 0 for the one that suits a window of
// this width and `height`: the bar is to the window what the original's was
// to one that filled a 640 x 480 screen, as nearly as a whole multiple
// allows, if it fits.
ToolbarLayout lay_out_toolbar(ToolbarItems items, int width, int height,
                              int multiple);

// A rectangle of pixels, top row first, each 0x00RRGGBB.
struct ToolbarPicture {
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;
};

// The system colours a picture's black, grey, light grey, silver and white
// stand for.
struct ToolbarColours {
    std::uint32_t text = 0x000000;
    std::uint32_t shadow = 0x808080;
    std::uint32_t light = 0xdfdfdf;
    std::uint32_t face = 0xc0c0c0;
    std::uint32_t highlight = 0xffffff;
};

// The size of a button's own pictures; a taller bitmap's lower rows are not
// shown.
inline constexpr int kToolbarPictureWidth = 16;
inline constexpr int kToolbarPictureHeight = 15;

// The most, for each multiple, that a button may be higher than the
// rectangle its picture comes in.
inline constexpr int kToolbarPadding = 5;

// A button's picture as the toolbar's image list holds it: enlarged, in the
// system's colours, on the button face, and with a margin of at least one
// picture pixel round it for the white edge of a disabled button's picture.
// Its rectangle is `padding` lower than the button, half of which the
// toolbar leaves above it; the picture is in the middle of the button
// whatever the padding is.
ToolbarPicture toolbar_button_picture(const ToolbarPicture& picture,
                                      const ToolbarColours& colours,
                                      int multiple, int padding,
                                      bool disabled);

} // namespace creatures1::ui
