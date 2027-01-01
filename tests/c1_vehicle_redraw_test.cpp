// What a moving vehicle draws anew (docs/original-bugs.md row 110).
//
// Vehicle::Tick @0042bd90 moves the passengers and all parts, but only part
// 0's old and new place, 32 pixels wider on every side, is drawn anew.  With
// the row on, everything that goes along is.  The native build
// (-DLC_NATIVE_MODE) checks the original's way.
#include "common/compat.hpp"
#include "creatures/skeleton.hpp"
#include "display/image.hpp"
#include "objects/simple_object.hpp"
#include "objects/vehicle.hpp"
#include "world/geometry.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

using namespace creatures1;
using objects::Object;
using world::WorldRect;

namespace {

// Pictures: the cabin, something low, something tall.
enum Picture : std::uint8_t { kCabin, kLow, kTall, kPictureCount };
constexpr int kCabinWidth = 100, kCabinHeight = 60;
constexpr int kLowHeight = 40, kTallHeight = 110;
constexpr int kThingWidth = 30;
constexpr int kFloor = 560;  // the cabin's lower edge
constexpr int kStep = 3;

class Host final : public objects::VehicleTickHost {
public:
    std::vector<Object*> registry;
    std::vector<WorldRect> drawn;

    bool draws(const WorldRect& bounds) const {
        // One drawn box holds all of `bounds`, on either side of the seam.
        for (const WorldRect& box : drawn) {
            for (const int shift : {-world::kWorldWidth, 0,
                                    world::kWorldWidth}) {
                if (bounds.min_x + shift >= box.min_x &&
                    bounds.max_x + shift <= box.max_x &&
                    bounds.min_y >= box.min_y && bounds.max_y <= box.max_y) {
                    return true;
                }
            }
        }
        return false;
    }

    // Drawing.
    void redraw_after_compound_object_move(
        objects::CompoundObject&, const WorldRect& old_bounds,
        const WorldRect& new_bounds) override {
        drawn.push_back(old_bounds);
        drawn.push_back(new_bounds);
    }
    void queue_compound_object_dirty_rect(objects::CompoundObject&,
                                          const WorldRect& bounds) override {
        drawn.push_back(bounds);
    }
    void redraw_image_sequence_change(objects::Entity&, const WorldRect&,
                                      const WorldRect&) override {}

    // The registry.
    void add_object(Object*) override {}
    std::size_t object_count() const override { return registry.size(); }
    Object* object_at(std::size_t index) const override {
        return registry[index];
    }
    void remove_object_at(std::size_t) override {}
    void report_invalid_index() const override {}
    bool contains(const Object&) const override { return false; }
    void insert(Object&) override {}
    void erase(Object&) override {}

    // The map, scripts and sound: not under test.
    int ground_height_at_x_block(std::size_t) const override { return 1100; }
    void clear_edit_object() override {}
    void find_nearest_room_bounds_at_point(int, int,
                                           WorldRect&) const override {}
    WorldRect vehicle_local_bounds(const Object&) const override { return {}; }
    int vehicle_primary_entity_x(const Object&) const override { return 0; }
    int vehicle_primary_entity_y(const Object&) const override { return 0; }
    Object* edit_object() const override { return nullptr; }
    int execute_script_for_classifier(Object&, Object*, std::uint32_t,
                                      bool) override {
        return 0;
    }
    world::ViewportBounds sound_viewport() const override { return {}; }
    bool sounds_muted() const override { return true; }
    sound::SoundManager& sound_manager() override {
        assert(false);
        return *static_cast<sound::SoundManager*>(nullptr);
    }
    bool debug_console_available() const override { return false; }
    void log_sound_event(LogEvent, sound::SoundId, int) override {}
};

struct Scene {
    display::Gallery gallery;
    Host host;
    objects::Vehicle vehicle;
    int x;

