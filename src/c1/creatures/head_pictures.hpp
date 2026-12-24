#pragma once

#include "body.hpp"

#include <cstdint>

namespace creatures1::creatures {

// LibreCreatures deviation (original-bugs.md row 117): how one of the shipped
// norns' heads is stored.
//
// A head has 26 pictures: the ten views the .att file has a line for, the
// happy, the sad and the angry face, all seen from the front, and the same
// thirteen with the eyes shut.  A head is recognised by the sizes of all its
// pictures, so other art is left alone.  The files on disk are not touched.

// Which of the ten pictures shows a view.  It is the one of the same
// number, but the old male Banana norn's four to the left are stored in
// reverse order.  The .att file's lines belong to the pictures, so a view is
// joined by its picture's line.
std::uint8_t head_picture_of_view(const BodyPart& head, std::uint8_t view);

} // namespace creatures1::creatures
