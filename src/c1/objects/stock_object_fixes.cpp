#include "stock_object_fixes.hpp"

#include "common/compat.hpp"
#include "entity.hpp"
#include "simple_object.hpp"

namespace creatures1::objects {

bool repair_stock_lemon_render_plane(Object& object) {
    // LibreCreatures deviation (original-bugs.md row 97): world data, not
    // native code.  The stock World.sfc and Eden.sfc save every lemon with
    // render plane 0, the lowest plane anything in the world uses.  The
    // world draws objects and scenery by plane, and plane 0 is also the
    // plane of the plants, the mushrooms and the scenery under the
    // distillery (gallery "pill"), which the world draws after the lemons.
    // A lemon let go of in front of one of them lands behind it: it can
    // still be picked up, but it cannot be seen.  The carrot (2 6 3) draws
    // on plane 500; the lemon gets the same plane.
    if (!LC_FIX(97) ||
        (object.classifier_base() & 0xffffff00u) != kStockLemonClassifier) {
        return false;
    }
    auto* lemon = dynamic_cast<SimpleObject*>(&object);
    if (lemon == nullptr) {
        return false;
    }
    bool changed = false;
    if (lemon->saved_entity_render_plane == 0) {
        lemon->saved_entity_render_plane = kRepairedLemonRenderPlane;
        changed = true;
    }
    Entity* entity = lemon->entity();
    if (entity != nullptr && entity->render_plane() == 0) {
        entity->set_render_plane(kRepairedLemonRenderPlane);
        changed = true;
    }
    return changed;
}

} // namespace creatures1::objects
