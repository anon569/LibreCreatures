// The repairs of the shipped world's objects (objects/stock_object_fixes.hpp),
// docs/original-bugs.md row 97.
//
// The stock World.sfc and Eden.sfc save every lemon (2 6 4) with render
// plane 0, so a lemon let go of in front of the plants or the scenery under
// the distillery lands out of sight behind them.  Row 97 gives a lemon whose
// plane or saved plane is 0 the carrot's plane, 500, when a world loads.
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
using c1::objects::repair_stock_lemon_render_plane;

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
    const bool changed = repair_stock_lemon_render_plane(*object);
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
    const int lemon_plane = fixed ? c1::objects::kRepairedLemonRenderPlane : 0;
    const std::uint32_t lemon = classifier(2, 6, 4);

    expect(c1::objects::kStockLemonClassifier == lemon,
           "the lemon's classifier is 2 6 4");
    expect(c1::objects::kRepairedLemonRenderPlane == 500,
           "the repaired plane is the carrot's, 500");

    // A stock lemon, as the shipped world saves it: both planes 0.
    repaired(lemon, 0, 0, {lemon_plane, lemon_plane}, fixed,
             "stock lemon");
    // The classifier's event byte does not matter.
    repaired(classifier(2, 6, 4, 9), 0, 0, {lemon_plane, lemon_plane}, fixed,
             "stock lemon, event byte set");

    // A lemon held by the hand when the world was saved: it draws on the
    // hand's plane, and only the plane its drop restores is 0.
    repaired(lemon, 9999, 0, {9999, lemon_plane}, fixed, "held lemon");
    // The other way round.
    repaired(lemon, 0, 700, {lemon_plane, 700}, fixed,
             "lemon with a saved plane of its own");
    // A lemon with no entity yet: only the saved plane.
    repaired(lemon, -1, 0, {-1, lemon_plane}, fixed, "lemon without entity");

    // Planes other than 0 are left alone: a world saved with the row on,
    // a lemon a COB made on a plane of its own, and the boundary above 0.
    repaired(lemon, 500, 500, {500, 500}, false, "lemon already on 500");
    repaired(lemon, 1, 1, {1, 1}, false, "lemon on plane 1");
    repaired(lemon, 4500, 4500, {4500, 4500}, false, "lemon on plane 4500");

    // A second load finds nothing more to do.
    {
        auto object = make(lemon, 0, 0);
        repair_stock_lemon_render_plane(*object);
        expect(!repair_stock_lemon_render_plane(*object),
               "the repair is done once");
        const Planes after = planes(*object);
        expect(after.entity == lemon_plane && after.saved == lemon_plane,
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
        expect(!repair_stock_lemon_render_plane(other),
               "an object that is not a simple object");
    }

    if (g_failures != 0) {
        std::fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("stock object fixes: ok (row 97 %s)\n",
                fixed ? "fixed" : "native");
    return 0;
}
