#pragma once

#include "body.hpp"

#include <cstdint>

namespace creatures1::creatures {

// LibreCreatures deviations (original-bugs.md rows 117, 118 and 120): how some
// of the shipped norns' and grendels' pictures are stored.
//
// A body part has ten pictures, the views the .att file has a line for.  A
// head has 26: the ten views, the happy, the sad and the angry face, all seen
// from the front, and the same thirteen with the eyes shut.  The sprite files
// with a fault are known by the sizes of all their pictures, so other art is
// left alone.  The files on disk are not touched.

// Row 117: three files hold some views in each other's places or a picture of
// another part.  Gives these parts the picture of the view they are in, and
// with it the .att file's line that belongs to the picture.  The arguments may
// be null.
void show_misplaced_pictures(LimbPart* head, LimbPart* left_arm,
                             LimbPart* right_arm);

struct HeadPictureShift {
    int x = 0;
    int y = 0;
};

// Row 118: how far to the right and down the head stands in one of its 26
// pictures, against where it stands in the one with the eyes open or, for a
// face, in the neutral one.  These share one line of the .att file, so the
// head jumps by this much unless the picture is moved back.
HeadPictureShift head_picture_shift(const LimbPart& head,
                                    std::uint8_t picture);

// Row 120: 102 pictures have stray pixels beside the drawing or at its edge:
// remains of the frame they were cut out with, of the sheet they were drawn on
// or, on some heads and limbs, single pixels.  Makes them transparent.  The
// pictures are known by their pixels, as they are in the .spr file.
void clear_stray_marks(std::uint8_t* pixels, int width, int height);

} // namespace creatures1::creatures
