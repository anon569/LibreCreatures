#pragma once

#include "body.hpp"

#include <cstdint>

namespace creatures1::creatures {

// LibreCreatures deviations (original-bugs.md rows 117 and 118): how some of
// the shipped norns' heads are stored.
//
// A head has 26 pictures: the ten views the .att file has a line for, the
// happy, the sad and the angry face, all seen from the front, and the same
// thirteen with the eyes shut.  A head is recognised by the sizes of all its
// pictures, so other art is left alone.  The files on disk are not touched.

// Row 117: which of the ten pictures shows a view.  It is the one of the same
// number, but the old male Banana norn's four to the left are stored in
// reverse order.  The .att file's lines belong to the pictures, so a view is
// joined by its picture's line.
std::uint8_t head_picture_of_view(const BodyPart& head, std::uint8_t view);

struct HeadPictureShift {
    int x = 0;
    int y = 0;
};

// Row 118: how far to the right and down the head stands in a picture,
// against where it stands in the picture with the eyes open or, for a face,
// in the neutral one.  These share one line of the .att file, so the head
// jumps by this much unless the picture is moved back.
HeadPictureShift head_picture_shift(const BodyPart& head,
                                    std::uint8_t picture);

} // namespace creatures1::creatures
