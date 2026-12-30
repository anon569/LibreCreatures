// A turn that the target pose stops naming before it is over
// (docs/original-bugs.md row 132).
//
// A turn takes three ticks.  Creature::AdvancePoseAnimation @0043bb20 takes
// the next step only while the target pose names a side, and
// Skeleton::IsPoseAtTarget @0043be70 takes a '?' for reached whatever the
// facing.  A gait or a script therefore goes on to a pose that keeps the
// facing in the middle of a turn, and the creature is left with its head
// turned back or standing in the front or back view.  With the row on the
// turn goes on once the body is in the front or back view, and after its
// first step while a sequence of poses is in play; under a single pose the
// first step is given up as in native.  The native build
// (-DLC_NATIVE_MODE) checks the original's way; the runtime build
// (-DLC_COMPAT_RUNTIME) checks both.
#include "creature_pose_scene.hpp"

#include "common/compat.hpp"

#include <string>

using namespace creatures1;
using namespace pose_scene;

namespace {

constexpr int kFoot = 1000;
constexpr const char* kStandsEast = "212212212011200";
// Stock poses.  The stand (12) and the first pose of the walk (13) face the
// link; the walk's other three (14 to 16, here those of the grown creatures)
// and rest keep the facing; 60 faces west.
constexpr const char* kStand = "??22122120112XX";
constexpr const char* kWalk[4] = {"??22011220111XX", "X?23210000010XX",
                                  "X?21222010010XX", "X?20003211000XX"};
constexpr const char* kRest = "X003023020202XX";
constexpr const char* kFaceWest = "3?22122120112XX";
// Pose 59 faces east; pose 49 faces away from the link.
constexpr const char* kFaceEast = "2?22122120112XX";
constexpr const char* kFaceAway = "!222011220111XX";

struct Scene {
    World world;
    creatures::Creature creature;
    objects::Object thing;

