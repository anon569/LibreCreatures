#pragma once

#include "body.hpp"

#include "../display/image.hpp"

#include <cstdint>

namespace creatures1::creatures {

// LibreCreatures deviations (original-bugs.md rows 117, 118, 120 and 122): how
// some of the shipped norns' and grendels' pictures are stored.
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

// A picture that is cut off, and another one that has the whole drawing.
struct CutPicture {
    std::uint32_t picture;  // known by its sizes and pixels, as in row 120
    std::uint32_t whole;    // the other one, likewise
    std::uint8_t number;    // the place of that one in its file
    bool mirrored;          // it faces the other way
    // Where the cut picture's upper left corner lies on it, once it is turned
    // to the same side.
    std::int8_t x;
    std::int8_t y;
    // The file that has the whole one, if it is a norn's of another age.
    display::SpriteFileId file = 0;
};

// Row 122: 67 pictures of norns are cut off, and another picture still has the
// column or row of the drawing that they lack: the same view to the other side
// or, of a head, the one with the eyes open or shut.  A limb has it in the file
// of the other limb of the pair, a head or a body in its own.  For eight limbs
// it is the same picture of the child or of the senile norn.  Null for any
// other picture.
const CutPicture* find_cut_picture(const std::uint8_t* pixels, int width,
                                   int height);

// The column or row that a cut picture of this size lacks, out of the whole
// one.  Empty if that is another picture than it should be.
display::ImageEdge missing_edge(const CutPicture& cut, int width, int height,
                                const std::uint8_t* whole, int whole_width,
                                int whole_height);

} // namespace creatures1::creatures
