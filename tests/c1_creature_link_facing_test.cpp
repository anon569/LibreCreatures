// Which side a creature faces when its pose says "towards the motion link"
// ('?') or "away from it" ('!'), and the link is at the creature's own place
// (docs/original-bugs.md row 131).
//
// Creature::AdvancePoseAnimation @0043bb20 compares the link's aim point
// with the standing foot every tick, with no dead zone.  For a link in the
// creature's own hand, under its foot or standing on its spot the answer
// changes with the turn it starts, so the creature turns round and round
// and a script that waits for the pose does not end.  In a lift or a vehicle
// the cabin holds the creature by its outline and moves the standing foot
// under it, so there the same happens for a link anywhere between the two
// places of the foot.  The native build (-DLC_NATIVE_MODE) checks the
// original's way; the runtime build (-DLC_COMPAT_RUNTIME) checks both.
#include "creature_pose_scene.hpp"

#include "common/compat.hpp"
#include "creatures/body.hpp"
#include "display/image.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

using namespace creatures1;
using namespace pose_scene;

namespace {

constexpr int kFoot = 1000;
// Standing, the head level: facing east and facing west.
constexpr const char* kStandsEast = "212212212011200";
constexpr const char* kStandsWest = "312212212011200";
// The stock stand (pose 12) faces the link and looks at it; the same pose
// facing away from it; the lean back of the sneeze and the cough (pose 71).
constexpr const char* kFaceLink = "??22122120112XX";
constexpr const char* kFaceAway = "!122122120112XX";
constexpr const char* kLeanBack = "?332222221100XX";

struct Scene {
    World world;
    creatures::Creature creature;
    objects::Object thing;

