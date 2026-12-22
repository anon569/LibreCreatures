#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace creatures1::display {

// LibreCreatures deviation (original-bugs.md row 107): the spinning top's
// pictures.
//
// The pictures of the shipped stop.spr were drawn at 24 x 32 and enlarged to
// 36 x 48 by repeating every second row and column.  A pixel of the drawing
// is therefore one or two pixels wide, and one or two high, depending on where
// it lies: the outline, the two painted rings and the pin change thickness
// from pixel to pixel, and curves turn into uneven steps.
//
// The repair redraws the same top at the same size with even pixels.  It is a
// list of the pixels that change, applied to the player's own file in memory;
// the file on disk is not touched.

// Whether this is the file's name ("stop.spr", in any case).
bool is_spinning_top_file(std::string_view file_name);

// Repairs a whole .spr file in place.  False, and nothing changed, unless the
// bytes are exactly those of the shipped file, so other art is left alone.
bool repair_spinning_top(std::vector<std::uint8_t>& spr);

} // namespace creatures1::display
