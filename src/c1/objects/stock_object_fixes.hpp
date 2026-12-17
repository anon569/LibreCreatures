#pragma once

#include <cstdint>

namespace creatures1::objects {

class Object;

// Fixes to objects of the shipped world, made on every load
// (C1WindowsDocument::repair_world_data).  docs/original-bugs.md row 97.

// The lemon (2 6 4).
inline constexpr std::uint32_t kStockLemonClassifier = 0x02060400u;
// The plane the stock world gives the carrot (2 6 3).
inline constexpr int kRepairedLemonRenderPlane = 500;

// Row 97: the stock world's lemons draw on plane 0, so a dropped lemon can
// land out of sight behind scenery, plants and machines.  A lemon whose
// plane, or whose saved plane (the one a drop restores), is 0 gets
// kRepairedLemonRenderPlane instead.  Any other plane is left as it is, so
// a lemon that a COB makes on a plane of its own keeps it.  Returns whether
// a plane changed.
bool repair_stock_lemon_render_plane(Object& object);

} // namespace creatures1::objects
