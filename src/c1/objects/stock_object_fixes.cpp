#include "stock_object_fixes.hpp"

#include "common/compat.hpp"
#include "entity.hpp"
#include "simple_object.hpp"

namespace creatures1::objects {

bool repair_stock_lemon_drop_plane(Object& object) {
    // LibreCreatures deviation (original-bugs.md row 97): world data, not
    // native code.  The stock World.sfc and Eden.sfc save every lemon with
    // render plane 0, the lowest plane anything in the world uses, and with
    // 0 as the plane a drop restores (SimpleObject::saved_entity_render_plane,
    // set only when the object is made or loaded).  The world draws objects
    // and scenery by plane, and plane 0 is also the plane of the plants, the
    // mushrooms and the scenery under the distillery (gallery "pill"), which
    // the world draws after the lemons.  A lemon let go of in front of one
    // of them lands behind it: it can still be picked up, but it cannot be
    // seen.  The other food draws in front of the machines and the scenery:
    // the carrot (2 6 3) on plane 500, the cheese, the coffee and the hootch
    // on 750.  A dropped lemon lands just below the carrot's plane, so it
    // draws in front of everything the carrot draws in front of, while the
    // objects on plane 500 (the carrots, the bees and the harp) still draw
    // in front of it, as they do in the shipped world.  The plane a lemon
    // draws on until it is first dropped is left alone, so the lemons on
    // the tree draw as before, and return_stock_lemon_to_tree_plane puts a
    // lemon that grows back on the tree on plane 0 again.
    if (!LC_FIX(97) ||
        (object.classifier_base() & 0xffffff00u) != kStockLemonClassifier) {
        return false;
    }
    auto* lemon = dynamic_cast<SimpleObject*>(&object);
    if (lemon == nullptr || lemon->saved_entity_render_plane != 0) {
        return false;
    }
    lemon->saved_entity_render_plane = kDroppedLemonRenderPlane;
    return true;
}

bool return_stock_lemon_to_tree_plane(SimpleObject& lemon) {
    // LibreCreatures deviation (original-bugs.md row 97).  The lemon's timer
    // script, 2 6 4 9, moves the lemon to a random place on the tree and
    // stops the timer; the drop script (2 6 4 5) starts the timer only for
    // a bitten lemon, which it has just hidden.  So a lemon's timer firing
    // means it is going back on the tree, where the shipped world draws it
    // on plane 0.  Only a lemon on the plane row 97 gives a dropped lemon is
    // moved; a held lemon (on the hand's plane) and a lemon on any plane
    // of its own are left alone.
    if (!LC_FIX(97) ||
        (lemon.classifier_base() & 0xffffff00u) != kStockLemonClassifier) {
        return false;
    }
    Entity* entity = lemon.entity();
    if (entity == nullptr ||
        entity->render_plane() != kDroppedLemonRenderPlane) {
        return false;
    }
    entity->set_render_plane(0);
    return true;
}

} // namespace creatures1::objects
