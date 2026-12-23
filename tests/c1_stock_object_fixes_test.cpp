// The repairs of the shipped world's objects (objects/stock_object_fixes.hpp),
// docs/original-bugs.md row 97.
//
// The stock World.sfc and Eden.sfc save every lemon (2 6 4) with render
// plane 0, and a drop puts a lemon back on that plane, so a lemon let go of
// in front of the plants or the scenery under the distillery lands out of
// sight behind them.  Row 97 gives a lemon whose saved plane (the one a drop
// restores) is 0 the plane just below the carrot's, 499, when a world loads,
// and leaves the plane it draws on until then alone; the lemon's timer, which
// puts it back on the tree, puts it back on plane 0.
//
// The expectations follow LC_FIX(97), so the test also holds for a native
// build of the engine.
#include "common/compat.hpp"
#include "objects/entity.hpp"
#include "objects/object.hpp"
#include "objects/simple_object.hpp"
#include "objects/stock_object_fixes.hpp"

#include <cstdint>
#include <cstdio>
#include <memory>

namespace c1 = creatures1;
using c1::objects::Entity;
using c1::objects::Object;
using c1::objects::SimpleObject;
using c1::objects::repair_stock_lemon_drop_plane;
using c1::objects::return_stock_lemon_to_tree_plane;

namespace {

int g_failures = 0;

void expect(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++g_failures;
    }
}

// The classifier as the world file packs it: family, genus, species, event.
constexpr std::uint32_t classifier(int family, int genus, int species,
                                   int event = 0) {
    return (static_cast<std::uint32_t>(family) << 24) |
           (static_cast<std::uint32_t>(genus) << 16) |
           (static_cast<std::uint32_t>(species) << 8) |
           static_cast<std::uint32_t>(event);
}

struct Planes {
    int entity;
    int saved;
};

// A simple object as a world load leaves it: its classifier, its entity on
// `entity_plane` (none if negative) and the plane a drop restores.
std::unique_ptr<SimpleObject> make(std::uint32_t packed, int entity_plane,
                                   int saved_plane) {
    auto object = std::make_unique<SimpleObject>();
    object->set_classifier_base(packed);
    object->saved_entity_render_plane = saved_plane;
    if (entity_plane >= 0) {
        auto entity = std::make_unique<Entity>();
        entity->set_render_plane(entity_plane);
        object->set_entity(std::move(entity));
    }
    return object;
}

Planes planes(const SimpleObject& object) {
    return {object.entity() != nullptr ? object.entity()->render_plane() : -1,
            object.saved_entity_render_plane};
}

bool repaired(std::uint32_t packed, int entity_plane, int saved_plane,
              Planes expected, bool expected_change, const char* what) {
    auto object = make(packed, entity_plane, saved_plane);
    const bool changed = repair_stock_lemon_drop_plane(*object);
    const Planes after = planes(*object);
    const bool ok = changed == expected_change &&
                    after.entity == expected.entity &&
                    after.saved == expected.saved;
    if (!ok) {
        std::fprintf(stderr,
                     "FAIL: %s: changed %d planes %d/%d, expected %d %d/%d\n",
                     what, changed ? 1 : 0, after.entity, after.saved,
                     expected_change ? 1 : 0, expected.entity,
                     expected.saved);
        ++g_failures;
    }
    return ok;
}

bool returned(std::uint32_t packed, int entity_plane, int saved_plane,
              Planes expected, bool expected_change, const char* what) {
    auto object = make(packed, entity_plane, saved_plane);
    const bool changed = return_stock_lemon_to_tree_plane(*object);
    const Planes after = planes(*object);
    const bool ok = changed == expected_change &&
                    after.entity == expected.entity &&
                    after.saved == expected.saved;
    if (!ok) {
        std::fprintf(stderr,
                     "FAIL: %s: changed %d planes %d/%d, expected %d %d/%d\n",
                     what, changed ? 1 : 0, after.entity, after.saved,
                     expected_change ? 1 : 0, expected.entity,
                     expected.saved);
        ++g_failures;
    }
    return ok;
}

// An object that is not a simple object, with a lemon's classifier.
class OtherObject final : public Object {
public:
    explicit OtherObject(std::uint32_t packed) { set_classifier_base(packed); }
};

} // namespace

