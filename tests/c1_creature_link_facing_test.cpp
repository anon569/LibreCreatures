// Which side a creature faces when its pose says "towards the motion link"
// ('?') or "away from it" ('!'), and the link is at the creature's own place
// (docs/original-bugs.md row 131).
//
// Creature::AdvancePoseAnimation @0043bb20 compares the link's aim point
// with the standing foot every tick, with no dead zone.  For a link in the
// creature's own hand, under its foot or standing on its spot the answer
// changes with the turn it starts, so the creature turns round and round
// and a script that waits for the pose does not end.  The native build
// (-DLC_NATIVE_MODE) checks the original's way; the runtime build
// (-DLC_COMPAT_RUNTIME) checks both.
#include "creature_pose_scene.hpp"

#include "common/compat.hpp"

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

void run(bool fixed) {
    test_far_link_is_turned_to();
    test_dead_zone(fixed);
    test_carried_link(fixed);
    test_creature_link(fixed);
    test_from_the_front_view(fixed);
    test_sneeze_with_the_link_in_hand(fixed);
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