    explicit Scene(int cabin_x) : x(cabin_x) {
        gallery.image_count = kPictureCount;
        gallery.images = std::make_unique<display::Image[]>(kPictureCount);
        gallery.images[kCabin].configure(&gallery, kCabinWidth, kCabinHeight,
                                         0);
        gallery.images[kLow].configure(&gallery, kThingWidth, kLowHeight, 0);
        gallery.images[kTall].configure(&gallery, kThingWidth, kTallHeight, 0);
        add_part(kCabin, 0, kCabinHeight);
        vehicle.position_x_8_8 = x << 8;
        vehicle.position_y_8_8 = (kFloor - kCabinHeight) << 8;
        vehicle.velocity_x_8_8 = kStep << 8;
        host.registry.push_back(&vehicle);
    }
    std::unique_ptr<objects::Entity> picture(Picture which, int dx,
                                             int height) {
        auto entity = std::make_unique<objects::Entity>();
        entity->set_gallery(&gallery);
        entity->set_image_index(which);
        entity->move_to((x + dx) % world::kWorldWidth, kFloor - height);
        return entity;
    }
    void add_part(Picture which, int dx, int height) {
        vehicle.install_part(static_cast<std::size_t>(vehicle.part_count()),
                             picture(which, dx, height), dx,
                             kCabinHeight - height);
    }
    std::unique_ptr<objects::SimpleObject> thing(Picture which, int height,
                                                 bool aboard) {
        auto object = std::make_unique<objects::SimpleObject>();
        object->set_entity(picture(which, 20, height));
        if (aboard) {
            object->set_bounds_reference_object(&vehicle);
        }
        host.registry.push_back(object.get());
        return object;
    }
    // One tick; whether the place `object` had and the one it has now are
    // both drawn anew.
    bool redraws(const Object& object) {
        WorldRect before{}, after{};
        object.get_bounds(&before);
        host.drawn.clear();
        vehicle.tick(host);
        object.get_bounds(&after);
        assert(after.min_x ==
               (before.min_x + kStep) % world::kWorldWidth);
        return host.draws(before) && host.draws(after);
    }
};

constexpr int kPlaces[] = {1000, world::kWorldWidth - 60,
                           world::kWorldWidth - kStep, 0};

void test_things_aboard() {
    for (const int x : kPlaces) {
        // Low enough for the vehicle's own box: drawn in the original too.
        Scene low(x);
        const auto pot = low.thing(kLow, kLowHeight, true);
        assert(low.redraws(*pot));

        Scene high(x);
        const auto tree = high.thing(kTall, kTallHeight, true);
        assert(high.redraws(*tree) == LC_FIX(110));
        assert(high.redraws(*tree) == LC_FIX(110));
    }
}

WorldRect head_bounds(const creatures::LimbPart& head) {
    return {head.world_x(), head.world_y(), head.world_x() + kThingWidth,
            head.world_y() + kTallHeight};
}

void test_creature_aboard() {
    Scene scene(1000);
    creatures::Skeleton norn;
    norn.sprite_bounds = {1020, kFloor - kTallHeight, 1060, kFloor};
    norn.set_bounds_reference_object(&scene.vehicle);
    scene.host.registry.push_back(&norn);
    assert(scene.redraws(norn) == LC_FIX(110));
}

// The norn shows a face that is wider than its bounds (rows 118 and 121).
void test_wide_face_aboard() {
    Scene scene(1000);
    creatures::Skeleton norn;
    creatures::LimbPart head;
    head.set_gallery(&scene.gallery);
    head.set_image_index(kTall);
    head.set_world_x(1050);
    head.set_world_y(kFloor - kTallHeight);
    norn.limb_chain_heads[0] = &head;
    norn.sprite_bounds = {1020, kFloor - kTallHeight, 1060, kFloor};
    norn.set_bounds_reference_object(&scene.vehicle);
    scene.host.registry.push_back(&norn);

    const WorldRect old_face = head_bounds(head);
    scene.vehicle.tick(scene.host);
    const WorldRect new_face = head_bounds(head);
    assert(new_face.min_x == old_face.min_x + kStep);
    assert((scene.host.draws(old_face) && scene.host.draws(new_face)) ==
           (LC_FIX(110) && (LC_FIX(118) || LC_FIX(121))));
    norn.limb_chain_heads.fill(nullptr);
}

void test_high_part() {
    for (const int x : kPlaces) {
        Scene scene(x);
        scene.add_part(kTall, 10, kTallHeight);
        WorldRect before{}, after{};
        scene.vehicle.part(1).entity->get_current_image_bounds(before);
        scene.vehicle.tick(scene.host);
        scene.vehicle.part(1).entity->get_current_image_bounds(after);
        assert((scene.host.draws(before) && scene.host.draws(after)) ==
               LC_FIX(110));
    }
}

// Nothing more than needed: what is not aboard is not drawn, and a standing
// vehicle draws nothing.
void test_nothing_else() {
    Scene scene(1000);
    const auto bystander = scene.thing(kTall, kTallHeight, false);
    scene.vehicle.tick(scene.host);
    assert(scene.host.drawn.size() == 2);
    WorldRect bounds{};
    bystander->get_bounds(&bounds);
    assert(bounds.min_x == 1020 && !scene.host.draws(bounds));

    const auto tree = scene.thing(kTall, kTallHeight, true);
    scene.vehicle.velocity_x_8_8 = 0;
    scene.host.drawn.clear();
    scene.vehicle.tick(scene.host);
    assert(scene.host.drawn.empty());

    // Less than a pixel: no move, nothing drawn.
    scene.vehicle.velocity_x_8_8 = 0x40;
    scene.vehicle.tick(scene.host);
    assert(scene.host.drawn.empty());
}

}  // namespace

int main() {
    test_things_aboard();
    test_creature_aboard();
    test_wide_face_aboard();
    test_high_part();
    test_nothing_else();
    std::cout << "vehicle redraw: PASS\n";
}
