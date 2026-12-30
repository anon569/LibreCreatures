// The reaching pose that lost a character (docs/original-bugs.md row 133).
//
// Poses 4 to 7 are the poses for reaching a link 18 to 35 pixels from the
// standing foot, from foot height up (Skeleton::SelectTargetPoseForMotion
// @0043bf40).  Pose 6 of every shipped genome is fourteen characters and a
// fill: the last digit of the second leg is missing and the digits after it
// sit one place early.  With the row on, every reader of the pose table
// that sets a target pose plays that text with the digit back; the table
// itself, and so the genome and a saved world, keep the shipped text.  The
// native build (-DLC_NATIVE_MODE) checks the original's way; the runtime
// build (-DLC_COMPAT_RUNTIME) checks both.
#include "creature_pose_scene.hpp"

#include "common/compat.hpp"

#include <string>

using namespace creatures1;
using namespace pose_scene;

namespace {

constexpr int kFootX = 1000;
constexpr int kFootY = 2000;
constexpr const char* kShipped = "?12112110123XXX";
constexpr const char* kRestored = "?121121120123XX";
// The reaching poses one row below and one row above.
constexpr const char* kPose5 = "?011121120112XX";
constexpr const char* kPose7 = "?221101100133XX";
constexpr const char* kStands = "212212212011200";

std::string text_of(const creatures::PoseString& pose) {
    return std::string(pose.characters.data(), pose.characters.size());
}

struct Scene {
    World world;
    creatures::Creature creature;
    objects::Object thing;