    explicit Scene(const char* stands = kStandsEast) {
        place(creature, world, stands, kFoot);
    }
    creatures::Skeleton& skeleton() { return creature.skeleton(); }
    void aim_at(objects::Object& link, int offset) {
        skeleton().motion_link = &link;
        skeleton().motion_target_x = kFoot + offset;
    }
    void pose(const char* target) { skeleton().set_target_pose_string(target); }
    // Puts a sequence of poses in play, as a gait or a script's `anim` does;
    // the poses of the test are then its entries.
    void in_a_sequence() { set_sequence(creature, "13141516R"); }
    std::string play(int ticks) { return steps(creature, world, ticks); }
    bool stays(char facing, int ticks) {
        for (int tick = 0; tick < ticks; ++tick) {
            if (step(creature, world)[0] != facing) {
                return false;
            }
        }
        return true;
    }
};

// One step into a turn, then a pose that keeps the facing: native turns the
// head back and the creature goes on facing the wrong way.  While a
// sequence of poses is in play the turn goes on: the pose that began it is
// one of the sequence's.
void test_after_the_first_step_in_a_sequence(bool fixed) {
    {
        Scene scene;
        scene.in_a_sequence();
        scene.aim_at(scene.thing, -200);
        scene.pose(kWalk[0]);
        check(scene.play(1) == "24", "the head turns to the camera");
        scene.pose(kWalk[1]);
        check(scene.play(3) == (fixed ? "14 31 31" : "21 21 21"),
              "a turn towards the link goes on under a keeping pose");
    }
    {
        // The link's plane is behind the creature's: the turn began with
        // the head turned away and goes on through the back view.
        Scene scene;
        scene.in_a_sequence();
        scene.world.planes[&scene.thing] = -1;
        scene.aim_at(scene.thing, -200);
        scene.pose(kWalk[0]);
        check(scene.play(1) == "25", "the head turns away");
        scene.pose(kWalk[1]);
        check(scene.play(3) == (fixed ? "05 31 31" : "21 21 21"),
              "a turn that began through the back view goes on through it");
    }
    {
        // A side the pose itself named, with no link at all.
        Scene scene;
        scene.in_a_sequence();
        scene.pose(kFaceWest);
        check(scene.play(1) == "24", "pose 60 starts a turn to the west");
        scene.pose(kWalk[1]);
        check(scene.play(3) == (fixed ? "14 31 31" : "21 21 21"),
              "a turn to a named side goes on");
    }
}

// Under a single pose, as a script's `pose` sets it, the first step is
// given up in every build: the head comes back and the creature keeps its
// side.  Rest and sleep are such poses, and a creature that has lain down
// is not turned round to what it was looking at.
void test_after_the_first_step_under_a_single_pose() {
    {
        Scene scene;
        scene.aim_at(scene.thing, -200);
        scene.pose(kStand);
        check(scene.play(1) == "24", "the head turns to the camera");
        scene.pose(kRest);
        check(scene.play(3) == "21 20 20", "rest: the head comes back");
        check(scene.stays('2', 200), "and the creature rests as it faced");
    }
    {
        Scene scene;
        scene.world.planes[&scene.thing] = -1;
        scene.aim_at(scene.thing, -200);
        scene.pose(kStand);
        check(scene.play(1) == "25", "the head turns away");
        scene.pose(kWalk[1]);
        check(scene.play(3) == "21 21 21", "a keeping pose: the head comes back");
    }
    {
        Scene scene;
        scene.pose(kFaceWest);
        check(scene.play(1) == "24", "pose 60 starts a turn to the west");
        scene.pose(kRest);
        check(scene.play(3) == "21 20 20", "rest: the named side is given up");
    }
    {
        // A sequence that has played to its end is no sequence in play.
        Scene scene;
        set_sequence(scene.creature, "1314");
        scene.skeleton().animation_cursor = 4;
        scene.aim_at(scene.thing, -200);
        scene.pose(kStand);
        check(scene.play(1) == "24", "the head turns to the camera");
        scene.pose(kRest);
        check(scene.play(2) == "21 20", "after a finished sequence: given up");
    }
}

// Two steps into a turn: native leaves the creature in the front or back
// view for as long as its poses keep the facing.
void test_after_the_second_step(bool fixed) {
    {
        Scene scene;
        scene.aim_at(scene.thing, -200);
        scene.pose(kStand);
        check(scene.play(2) == "24 14", "the body turns to the camera");
        scene.pose(kRest);
        check(scene.play(2) == (fixed ? "31 30" : "11 10"),
              "rest: the turn is finished");
        check(scene.stays(fixed ? '3' : '1', 200),
              fixed ? "and the creature rests facing west"
                    : "native: it rests in the front view");
    }
    {
        Scene scene;
        scene.world.planes[&scene.thing] = -1;
        scene.aim_at(scene.thing, -200);
        scene.pose(kStand);
        check(scene.play(2) == "25 05", "the body turns away");
        scene.pose(kRest);
        check(scene.play(2) == (fixed ? "31 30" : "01 00"),
              "rest in the back view: the turn is finished");
    }
}

// Nothing is added to a turn that is over, given up or never began.
void test_no_turn_in_progress() {
    {
        Scene scene;
        scene.aim_at(scene.thing, -200);
        scene.pose(kStand);
        check(scene.play(3) == "24 14 31", "a turn the pose itself finishes");
        scene.pose(kRest);
        check(scene.stays('3', 20), "is not followed by another");
    }
    {
        // The link comes back to the side the creature faces: the pose
        // gives the turn up, as in native, and a keeping pose leaves it so.
        Scene scene;
        scene.aim_at(scene.thing, -200);
        scene.pose(kStand);
        check(scene.play(1) == "24", "a turn begins");
        scene.aim_at(scene.thing, 200);
        check(scene.play(1) == "21", "and is given up");
        scene.pose(kRest);
        check(scene.stays('2', 20), "a keeping pose does not take it up");
    }
    {
        Scene scene;
        scene.aim_at(scene.thing, -200);
        scene.pose(kRest);
        check(scene.stays('2', 20), "a keeping pose alone turns nothing");
    }
}

// A walk towards a link behind the creature, as Creature::SelectWalkGait
// @004082c0 starts it and Creature::Update @00408fe0 plays it: the next
// pose of the gait once the current one is reached.  Pose 13 faces the
// link and is reached after one tick, so native gives the turn up and
// walks a whole cycle away from the link; the second pose 13 takes two
// ticks, and poses 14 to 16 then play in the front view, where no step
// moves the creature.  It faces the link at tick 16; with the row on at
// tick 3.
void test_walk_start(bool fixed) {
    Scene scene;
    for (std::size_t pose = 0; pose < 4; ++pose) {
        set_table_pose(scene.creature, 13 + pose, kWalk[pose]);
    }
    set_gait(scene.creature, "13141516R");
    scene.aim_at(scene.thing, -200);
    scene.creature.select_walk_gait();
    check(updates(scene.creature, scene.world, 17) ==
              (fixed ? "24 14 31 31 31 31 31 31 31 31 31 31 31 31 31 31 31"
                     : "24 21 21 21 21 21 21 24 14 11 11 11 11 11 11 31 31"),
          "a walk towards a link behind the creature");
}

// A creature in the front or back view with no turn in progress, as a world
// saved in the middle of a turn loads it: the load makes the frozen view the
// target pose.
void test_loaded_in_the_front_view(bool fixed) {
    constexpr const char* kFront = "142212212011200";
    constexpr const char* kBack = "052212212011200";
    {
        Scene scene(kFront);
        check(scene.play(3) == (fixed ? "21 24 24" : "14 14 14"),
              "front view, no link: east");
        scene.pose(kRest);
        check(scene.stays(fixed ? '2' : '1', 20), "and it stays there");
    }
    {
        Scene scene(kFront);
        scene.aim_at(scene.thing, -50);
        check(scene.play(3) == (fixed ? "31 34 34" : "14 14 14"),
              "front view, the link to the west: west");
    }
    {
        Scene scene(kBack);
        scene.aim_at(scene.thing, 50);
        check(scene.play(2) == (fixed ? "21 25" : "05 05"),
              "back view, the link to the east: east");
    }
    {
        Scene scene(kFront);
        scene.aim_at(scene.thing, -50);
        scene.pose(kRest);
        check(scene.play(2) == (fixed ? "31 30" : "11 10"),
              "front view, a keeping pose: to the link's side");
    }
    {
        // With no link a pose that faces the link keeps the facing too.
        Scene scene(kFront);
        scene.pose(kStand);
        check(scene.play(2) == (fixed ? "21 21" : "11 11"),
              "front view, a pose that faces a link there is none of");
    }
    {
        // The poses of a shipped genome face the link, away from it or a
        // side, or keep the facing.  None of them asks for the front or
        // back view, and a creature that has them is turned out of it.
        Scene scene(kFront);
        set_table_pose(scene.creature, 12, kStand);
        set_table_pose(scene.creature, 14, kWalk[1]);
        set_table_pose(scene.creature, 49, kFaceAway);
        set_table_pose(scene.creature, 59, kFaceEast);
        set_table_pose(scene.creature, 60, kFaceWest);
        check(scene.play(3) == (fixed ? "21 24 24" : "14 14 14"),
              "front view, the poses of a shipped genome: east");
    }
}

// A creature one of whose poses asks for the front or the back view is not
// turned out of it, and the pose is obeyed; a turn in progress still goes on.
void test_poses_that_name_the_front_view(bool fixed) {
    constexpr const char* kFront = "142212212011200";
    constexpr const char* kToCamera = "1422122120112XX";
    {
        Scene scene("052212212011200");
        set_table_pose(scene.creature, 40, "0522122120112XX");
        check(scene.play(3) == "05 05 05", "it stays in the back view");
    }
    {
        Scene scene(kFront);
        scene.skeleton().pose_string_table[40] = {};
        for (std::size_t i = 0; i < creatures::kPoseStringLength; ++i) {
            scene.skeleton().pose_string_table[40].characters[i] = kToCamera[i];
        }
        check(scene.play(3) == "14 14 14", "it stays in the front view");
        scene.pose(kRest);
        check(scene.stays('1', 20), "under a keeping pose too");

        Scene turning;
        turning.skeleton().pose_string_table[40] =
            scene.skeleton().pose_string_table[40];
        turning.pose(kToCamera);
        check(turning.play(3) == "24 14 14", "the pose is obeyed");
        turning.pose(kFaceWest);
        check(turning.play(1) == "31", "a turn out of it");
        turning.pose(kStand);
        turning.aim_at(turning.thing, 200);
        check(turning.play(2) == "34 14", "a turn to the east begins");
        turning.pose(kRest);
        check(turning.play(2) == (fixed ? "21 20" : "11 10"),
              "and goes on under a keeping pose");
    }
}

void run(bool fixed) {
    test_after_the_first_step_in_a_sequence(fixed);
    test_after_the_first_step_under_a_single_pose();
    test_after_the_second_step(fixed);
    test_no_turn_in_progress();
    test_walk_start(fixed);
    test_loaded_in_the_front_view(fixed);
    test_poses_that_name_the_front_view(fixed);
}

} // namespace

int main() {
    run(LC_FIX(132));
#if defined(LC_COMPAT_RUNTIME)
    common::set_compat_fixed(132, false);
    run(false);
    common::set_compat_fixed(132, true);
    run(true);
#endif
    std::printf("c1_creature_turn_test: ok\n");
    return 0;
}
