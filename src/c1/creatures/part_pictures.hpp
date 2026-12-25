#pragma once

#include "body.hpp"

#include <cstdint>

namespace creatures1::creatures {

// LibreCreatures deviation (original-bugs.md row 117): some of the shipped
// norns' and grendels' pictures are stored in the wrong place.
//
// A body part has ten pictures, the views the .att file has a line for.  A
// head has 26: the ten views, the happy, the sad and the angry face, all seen
// from the front, and the same thirteen with the eyes shut.  Three files hold
// some views in each other's places or a picture of another part.  This gives
// the parts the picture of the view they are in, and with it the .att file's
// line that belongs to the picture.  The files are known by the sizes of all
// their pictures, so other art is left alone; the files on disk are not
// touched.  The arguments may be null.
void show_misplaced_pictures(LimbPart* head, LimbPart* left_arm,
                             LimbPart* right_arm);

} // namespace creatures1::creatures
