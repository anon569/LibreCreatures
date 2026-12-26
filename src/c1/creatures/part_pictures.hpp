#pragma once

#include "body.hpp"

#include "../display/image.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace creatures1::creatures {

// LibreCreatures deviations (original-bugs.md rows 117, 118, 120 and 122 to
// 128): how some of the shipped norns' and grendels' pictures are stored.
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

// Row 120: 127 pictures have stray pixels beside the drawing or at its edge:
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
};

// Row 122: 76 pictures of norns are cut off, the last column or row of the
// drawing is missing.  The same view to the other side still has it or, of a
// head, the picture with the eyes open or shut.  A limb has it in the file of
// the other limb of the pair, a head or a body in its own.  Null for a picture
// that is not cut off.
const CutPicture* find_cut_picture(const std::uint8_t* pixels, int width,
                                   int height);

// The column or row that a cut picture of this size lacks, out of the whole
// one.  Empty if that is another picture than it should be.
display::ImageEdge missing_edge(const CutPicture& cut, int width, int height,
                                const std::uint8_t* whole, int whole_width,
                                int whole_height);

// Some pixels of the column that a picture lacks, from this row of it
// downwards, and where the first of them is in another picture.
struct EdgeRun {
    std::uint8_t row;
    std::uint8_t x;
    std::uint8_t y;
    std::uint8_t count;
};

// What another picture has for the column that a cut picture lacks.
struct EdgePiece {
    std::uint32_t picture;       // known by its sizes and pixels, as in row 120
    std::uint32_t source;        // the other one, likewise
    display::SpriteFileId file;  // the file that has it
    std::uint8_t number;         // and its place there
    EdgeRun runs[7] = {};
};

// Row 122 as well: 37 pictures of norns' limbs lack their first column, and no
// other picture of the same norn shows what belongs there.  It is put together
// from those of the other sex and of other ages, which are the same drawing,
// and in some places from the picture itself.  Empty for a picture that is none
// of them.
std::vector<const EdgePiece*> find_edge_pieces(const std::uint8_t* pixels,
                                               int width, int height);

// Puts a piece into the column on the left of a picture of this height.  False
// if the other picture is not the one that it should be.
bool add_edge_piece(display::ImageEdge& edge, const EdgePiece& piece,
                    int height, const std::uint8_t* source, int source_width,
                    int source_height);

// Some pixels in one line of a picture.
struct PixelRun {
    std::uint8_t x;
    std::uint8_t y;
    std::uint8_t count;
};

// A picture that gets pixels out of another one, or from another place of its
// own.
struct PatchedPicture {
    int row;                     // of original-bugs.md
    std::uint32_t picture;       // known by its sizes and pixels, as in row 120
    std::uint32_t source;        // the other one, likewise
    display::SpriteFileId file;  // the file that has it
    std::uint8_t number;         // and its place there
    // Where the patched picture's upper left corner lies on it.
    std::int8_t x;
    std::int8_t y;
    // The pixels that it gets from there.  Row 123 goes by their colour.
    PixelRun pixels[9] = {};
    // The file where it gets them, if another one has the same picture and is
    // right.
    display::SpriteFileId only_in = 0;
    // The other one faces the other way.  The patched picture lies on it like
    // that once it is turned to the same side.
    bool mirrored = false;
};

// Row 120: some of the sheet is left on three more pictures, 5 to 7 of the
// right upper arm of the child female Pixie Norn, K411.spr, and pixels of their
// outline have other colours or are missing.  The left arm's, I411.spr 1 to 3,
// are the same drawings and have none of this.
// Row 123: the head of the Santa Norn of slot 3, A003.spr, is that of the grown
// male Horse Norn, A022.spr, in red and with a hat and a beard.  Two greens of
// the iris are missing from the whole file, so the eyes have holes in ten of
// its pictures.
// Row 124: the right thigh of the grown female Purple Mountain Norn from
// behind, F424.spr 9, is narrower than the male's, F024.spr 9.  With the joints
// of row 116 the background shows between it and the hand.  It gets nine pixels
// of the male's outline.
// Row 125: the left forearm of the child and the senile female Forest Norn from
// behind, J415.spr 9 and J465.spr 9, has a patch of six bright blue pixels.
// They take the colours that the grown one's, J425.spr 9, has there.
// Row 126: 34 pictures of heads with the eyes shut have pixels of the open eye
// on the lids, most of them the Ron Norns'.  They take those of the lid that
// another picture shows there or, where none does, the ones beside them.
// Row 127: the angry face of the senile female Ron Norn with the eyes shut,
// A466.spr 25, is the child's.  All but the eyelids comes from her own with the
// eyes open, picture 12.  The angry face is shown with row 88 only.
// Row 128: the female Ron Norns' heads are the males' in other colours.  In
// eight pictures ten pixels of the males' green eyes are left in the blue ones.
// Eight take the colour of a pixel close by.  The two at the edge of the eye
// are taken out, as the child's pictures have nothing there.
//
// What a picture of this file gets by the given rows, in the order in which it
// gets it.
std::vector<const PatchedPicture*> find_patched_pictures(
    const std::vector<int>& rows, display::SpriteFileId file,
    const std::uint8_t* pixels, int width, int height);

// A pixel that a picture gets, by its place in the picture.
struct PatchPixel {
    std::size_t at;
    std::uint8_t colour;
};

// What a patched picture gets out of the other one: the pixels that are listed
// or, in row 123, the two greens for its holes.  Empty if that is another
// picture than it should be, or has a green where there is no hole.
std::vector<PatchPixel> picture_patch(const PatchedPicture& patched,
                                      const std::uint8_t* pixels, int width,
                                      int height, const std::uint8_t* source,
                                      int source_width, int source_height);

} // namespace creatures1::creatures