    Scene() {
        place(creature, world, kStands, kFootX);
        skeleton().down_foot_y = kFootY;
        // A table whose every entry tells its index, with the shipped
        // reaching poses 5 to 7 in it.
        for (std::size_t index = 0; index < creatures::kPoseTableEntryCount;
             ++index) {
            std::string pose = "2100000000000XX";
            pose[11] = static_cast<char>('0' + index / 10);
            pose[12] = static_cast<char>('0' + index % 10);
            set_table_pose(creature, index, pose);
        }
        set_table_pose(creature, 5, kPose5);
        set_table_pose(creature, 6, kShipped);
        set_table_pose(creature, 7, kPose7);
    }
    creatures::Skeleton& skeleton() { return creature.skeleton(); }
    std::string target() { return text_of(skeleton().target_pose); }
    std::string played(std::size_t index) {
        return text_of(skeleton().pose_from_table(index));
    }
    // The link `dx` from the standing foot and `up` above it.
    void link_at(int dx, int up) {
        skeleton().motion_link = &thing;
        skeleton().motion_target_x = kFootX + dx;
        skeleton().motion_target_y = kFootY - up;
    }
    std::string reach(int dx, int up, bool forced = false) {
        link_at(dx, up);
        skeleton().select_target_pose_for_motion(forced);
        return target();
    }
};

// What the accessor gives: the restored text for the shipped pose 6 alone.
void test_only_the_shipped_pose_6(bool fixed) {
    const std::string pose6 = fixed ? kRestored : kShipped;
    Scene scene;
    check(scene.played(6) == pose6, "pose 6");
    check(text_of(scene.skeleton().pose_string_table[6]) == kShipped,
          "the table keeps the shipped text");
    check(scene.played(5) == kPose5 && scene.played(7) == kPose7,
          "the poses beside it are read as they are");

    // The same text anywhere else is another pose.
    for (const std::size_t index : {0u, 5u, 7u, 16u, 60u, 66u, 99u}) {
        Scene other;
        set_table_pose(other.creature, index, kShipped);
        check(other.played(index) == kShipped, "the text at another index");
    }

    // A pose 6 that differs from the shipped one in any one character is
    // the creature's own, as a mutation makes it.
    for (std::size_t at = 0; at < creatures::kPoseStringLength; ++at) {
        for (const char other : {'X', '0', '3', '?'}) {
            std::string own = kShipped;
            if (own[at] == other) {
                continue;
            }
            own[at] = other;
            Scene mutant;
            set_table_pose(mutant.creature, 6, own);
            check(mutant.played(6) == own, "a pose 6 of its own");
        }
    }
    {
        Scene whole;
        set_table_pose(whole.creature, 6, kRestored);
        check(whole.played(6) == kRestored, "a pose 6 already whole");
    }
}

// The restored pose lies between the reaching poses below and above it in
// every part; the shipped one does not.
void test_between_its_neighbours() {
    const auto between = [](const std::string& pose) {
        for (std::size_t at = 1; at < 13; ++at) {
            const char low = (std::min)(kPose5[at], kPose7[at]);
            const char high = (std::max)(kPose5[at], kPose7[at]);
            if (pose[at] < low || pose[at] > high) {
                return false;
            }
        }
        return true;
    };
    check(between(kRestored), "the restored pose lies between poses 5 and 7");
    check(!between(kShipped), "the shipped pose does not");
}

// SelectTargetPoseForMotion: pose 6 is the one for a link 18 to 35 pixels
// away and 36 to 53 pixels up, on either side.
void test_reach(bool fixed) {
    const std::string pose6 = fixed ? kRestored : kShipped;
    Scene scene;
    for (const int dx : {18, 27, 35, -18, -35}) {
        for (const int up : {36, 45, 53}) {
            check(scene.reach(dx, up) == pose6, "a reach with pose 6");
        }
    }
    check(scene.reach(18, 35) == kPose5, "one pixel lower: pose 5");
    check(scene.reach(18, 54) == kPose7, "one pixel higher: pose 7");
    check(scene.reach(17, 36) == "2100000000002XX", "one pixel nearer: pose 2");
    check(scene.reach(36, 36) == "2100000000010XX",
          "one pixel farther: pose 10");

    // The forced reach looks at the camera; the rest is the same pose.
    std::string forced = pose6;
    forced[1] = '4';
    check(scene.reach(27, 45, true) == forced, "a forced reach with pose 6");

    // Through the guarded selection (`touc`, `poin`).
    scene.link_at(27, 45);
    scene.skeleton().set_target_pose_string(kStands);
    scene.skeleton().select_target_pose_for_motion_guarded(true);
    check(scene.target() == forced, "the guarded selection");
}

// The other readers: the table index, `pose`, a gait and `anim`.
void test_other_readers(bool fixed) {
    const std::string pose6 = fixed ? kRestored : kShipped;
    {
        Scene scene;
        scene.skeleton().set_target_pose_from_table_index(6);
        check(scene.target() == pose6, "the pose by its table index");
        scene.skeleton().set_target_pose_from_table_index(7);
        check(scene.target() == kPose7, "pose 7 by its table index");
    }
    {
        Scene scene;
        scene.skeleton().set_relative_image_index(6, 0);
        check(scene.target() == pose6, "`pose 6`");
    }
    {
        // A gait that starts with pose 6: SelectWalkGait @004082c0 makes
        // its first pose the target.
        Scene scene;
        set_gait(scene.creature, "0605R");
        scene.creature.select_walk_gait();
        check(scene.target() == pose6, "a gait's first pose");
    }
    {
        // `anim [0506]`, as the scripts in which creatures push each other
        // play it: Creature::Update @00408fe0 goes on to the second entry
        // on its first tick.
        Scene scene;
        std::string script = "[0506],";
        check(scene.skeleton().parse_animation_sequence(
                  script.data(), script.data() + script.size()) != nullptr,
              "the sequence is taken");
        scene.creature.update(scene.world, scene.world);
        check(scene.target() == pose6, "an `anim` entry");
    }
}

// What the creature shows: from pose 5 it steps into pose 6.  As shipped
// the second leg's foot goes to 0, the first arm to 12, and the second
// arm's forearm is not driven; restored, the foot stays, the first arm
// stays and the second arm rises to 23.
void test_the_pose_played(bool fixed) {
    Scene scene;
    std::string start = kPose5;
    start[0] = '2';
    start[13] = start[14] = '0';
    place(scene.creature, scene.world, start, kFootX);
    scene.skeleton().set_target_pose_from_table_index(6);
    for (int tick = 0; tick < 4; ++tick) {
        step(scene.creature, scene.world);
    }
    check(scene.skeleton().is_pose_at_target(), "the pose is reached");
    check(pose_of(scene.creature) ==
              (fixed ? "212112112012300" : "212112110123200"),
          "the pose the creature ends in");
}

void run(bool fixed) {
    test_only_the_shipped_pose_6(fixed);
    test_between_its_neighbours();
    test_reach(fixed);
    test_other_readers(fixed);
    test_the_pose_played(fixed);
}

} // namespace

int main() {
    run(LC_FIX(133));
#if defined(LC_COMPAT_RUNTIME)
    common::set_compat_fixed(133, false);
    run(false);
    common::set_compat_fixed(133, true);
    run(true);
#endif
    std::printf("c1_creature_reach_pose_test: ok\n");
    return 0;
}