int main() {
    const bool fixed = LC_FIX(97);
    const int dropped = fixed ? c1::objects::kDroppedLemonRenderPlane : 0;
    const std::uint32_t lemon = classifier(2, 6, 4);

    expect(c1::objects::kStockLemonClassifier == lemon,
           "the lemon's classifier is 2 6 4");
    expect(c1::objects::kDroppedLemonRenderPlane == 499,
           "a dropped lemon lands just below the carrot's plane");

    // A stock lemon, as the shipped world saves it: both planes 0.  It
    // keeps drawing on plane 0 until it is dropped.
    repaired(lemon, 0, 0, {0, dropped}, fixed, "stock lemon");
    // The classifier's event byte does not matter.
    repaired(classifier(2, 6, 4, 9), 0, 0, {0, dropped}, fixed,
             "stock lemon, event byte set");

    // A lemon held by the hand when the world was saved: it draws on the
    // hand's plane, and its drop restores plane 0.
    repaired(lemon, 9999, 0, {9999, dropped}, fixed, "held lemon");
    // A lemon with no entity yet.
    repaired(lemon, -1, 0, {-1, dropped}, fixed, "lemon without entity");

    // Saved planes other than 0 are left alone: a world saved with the row
    // on, lemons that COBs made on planes of their own, and the boundary
    // above 0.
    repaired(lemon, 0, 499, {0, 499}, false, "lemon dropped with the row on");
    repaired(lemon, 499, 499, {499, 499}, false,
             "lemon on the tree after a drop with the row on");
    repaired(lemon, 0, 1, {0, 1}, false, "saved plane 1");
    repaired(lemon, 500, 500, {500, 500}, false, "lemon on plane 500");
    repaired(lemon, 4500, 4500, {4500, 4500}, false, "lemon on plane 4500");
    repaired(lemon, 0, 700, {0, 700}, false,
             "lemon with a saved plane of its own");

    // A second load finds nothing more to do.
    {
        auto object = make(lemon, 0, 0);
        repair_stock_lemon_drop_plane(*object);
        expect(!repair_stock_lemon_drop_plane(*object),
               "the repair is done once");
        const Planes after = planes(*object);
        expect(after.entity == 0 && after.saved == dropped,
               "a second repair keeps the planes");
    }

    // Other objects on plane 0 are left alone: the neighbours of the lemon
    // in the food genus, the same species in another genus or family, and
    // a herb.
    repaired(classifier(2, 6, 3), 0, 0, {0, 0}, false, "carrot");
    repaired(classifier(2, 6, 5), 0, 0, {0, 0}, false, "food 2 6 5");
    repaired(classifier(2, 7, 4), 0, 0, {0, 0}, false, "2 7 4");
    repaired(classifier(3, 6, 4), 0, 0, {0, 0}, false, "3 6 4");
    repaired(classifier(2, 4, 9), 0, 0, {0, 0}, false, "herb 2 4 9");

    // An object of another kind with the lemon's classifier is left alone.
    {
        OtherObject other(lemon);
        expect(!repair_stock_lemon_drop_plane(other),
               "an object that is not a simple object");
    }

    // The lemon's timer (it grows back on the tree): a lemon on the plane
    // a drop gives it goes back to plane 0; any other plane stays.
    const int back = fixed ? 0 : 499;
    returned(lemon, 499, 499, {back, 499}, fixed, "lemon growing back");
    returned(classifier(2, 6, 4, 9), 499, 499, {back, 499}, fixed,
             "lemon growing back, event byte set");
    returned(lemon, 0, 499, {0, 499}, false, "lemon already on the tree");
    returned(lemon, 9999, 499, {9999, 499}, false, "held lemon");
    returned(lemon, 500, 500, {500, 500}, false, "lemon on plane 500");
    returned(lemon, 498, 0, {498, 0}, false, "lemon on plane 498");
    returned(lemon, -1, 499, {-1, 499}, false, "lemon without entity");
    returned(classifier(2, 6, 3), 499, 499, {499, 499}, false,
             "carrot on plane 499");

    // A whole round: load, drop, grow back, drop again.
    {
        auto object = make(lemon, 0, 0);
        repair_stock_lemon_drop_plane(*object);
        // A drop puts the lemon on its saved plane.
        object->entity()->set_render_plane(object->saved_entity_render_plane);
        expect(planes(*object).entity == dropped, "a dropped lemon");
        return_stock_lemon_to_tree_plane(*object);
        expect(planes(*object).entity == 0 && planes(*object).saved == dropped,
               "a lemon back on the tree");
        object->entity()->set_render_plane(object->saved_entity_render_plane);
        expect(planes(*object).entity == dropped, "a lemon dropped again");
    }

    if (g_failures != 0) {
        std::fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("stock object fixes: ok (row 97 %s)\n",
                fixed ? "fixed" : "native");
    return 0;
}
