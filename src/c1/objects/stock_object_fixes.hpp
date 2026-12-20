#pragma once

#include <cstdint>

namespace creatures1::objects {

class Object;
class SimpleObject;

// Fixes to objects of the shipped world, made on every load
// (C1WindowsDocument::repair_world_data).  docs/original-bugs.md row 97.

// The lemon (2 6 4).
inline constexpr std::uint32_t kStockLemonClassifier = 0x02060400u;
// The plane a dropped lemon lands on: one below the carrot's (2 6 3), 500.
inline constexpr int kDroppedLemonRenderPlane = 499;

// Row 97: the stock world's lemons draw on plane 0, and a drop puts a lemon
// back on that plane, so a dropped lemon can land out of sight behind
// scenery, plants and machines.  A lemon whose saved plane (the one a drop
// restores) is 0 gets kDroppedLemonRenderPlane instead; the plane it draws
// on until then is left alone, so a lemon on the tree draws as before.  Any
// other saved plane is left as it is, so a lemon that a COB makes on a
// plane of its own keeps it.  Returns whether the plane changed.
bool repair_stock_lemon_drop_plane(Object& object);

// Row 97: the lemon's timer script (2 6 4 9) is what puts a lemon back on
// the tree, and it runs for nothing else.  When the timer of a stock lemon
// on kDroppedLemonRenderPlane fires, the lemon goes back to plane 0, so a
// lemon on the tree always draws as in the shipped world.  Called just
// before the timer event is dispatched.  Returns whether the plane changed.
bool return_stock_lemon_to_tree_plane(SimpleObject& lemon);

} // namespace creatures1::objects
