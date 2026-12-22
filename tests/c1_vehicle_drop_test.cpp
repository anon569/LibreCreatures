// A vehicle's let-out event for a creature that something else has taken off
// it since (docs/original-bugs.md row 109).
//
// The hand's pickup and the vehicle's `dpas` both only queue an event.  When
// the pickup comes first, Creature::HandleDropEvent @00409ae0 stands the
// creature on the floor although the hand has it, and the hand freezes.  The
// native build (-DLC_NATIVE_MODE) checks the original's way.
#include "common/compat.hpp"
#include "creatures/body.hpp"
#include "creatures/creature.hpp"
#include "display/image.hpp"
#include "objects/events.hpp"
#include "objects/object.hpp"
#include "world/geometry.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <memory>
#include <set>
#include <vector>

using namespace creatures1;
using objects::Object;
using objects::ObjectEventId;
using BoundsMode = Object::BoundsMode;

namespace {

constexpr int kOwnPlane = 1700;
constexpr int kVehiclePlane = 605;
constexpr int kHeldPlane = 9000;
constexpr world::WorldRect kRoom{0, 100, 2000, 500};
constexpr world::WorldRect kCabin{300, 200, 420, 350};

bool same(const world::WorldRect& a, const world::WorldRect& b) {
    return a.min_x == b.min_x && a.min_y == b.min_y && a.max_x == b.max_x &&
           a.max_y == b.max_y;
}

// The world around one creature.  Both the pickup and the drop use it.
class World final : public creatures::CreaturePickupHost,
                    public creatures::CreatureDropHost,
                    public objects::ObjectRenderableSetHost,
                    public objects::ObjectMovementBoundsHost,
                    public objects::ObjectSoundPlaybackHost {
public:
    Object* hand = nullptr;
    std::vector<objects::QueuedObjectEvent> queue;
    std::set<const Object*> unbounded;
    int scripts = 0;
    int dirty = 0;

    objects::ObjectRenderableSetHost& renderables() override { return *this; }
    objects::ObjectMovementBoundsHost& movement_bounds_host() override {
        return *this;
    }
    objects::ObjectSoundPlaybackHost& sound_host() override { return *this; }
    Object* pointer_tool() const override { return hand; }
    bool pointer_pickup_is_privileged(const Object&) const override {
        return true;
    }
    int vehicle_attachment_render_plane(const Object&) const override {
        return kVehiclePlane;
    }
    void select_creature(creatures::Creature&) override {}
    Object* find_topmost_vehicle_overlap(
        creatures::Creature&) const override {
        return nullptr;
    }
    void queue_dirty_world_rect(const world::WorldRect&) override { ++dirty; }
    Object& object_for_creature(
        creatures::Creature& creature) const override {
        return creature.skeleton();
    }
    void queue_immediate_event(Object& source, Object& target,
                               ObjectEventId id, std::uint32_t) override {
        objects::QueuedObjectEvent event;
        event.source = &source;
        event.target = &target;
        event.event_id = id;
        queue.push_back(event);
    }
    void dispatch_script_event(creatures::Creature&, Object*, std::uint32_t,
                               std::uint32_t) override {
        ++scripts;
    }
    bool read_view_input_and_clear_pending_flag(
        creatures::UnboundedWorldPositionInput&) override {
        return false;
    }
    void move_to_and_redraw(Object&, int, int) override {}
    void update_pointer_tool_unbounded_position_and_redraw() override {}

    bool contains(const Object& object) const override {
        return unbounded.count(&object) != 0;
    }
    void insert(Object& object) override { unbounded.insert(&object); }
    void erase(Object& object) override { unbounded.erase(&object); }

    void clear_edit_object() override {}
    void find_nearest_room_bounds_at_point(
        int, int, world::WorldRect& out) const override {
        out = kRoom;
    }
    world::WorldRect vehicle_local_bounds(const Object&) const override {
        return kCabin;
    }
    int vehicle_primary_entity_x(const Object&) const override { return 0; }
    int vehicle_primary_entity_y(const Object&) const override { return 0; }
    Object* edit_object() const override { return nullptr; }

    world::ViewportBounds sound_viewport() const override { return {}; }
    bool sounds_muted() const override { return true; }
    sound::SoundManager& sound_manager() override {
        assert(false);
        return *static_cast<sound::SoundManager*>(nullptr);
    }
    bool debug_console_available() const override { return false; }
    void log_sound_event(LogEvent, sound::SoundId, int) override {}
};

// One creature with a one-picture body, the hand and two vehicles.
struct Scene {
    display::Gallery gallery;
    World world;
    creatures::Creature creature;
    Object hand, lift, boat;