    explicit Scene(const char* stands = kStandsEast) {
        place(creature, world, stands, kFoot);
    }
    creatures::Skeleton& skeleton() { return creature.skeleton(); }
    // The motion link, with its aim point `offset` pixels east of the foot.
    void aim_at(objects::Object& link, int offset) {
        skeleton().motion_link = &link;
        skeleton().motion_target_x = kFoot + offset;
    }
    void pose(const char* target) { skeleton().set_target_pose_string(target); }
    // The side the creature faces three ticks, one whole turn, later.
    char faces_after_a_turn() {
        steps(creature, world, 3);
        return facing_of(creature);
    }
};

// A turn takes three ticks: the head to the camera, the body to the camera,
// the other side.  A link whose plane is behind the creature's is turned to
// through the back view.  With the row on or off.
void test_far_link_is_turned_to() {
    {
        Scene scene;
        scene.aim_at(scene.thing, -100);
        scene.pose(kFaceLink);
        check(steps(scene.creature, scene.world, 3) == "24 14 31",
              "a link far to the west is turned to through the front view");
        check(step(scene.creature, scene.world)[0] == '3', "and faced");
    }
    {
        Scene scene;
        scene.world.planes[&scene.thing] = -1;
        scene.aim_at(scene.thing, -100);
        scene.pose(kFaceLink);
        check(steps(scene.creature, scene.world, 3) == "25 05 31",
              "a link behind the creature's plane: through the back view");
    }
    {
        Scene scene(kStandsWest);
        scene.aim_at(scene.thing, 100);
        scene.pose(kFaceLink);
        check(steps(scene.creature, scene.world, 3) == "34 14 21",
              "a link far to the east is turned to");
    }
    {
        Scene scene;
        scene.aim_at(scene.thing, 100);
        scene.pose(kFaceAway);
        check(steps(scene.creature, scene.world, 3) == "24 14 31",
              "a link far to the east is turned away from");
    }
    {
        // Only a pose that faces the link takes the back view.
        Scene scene;
        scene.world.planes[&scene.thing] = -1;
        scene.aim_at(scene.thing, 100);
        scene.pose(kFaceAway);
        check(steps(scene.creature, scene.world, 3) == "24 14 31",
              "and through the front view whatever the link's plane");
    }
    {
        Scene scene;
        scene.pose(kFaceLink);
        check(steps(scene.creature, scene.world, 3) == "21 21 21",
              "no link: the facing is kept, the head level");
    }
}

// Less than 16 pixels from the standing foot the link has no side: just
// inside, on and just outside that distance, on both sides, for both
// selectors.  Native turns on the sign alone ('?' takes the foot's own
// column as east, '!' as a place to turn west from).
void test_dead_zone(bool fixed) {
    struct Case {
        const char* stands;
        const char* pose;
        int offset;
        char native;
        char fix;
    };
    const Case cases[] = {
        {kStandsEast, kFaceLink, -17, '3', '3'},
        {kStandsEast, kFaceLink, -16, '3', '3'},
        {kStandsEast, kFaceLink, -15, '3', '2'},
        {kStandsEast, kFaceLink, -1, '3', '2'},
        {kStandsEast, kFaceLink, 0, '2', '2'},
        {kStandsEast, kFaceLink, 15, '2', '2'},
        {kStandsEast, kFaceLink, 100, '2', '2'},
        {kStandsWest, kFaceLink, 17, '2', '2'},
        {kStandsWest, kFaceLink, 16, '2', '2'},
        {kStandsWest, kFaceLink, 15, '2', '3'},
        {kStandsWest, kFaceLink, 0, '2', '3'},
        {kStandsWest, kFaceLink, -1, '3', '3'},
        {kStandsWest, kFaceLink, -15, '3', '3'},
        {kStandsEast, kFaceAway, 17, '3', '3'},
        {kStandsEast, kFaceAway, 16, '3', '3'},
        {kStandsEast, kFaceAway, 15, '3', '2'},
        {kStandsEast, kFaceAway, 0, '3', '2'},
        {kStandsEast, kFaceAway, -1, '2', '2'},
        {kStandsEast, kFaceAway, -15, '2', '2'},
        {kStandsWest, kFaceAway, -17, '2', '2'},
        {kStandsWest, kFaceAway, -16, '2', '2'},
        {kStandsWest, kFaceAway, -15, '2', '3'},
        {kStandsWest, kFaceAway, -1, '2', '3'},
        {kStandsWest, kFaceAway, 0, '3', '3'},
        {kStandsWest, kFaceAway, 15, '3', '3'},
    };
    for (const Case& c : cases) {
        Scene scene(c.stands);
        scene.aim_at(scene.thing, c.offset);
        scene.pose(c.pose);
        check(scene.faces_after_a_turn() == (fixed ? c.fix : c.native),
              std::string("dead zone: stands ") + c.stands[0] + ", pose " +
                  c.pose[0] + ", link at " + std::to_string(c.offset));
    }

    // The head goes on looking at the link: within 16 pixels of the aim
    // point that is to the camera, as in native.
    Scene scene;
    scene.aim_at(scene.thing, -10);
    scene.pose(kFaceLink);
    check(steps(scene.creature, scene.world, 3) ==
              (fixed ? "24 24 24" : "24 14 31"),
          "a link at the foot is looked at, not turned to");
}

// A link the creature carries is in its own hand wherever its aim point is.
// One that something else carries, or that carries the creature, is a link
// like any other.
void test_carried_link(bool fixed) {
    {
        Scene scene;
        scene.thing.set_bounds_reference_object(&scene.skeleton());
        scene.aim_at(scene.thing, -40);
        scene.pose(kFaceLink);
        check(scene.faces_after_a_turn() == (fixed ? '2' : '3'),
              "the thing in its own hand, behind the foot");
    }
    {
        Scene scene;
        scene.thing.set_bounds_reference_object(&scene.skeleton());
        scene.aim_at(scene.thing, 40);
        scene.pose(kFaceAway);
        check(scene.faces_after_a_turn() == (fixed ? '2' : '3'),
              "is not turned away from either");
    }
    {
        Scene scene;
        objects::Object hand;
        scene.thing.set_bounds_reference_object(&hand);
        scene.aim_at(scene.thing, -40);
        scene.pose(kFaceLink);
        check(scene.faces_after_a_turn() == '3',
              "a thing something else carries is turned to");
    }
    {
        Scene scene;
        scene.skeleton().set_bounds_reference_object(&scene.thing);
        scene.aim_at(scene.thing, -40);
        scene.pose(kFaceLink);
        check(scene.faces_after_a_turn() == '3',
              "the vehicle the creature rides is turned to");
    }
}

// Another creature is aimed at by its head, which leans over to the side it
// faces.  Its place is its standing foot.
void test_creature_link(bool fixed) {
    struct Case {
        int foot;  // the other's standing foot, pixels east of this one's
        int head;  // its aim point
        char native;
        char fix;
    };
    const Case cases[] = {
        // The head on one side of this creature's foot, the foot on the
        // other.
        {40, -5, '3', '2'},
        {-40, 5, '2', '3'},
        // On the same spot: just inside, on and just outside 16 pixels.
        {-15, -30, '3', '2'},
        {-16, -30, '3', '3'},
        {-17, -30, '3', '3'},
        {15, -5, '3', '2'},
        {0, -12, '3', '2'},
        // Apart: both ways agree.
        {-100, -88, '3', '3'},
        {100, 88, '2', '2'},
    };
    for (const Case& c : cases) {
        Scene scene;
        creatures::Creature other;
        place(other, scene.world, kStandsWest, kFoot + c.foot);
        scene.aim_at(other.skeleton(), c.head);
        scene.pose(kFaceLink);
        check(scene.faces_after_a_turn() == (fixed ? c.fix : c.native),
              "another creature with its foot at " + std::to_string(c.foot) +
                  " and its head at " + std::to_string(c.head));
    }

    // A creature that is its own link is at its own place.
    Scene scene;
    scene.aim_at(scene.skeleton(), -30);
    scene.pose(kFaceLink);
    check(scene.faces_after_a_turn() == (fixed ? '2' : '3'),
          "the creature itself");
}

// In the front or back view there is no side to keep: the creature goes to
// the side its link's place is on, as in native, and stays there.
void test_from_the_front_view(bool fixed) {
    {
        Scene scene("142212212011200");
        scene.thing.set_bounds_reference_object(&scene.skeleton());
        scene.aim_at(scene.thing, -5);
        scene.pose(kFaceLink);
        check(step(scene.creature, scene.world) == "31",
              "front view, the thing in its hand to the west: west");
        // Facing west the hand, and the thing in it, is on the east side.
        scene.aim_at(scene.thing, 35);
        check(steps(scene.creature, scene.world, 3)[6] == (fixed ? '3' : '2'),
              "and it stays there");
    }
    {
        Scene scene("052212212011200");
        creatures::Creature other;
        place(other, scene.world, kStandsWest, kFoot + 20);
        scene.aim_at(other.skeleton(), -5);
        scene.pose(kFaceLink);
        check(step(scene.creature, scene.world) == (fixed ? "21" : "31"),
              "back view, another creature: the side of its standing foot");
    }

    // A link at the creature's own place is no exception, with the row on
    // or off: the place keeps a creature that faces a side from beginning a
    // turn, and this one faces none.  The link just west of the foot, at it
    // and just east of it, for both selectors.
    struct Case {
        const char* pose;
        int offset;
        char side;
    };
    const Case cases[] = {
        {kFaceLink, -5, '3'}, {kFaceLink, 0, '2'}, {kFaceLink, 5, '2'},
        {kFaceAway, -5, '2'}, {kFaceAway, 0, '3'}, {kFaceAway, 5, '3'},
    };
    for (const Case& c : cases) {
        Scene scene("142212212011200");
        scene.aim_at(scene.thing, c.offset);
        scene.pose(c.pose);
        check(step(scene.creature, scene.world)[0] == c.side,
              std::string("front view, pose ") + c.pose[0] + ", link at " +
                  std::to_string(c.offset));
    }
}

// The sneeze and the cough wait until the creature has leant back (pose
// 71).  Leaning back takes the hand behind the standing foot, on whichever
// side the creature faces; in the front or back view it is at the foot.  A
// creature that sneezes with its link in that hand turns to it, finds it
// behind again and never gets its head up.
void test_sneeze_with_the_link_in_hand(bool fixed) {
    Scene scene;
    scene.thing.set_bounds_reference_object(&scene.skeleton());
    scene.pose(kLeanBack);
    int turns = 0;
    int reached_at = 0;
    for (int tick = 1; tick <= 300 && reached_at == 0; ++tick) {
        const char facing = facing_of(scene.creature);
        scene.aim_at(scene.thing,
                     facing == '2' ? -35 : facing == '3' ? 35 : 5);
        step(scene.creature, scene.world);
        if (facing_of(scene.creature) != facing) {
            ++turns;
        }
        if (scene.skeleton().is_pose_at_target()) {
            reached_at = tick;
        }
    }
    if (fixed) {
        check(reached_at == 2 && turns == 0,
              "the sneeze's pose is reached in two ticks, without a turn");
    } else {
        check(reached_at == 0 && turns == 200,
              "native: the sneeze's pose is never reached");
    }
}

// A turn that has begun for the link's side goes on to it though the link
// has come to the creature's own place meanwhile, as it does in native: the
// place only keeps a turn from beginning.  A link that changes sides, or
// that the creature has taken into its hand, calls the turn off.
void test_turn_that_has_begun(bool fixed) {
    {
        Scene scene;
        scene.aim_at(scene.thing, -100);
        scene.pose(kFaceLink);
        check(step(scene.creature, scene.world) == "24", "the turn begins");
        scene.aim_at(scene.thing, -10);
        check(steps(scene.creature, scene.world, 2) == "14 31",
              "and goes on while the link stays on its side");
        check(steps(scene.creature, scene.world, 3)[6] == '3',
              "where the creature then stays");
    }
    {
        Scene scene;
        scene.aim_at(scene.thing, -100);
        scene.pose(kLeanBack);
        step(scene.creature, scene.world);
        scene.aim_at(scene.thing, 10);
        check(steps(scene.creature, scene.world, 3) == "21 22 23",
              "a link that comes round to the front calls the turn off");
    }
    {
        Scene scene;
        scene.aim_at(scene.thing, -100);
        scene.pose(kLeanBack);
        step(scene.creature, scene.world);
        scene.thing.set_bounds_reference_object(&scene.skeleton());
        scene.aim_at(scene.thing, -35);
        check(steps(scene.creature, scene.world, 3) ==
                  (fixed ? "21 22 23" : "14 31 32"),
              "and so does taking the link into the hand");
    }
}

// A body of one picture for each of its ten views and no limbs.  The picture
// is 90 pixels wide and the standing foot 20 pixels behind its front edge:
// 25 pixels before its middle, about where a grendel's is with its tail
// behind it.
constexpr int kBodyWidth = 90;
constexpr int kBodyHeight = 60;
constexpr int kFootBehindFront = 20;
constexpr int kFootBeforeMiddle = kBodyWidth / 2 - kFootBehindFront;
constexpr int kFloor = 500;
// More changes of the facing than this in 60 ticks: the creature keeps
// turning.  A turn changes the facing twice.
constexpr int kKeepsTurning = 10;

// The creature is aboard a vehicle.  A cabin is not given here: it would
// push a creature without a body, which has no outline, about.
void rides(creatures::Creature& who) {
    creatures::Skeleton& skeleton = who.skeleton();
    skeleton.set_packed_bounds_state_for_script(
        (skeleton.packed_bounds_state_for_script() & ~0xffu) |
        static_cast<std::uint32_t>(objects::Object::BoundsMode::vehicle_local));
}

struct Pictures {
    display::Gallery gallery;

