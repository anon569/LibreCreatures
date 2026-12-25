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
// An enlarged one is made of picture pixels, each `multiple` pixels wide and
// high: every size is a multiple of that, so all of the pictures' pixels
// have the same size and lie on one grid.
struct ToolbarLayout {
    int multiple = 1;
    int button_width = 23;
    int button_height = 22;
    int separator_width = 10;
    int box_width = 150;
};

bool operator==(const ToolbarLayout& a, const ToolbarLayout& b);

// Fits a toolbar with its pictures enlarged `multiple` times into `width`
// pixels.  Where the original's spacing is too wide, the parts give way one
// after the other: the speech box, the gaps between the groups of buttons,
// the room beside the pictures, and then the box once more.  The room a
// wider window leaves stays empty, and one too narrow even so cuts the last
// buttons off, as the original does.
ToolbarLayout lay_out_toolbar(ToolbarItems items, int width, int multiple);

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
// system's colours, on the button face.  Its rectangle lies between the
// button's raised edges and is `padding` lower than the button, half of
// which the toolbar leaves above it.  The picture stands where the original
// has it, three picture pixels below the button's top.  A disabled one has
// a white edge one picture pixel further right and down; an enabled one
// leaves a pixel free on the right, where it moves when it is pressed.
ToolbarPicture toolbar_button_picture(const ToolbarPicture& picture,
                                      const ToolbarColours& colours,
                                      const ToolbarLayout& layout,
                                      int padding, bool disabled);

} // namespace creatures1::ui