    Scene() {
        gallery.image_count = 1;
        gallery.images = std::make_unique<display::Image[]>(1);
        gallery.images[0].configure(&gallery, 40, 60, 0);
        creatures::Skeleton& skeleton = creature.skeleton();
        skeleton.normal_render_plane = kOwnPlane;
        skeleton.body = creatures::create_body();
        skeleton.body->set_gallery(&gallery);
        skeleton.body->set_render_plane(kOwnPlane);
        skeleton.set_bounds_flags_for_script(0x40);
        skeleton.down_foot_x = 350;
        skeleton.down_foot_y = 500;
        for (Object* vehicle : {&lift, &boat}) {
            vehicle->set_bounds_flags_for_script(Object::kIsVehicle);
        }
        world.hand = &hand;
    }

    objects::QueuedObjectEvent from(Object& source) {
        objects::QueuedObjectEvent event;
        event.source = &source;
        event.target = &creature.skeleton();
        return event;
    }
    void picked_up_by(Object& source) {
        creature.handle_pickup_event(from(source), world);
    }
    void let_go_by(Object& source) {
        world.dirty = 0;
        creature.handle_drop_event(from(source), world);
    }
    bool stands_on_the_floor() {
        const creatures::Skeleton& skeleton = creature.skeleton();
        return !skeleton.uses_unbounded_world_position() &&
               skeleton.bounds_reference_object() == nullptr &&
               skeleton.render_plane() == kOwnPlane &&
               skeleton.down_foot_y == kRoom.max_y &&
               same(skeleton.movement_bounds(), kRoom);
    }
    bool rides(const Object& vehicle) {
        const creatures::Skeleton& skeleton = creature.skeleton();
        return !skeleton.uses_unbounded_world_position() &&
               skeleton.bounds_reference_object() == &vehicle &&
               skeleton.render_plane() == kVehiclePlane;
    }
    bool hangs_from_the_hand() {
        const creatures::Skeleton& skeleton = creature.skeleton();
        return skeleton.uses_unbounded_world_position() &&
               skeleton.bounds_reference_object() == nullptr &&
               skeleton.render_plane() > kHeldPlane &&
               world.contains(skeleton);
    }
};

// The ordinary stop: who is aboard is let out, with the row on or off.
void test_passenger_is_let_out() {
    Scene scene;
    scene.picked_up_by(scene.lift);
    assert(scene.rides(scene.lift));
    scene.let_go_by(scene.lift);
    assert(scene.stands_on_the_floor());
    assert(scene.world.dirty == 1);
    // `dpas` twice before the first is handled: nothing more happens.
    scene.let_go_by(scene.lift);
    assert(scene.stands_on_the_floor());
}

// Lifted off in the tick of the `dpas`: the hand keeps the creature.
void test_hand_keeps_the_creature() {
    Scene scene;
    scene.picked_up_by(scene.lift);
    scene.picked_up_by(scene.hand);
    assert(scene.hangs_from_the_hand());
    // The event that hides the hand is on its way.
    assert(scene.world.queue.size() == 1);
    assert(scene.world.queue[0].source == &scene.creature.skeleton());
    assert(scene.world.queue[0].target == &scene.hand);
    assert(scene.world.queue[0].event_id == ObjectEventId::event_5);

    scene.let_go_by(scene.lift);
    if (LC_FIX(109)) {
        assert(scene.hangs_from_the_hand());
        assert(scene.world.dirty == 0);
        // The hand can put it down, and shows itself again when it does.
        scene.let_go_by(scene.hand);
        assert(scene.stands_on_the_floor());
        assert(scene.world.queue.size() == 2);
        assert(scene.world.queue[1].source == &scene.hand);
        assert(scene.world.queue[1].target == &scene.hand);
        assert(scene.world.queue[1].event_id == ObjectEventId::event_4);
    } else {
        // The original: on the floor, and nothing tells the hand.
        assert(scene.stands_on_the_floor());
        assert(scene.world.queue.size() == 1);
    }
}

// The other order: let out first, then picked up.
void test_picked_up_after_the_stop() {
    Scene scene;
    scene.picked_up_by(scene.lift);
    scene.let_go_by(scene.lift);
    scene.picked_up_by(scene.hand);
    assert(scene.hangs_from_the_hand());
}

// Another vehicle took the creature since.
void test_other_vehicle_keeps_its_passenger() {
    Scene scene;
    scene.picked_up_by(scene.lift);
    scene.picked_up_by(scene.boat);
    assert(scene.rides(scene.boat));
    scene.let_go_by(scene.lift);
    assert(LC_FIX(109) ? scene.rides(scene.boat)
                       : scene.stands_on_the_floor());
    scene.let_go_by(scene.boat);
    assert(scene.stands_on_the_floor());
}

}  // namespace

int main() {
    test_passenger_is_let_out();
    test_hand_keeps_the_creature();
    test_picked_up_after_the_stop();
    test_other_vehicle_keeps_its_passenger();
    std::cout << "vehicle drop: PASS\n";
}