    Pictures() {
        gallery.image_count = creatures::kAttachmentViewCount;
        gallery.images =
            std::make_unique<display::Image[]>(gallery.image_count);
        for (std::uint32_t view = 0; view < gallery.image_count; ++view) {
            gallery.images[view].configure(&gallery, kBodyWidth, kBodyHeight,
                                           0);
        }
    }
};

struct BodyScene {
    Pictures pictures;
    World world;
    creatures::Creature creature;
    creatures::Creature other;
    objects::Object thing;

    BodyScene() {
        give_body(creature);
        give_body(other);
    }
    creatures::Skeleton& skeleton() { return creature.skeleton(); }

    // Views 0 to 3 show the creature from the east side, 4 to 7 from the
    // west side, 8 and 9 from the front and the back.
    void give_body(creatures::Creature& to) {
        creatures::Skeleton& skeleton = to.skeleton();
        skeleton.body = creatures::create_body();
        skeleton.body->set_gallery(&pictures.gallery);
        auto& table = skeleton.body->attachment_table;
        for (const creatures::BodyLimbChain leg :
             {creatures::BodyLimbChain::left_leg,
              creatures::BodyLimbChain::right_leg}) {
            const auto chain = static_cast<std::size_t>(leg);
            for (std::size_t view = 0; view < creatures::kAttachmentViewCount;
                 ++view) {
                table.join_x[chain][view] = static_cast<std::uint8_t>(
                    view < 4   ? kBodyWidth - kFootBehindFront
                    : view < 8 ? kFootBehindFront
                               : kBodyWidth / 2);
                table.join_y[chain][view] = kBodyHeight;
            }
        }
        skeleton.down_foot_y = kFloor;
    }
    // On the floor of a room from `left` to `right`.
    static void on_the_ground(creatures::Creature& who, int left, int right) {
        who.skeleton().set_movement_bounds({left, kFloor - 200, right, kFloor});
    }
    // Aboard a vehicle whose cabin reaches from `left` to `right`.
    static void aboard(creatures::Creature& who, int left, int right) {
        rides(who);
        on_the_ground(who, left, right);
    }
    void stand(creatures::Creature& who, const char* stands, int foot_x) {
        place(who, world, stands, foot_x);
    }
    // The motion link with its aim point at `x`.
    void aim_at(objects::Object& link, int x) {
        skeleton().motion_link = &link;
        skeleton().motion_target_x = x;
    }
    void pose(const char* target) { skeleton().set_target_pose_string(target); }
    int middle() {
        return (skeleton().sprite_bounds.min_x +
                skeleton().sprite_bounds.max_x) / 2;
    }
    // How often the facing changes in 60 ticks.
    int facing_changes() {
        int changes = 0;
        for (int tick = 0; tick < 60; ++tick) {
            const char before = facing_of(creature);
            step(creature, world);
            if (facing_of(creature) != before) {
                ++changes;
            }
        }
        return changes;
    }
};

bool as_expected(int changes, int expected) {
    return expected > kKeepsTurning ? changes > kKeepsTurning
                                    : changes == expected;
}

// A cabin 60 pixels wide holds a creature of 90 by the middle of its
// outline: the standing foot is 25 pixels east of the cabin's middle when
// the creature faces east and 25 west of it when it faces west, and at the
// middle in the front view.  Native goes by the foot, so a link between the
// two places of the foot is behind the creature whichever way it faces, and
// is gone to the other side again when the creature has turned half round.
// With the row on the creature's place is the middle of its outline, and
// a link from its foot to that middle, or less than 16 pixels beyond either,
// has no side.
void test_rider_in_a_narrow_cabin(bool fixed) {
    constexpr int kMiddle = 1000;
    constexpr int kOn = kKeepsTurning + 1;
    struct Case {
        const char* stands;
        const char* pose;
        int offset;  // the link, pixels east of the cabin's middle
        int native;  // changes of the facing in 60 ticks; kOn: no end
        int fix;
    };
    const Case cases[] = {
        // Facing east the place reaches from 16 west of the middle to 16
        // east of the foot.
        {kStandsEast, kFaceLink, -100, 2, 2},
        {kStandsEast, kFaceLink, -26, 2, 2},
        {kStandsEast, kFaceLink, -25, kOn, 2},
        {kStandsEast, kFaceLink, -17, kOn, 2},
        {kStandsEast, kFaceLink, -16, kOn, 2},
        {kStandsEast, kFaceLink, -15, kOn, 0},
        {kStandsEast, kFaceLink, 0, kOn, 0},
        {kStandsEast, kFaceLink, 24, kOn, 0},
        {kStandsEast, kFaceLink, 25, 0, 0},
        {kStandsEast, kFaceAway, 41, 2, 2},
        {kStandsEast, kFaceAway, 40, 2, 0},
        {kStandsEast, kFaceAway, 25, 2, 0},
        {kStandsEast, kFaceAway, 24, 0, 0},
        // Facing west, from 16 west of the foot to 16 east of the middle.
        {kStandsWest, kFaceLink, 100, 2, 2},
        {kStandsWest, kFaceLink, 25, 2, 2},
        {kStandsWest, kFaceLink, 24, kOn, 2},
        {kStandsWest, kFaceLink, 17, kOn, 2},
        {kStandsWest, kFaceLink, 16, kOn, 2},
        {kStandsWest, kFaceLink, 15, kOn, 0},
        {kStandsWest, kFaceLink, 0, kOn, 0},
        {kStandsWest, kFaceLink, -25, kOn, 0},
        {kStandsWest, kFaceLink, -26, 0, 0},
        {kStandsWest, kFaceAway, -41, 2, 2},
        {kStandsWest, kFaceAway, -40, 2, 0},
        {kStandsWest, kFaceAway, -26, 2, 0},
        {kStandsWest, kFaceAway, -25, 0, 0},
    };
    for (const Case& c : cases) {
        BodyScene scene;
        BodyScene::aboard(scene.creature, kMiddle - 30, kMiddle + 30);
        scene.stand(scene.creature, c.stands, kMiddle);
        const bool east = c.stands[0] == '2';
        check(scene.middle() == kMiddle &&
                  scene.skeleton().down_foot_x ==
                      kMiddle + (east ? kFootBeforeMiddle : -kFootBeforeMiddle),
              "the cabin holds the creature by the middle of its outline");
        scene.aim_at(scene.thing, kMiddle + c.offset);
        scene.pose(c.pose);
        const int changes = scene.facing_changes();
        check(as_expected(changes, fixed ? c.fix : c.native),
              std::string("narrow cabin: stands ") + c.stands[0] + ", pose " +
                  c.pose[0] + ", link at " + std::to_string(c.offset) + ": " +
                  std::to_string(changes) + " changes of the facing");
    }
}

// In a cabin with room to spare the creature turns on its standing foot as
// it does on the ground, and the middle of its outline swings 50 pixels
// forward with a turn.  Were the middle alone its place, a link 5 pixels
// behind the foot would be turned away from, found behind the new middle and
// turned away from again; the place is the whole stretch between the two.
// The same creature on the ground has its place at its foot.
void test_rider_with_room_to_turn(bool fixed) {
    constexpr int kFootX = 1000;
    struct Case {
        bool rides;
        const char* pose;
        int offset;  // the link, pixels east of the standing foot
        int native;
        int fix;
    };
    const Case cases[] = {
        {true, kFaceAway, -5, 0, 0},
        {true, kFaceAway, 0, 2, 0},
        {true, kFaceAway, 15, 2, 0},
        {true, kFaceAway, 16, 2, 2},
        // The middle is 25 pixels behind the foot.
        {true, kFaceLink, -40, 2, 0},
        {true, kFaceLink, -41, 2, 2},
        {false, kFaceLink, -15, 2, 0},
        {false, kFaceLink, -16, 2, 2},
        {false, kFaceLink, -40, 2, 2},
        {false, kFaceAway, 15, 2, 0},
        {false, kFaceAway, 16, 2, 2},
    };
    for (const Case& c : cases) {
        BodyScene scene;
        if (c.rides) {
            BodyScene::aboard(scene.creature, kFootX - 100, kFootX + 100);
        } else {
            BodyScene::on_the_ground(scene.creature, 0, world::kWorldWidth);
        }
        scene.stand(scene.creature, kStandsEast, kFootX);
        check(scene.skeleton().down_foot_x == kFootX &&
                  scene.middle() == kFootX - kFootBeforeMiddle,
              "nothing moves the standing foot");
        scene.aim_at(scene.thing, kFootX + c.offset);
        scene.pose(c.pose);
        const int changes = scene.facing_changes();
        check(as_expected(changes, fixed ? c.fix : c.native),
              std::string(c.rides ? "wide cabin" : "ground") + ": pose " +
                  c.pose[0] + ", link at " + std::to_string(c.offset) + ": " +
                  std::to_string(changes) + " changes of the facing");
    }
}

// Another creature that rides is placed by the middle of its outline too,
// wherever its standing foot and its head are; one on the ground by its
// standing foot.  A creature without a body has no outline: aboard a
// vehicle or not, its place is its standing foot.
void test_riding_creature_as_link(bool fixed) {
    constexpr int kMiddle = 1000;
    {
        // Both in one cabin, back to back: the other's foot is 50 pixels
        // behind this creature's, its head near the middle of the cabin.
        BodyScene scene;
        BodyScene::aboard(scene.creature, kMiddle - 30, kMiddle + 30);
        BodyScene::aboard(scene.other, kMiddle - 30, kMiddle + 30);
        scene.stand(scene.creature, kStandsEast, kMiddle);
        scene.stand(scene.other, kStandsWest, kMiddle);
        check(scene.other.skeleton().down_foot_x ==
                  kMiddle - kFootBeforeMiddle,
              "the other's foot is on the other side of the middle");
        scene.aim_at(scene.other.skeleton(), kMiddle - 10);
        scene.pose(kFaceLink);
        check(as_expected(scene.facing_changes(),
                          fixed ? 0 : kKeepsTurning + 1),
              "another rider in the same cabin is at the creature's place");
    }
    {
        // The other stands on the ground beside the cabin, its foot 10
        // pixels west of the cabin's middle and its head 10 east of it.
        BodyScene scene;
        BodyScene::aboard(scene.creature, kMiddle - 30, kMiddle + 30);
        BodyScene::on_the_ground(scene.other, 0, world::kWorldWidth);
        scene.stand(scene.creature, kStandsEast, kMiddle);
        scene.stand(scene.other, kStandsEast, kMiddle - 10);
        scene.aim_at(scene.other.skeleton(), kMiddle + 10);
        scene.pose(kFaceLink);
        check(as_expected(scene.facing_changes(),
                          fixed ? 0 : kKeepsTurning + 1),
              "a creature on the ground is placed by its standing foot");
        // Its outline's middle is 35 pixels west of the cabin's.
        BodyScene::aboard(scene.other, 0, world::kWorldWidth);
        check(as_expected(scene.facing_changes(),
                          fixed ? 2 : kKeepsTurning + 1),
              "and by its outline's middle once it rides");
    }
    {
        Scene scene;
        rides(scene.creature);
        scene.aim_at(scene.thing, -15);
        scene.pose(kFaceLink);
        check(scene.faces_after_a_turn() == (fixed ? '2' : '3'),
              "a rider without a body: within 16 pixels of its foot");
    }
    {
        Scene scene;
        rides(scene.creature);
        scene.aim_at(scene.thing, -16);
        scene.pose(kFaceLink);
        check(scene.faces_after_a_turn() == '3', "and 16 pixels from it");
    }
    {
        Scene scene;
        creatures::Creature other;
        rides(other);
        place(other, scene.world, kStandsWest, kFoot + 40);
        scene.aim_at(other.skeleton(), -5);
        scene.pose(kFaceLink);
        check(scene.faces_after_a_turn() == (fixed ? '2' : '3'),
              "a riding link without a body is placed by its foot");
    }
}

// At the seam of the world a creature's outline runs on past the world's
// width while its standing foot may be counted from zero again, or the other
// way about.  The middle of the outline is taken on the foot's side of the
// seam, where the link is compared with it as native compares it with the
// foot.
void test_rider_at_the_seam(bool fixed) {
    constexpr int kWidth = world::kWorldWidth;
    {
        // The cabin lies across the seam; the foot is 25 pixels past it.
        BodyScene scene;
        BodyScene::aboard(scene.creature, kWidth - 30, kWidth + 30);
        scene.stand(scene.creature, kStandsEast, kFootBeforeMiddle);
        check(scene.skeleton().sprite_bounds.min_x == kWidth - 45 &&
                  scene.skeleton().sprite_bounds.max_x == kWidth + 45 &&
                  scene.skeleton().down_foot_x == kFootBeforeMiddle,
              "the outline lies across the seam, the foot beyond it");
        scene.aim_at(scene.thing, 5);
        scene.pose(kFaceLink);
        check(as_expected(scene.facing_changes(),
                          fixed ? 0 : kKeepsTurning + 1),
              "a link between the middle and the foot, past the seam");
    }
    {
        BodyScene scene;
        BodyScene::aboard(scene.creature, kWidth - 30, kWidth + 30);
        scene.stand(scene.creature, kStandsEast, kFootBeforeMiddle);
        scene.aim_at(scene.thing, 600);
        scene.pose(kFaceAway);
        check(scene.facing_changes() == 2,
              "a far link is turned away from: the place is no wider");
    }
    {
        // The outline begins 5 pixels past the seam; the foot is counted on
        // from before it.
        BodyScene scene;
        BodyScene::aboard(scene.creature, 0, 200);
        scene.stand(scene.creature, kStandsEast, kWidth + 75);
        check(scene.skeleton().sprite_bounds.min_x == 5 &&
                  scene.skeleton().down_foot_x == kWidth + 75,
              "the outline begins past the seam, the foot is counted on");
        scene.aim_at(scene.thing, 600);
        scene.pose(kFaceLink);
        check(scene.facing_changes() == 2,
              "a far link is turned to: the place is no wider");
    }
}

void run(bool fixed) {
    test_far_link_is_turned_to();
    test_dead_zone(fixed);
    test_carried_link(fixed);
    test_creature_link(fixed);
    test_from_the_front_view(fixed);
    test_sneeze_with_the_link_in_hand(fixed);
    test_turn_that_has_begun(fixed);
    test_rider_in_a_narrow_cabin(fixed);
    test_rider_with_room_to_turn(fixed);
    test_riding_creature_as_link(fixed);
    test_rider_at_the_seam(fixed);
}

}  // namespace

int main() {
    run(LC_FIX(131));
#if defined(LC_COMPAT_RUNTIME)
    common::set_compat_fixed(131, false);
    run(false);
    common::set_compat_fixed(131, true);
    run(true);
#endif
    std::printf("c1_creature_link_facing_test: ok\n");
    return 0;
}
