#pragma once

#include "toolbar_layout.hpp"

namespace creatures1::ui {

// The toolbar's pictures drawn in more detail, for an enlarged toolbar.
//
// The pictures are 16 pixels wide and high.  Enlarged, each of their pixels
// becomes a square of at least 2 x 2.  A detailed picture shows the same
// thing with 32 x 32 pixels, in the manner of the 32 x 32 icons of the 1996
// kits' programs: outlines one pixel thick, light from the upper left.
//
// The drawings are held as the pixels that differ from the enlarged picture,
// so one can only be made from the picture it is for.

// The detailed picture for a picture of the toolbar, 16 pixels wide and high
// and in the bitmap's own colours; an empty one if there is none for exactly
// this picture.
ToolbarPicture detailed_toolbar_picture(const ToolbarPicture& picture);

} // namespace creatures1::ui
