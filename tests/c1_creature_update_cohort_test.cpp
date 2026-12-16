// The creature update schedule (docs/original-bugs.md row 1).
//
// SFCDoc::UpdateWorld @004324e0 cycles five cohorts but steps by four, so a
// creature at index 4, 8, 12... is updated twice every five ticks and the
// others once.  The fix steps by five: every creature once every five ticks,
// the pace the others had in CE.  With four creatures or fewer the two
// schedules update the same creatures on every tick; they first differ at
// the fifth creature (index 4).
#include "application/document.hpp"
#include "common/compat.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

namespace app = creatures1::application;

namespace {

// CE: SFCDoc::UpdateWorld @004324e0 counts to five, steps by four.
constexpr app::CreatureUpdateSchedule kNative{5, 4};

// The creatures that one tick of `schedule` updates at `cohort`.
std::vector<std::size_t> cohort_members(app::CreatureUpdateSchedule schedule,
                                        std::uint32_t cohort,
                                        std::size_t count) {
    std::vector<std::size_t> members;
    for (std::size_t index = cohort; index < count;
         index += schedule.stride) {
        members.push_back(index);
    }
    return members;
}

// Runs the creature phase of update_world for `ticks` ticks over `count`
// creatures and returns how many updates each creature got.
std::vector<int> updates_per_creature(std::size_t count, int ticks) {
    const app::CreatureUpdateSchedule schedule = app::creature_update_schedule();
    std::vector<int> updates(count, 0);
    std::uint32_t cohort = 0;
    for (int tick = 0; tick < ticks; ++tick) {
        for (std::size_t index = cohort; index < count;
             index += schedule.stride) {
            ++updates[index];
        }
        cohort = cohort + 1 < schedule.cohorts ? cohort + 1 : 0;
    }
    return updates;
}

}  // namespace

int main() {
    const app::CreatureUpdateSchedule schedule = app::creature_update_schedule();
    assert(schedule.cohorts == 5);
    // 60 ticks is 12 turns of five cohorts; 20 creatures is more than the
    // ten-norn limit plus the stride.
    const std::vector<int> updates = updates_per_creature(20, 60);
    for (std::size_t index = 0; index < updates.size(); ++index) {
#if LC_FIX(1)
        assert(schedule.stride == 5);
        assert(updates[index] == 12);
#else
        assert(schedule.stride == 4);
        const bool twice = index >= 4 && index % 4 == 0;
        assert(updates[index] == (twice ? 24 : 12));
#endif
    }

    // Tick by tick against CE: with four creatures or fewer, each tick
    // updates the same creatures.  (From five on, the fifth creature loses
    // CE's second pass and later creatures may update on a different tick of
    // the five, at the same pace.)
    for (std::size_t count = 0; count <= 4; ++count) {
        for (std::uint32_t cohort = 0; cohort < 5; ++cohort) {
            assert(cohort_members(schedule, cohort, count) ==
                   cohort_members(kNative, cohort, count));
        }
    }
    // Five creatures: CE's cohort 0 takes the fifth one too; ours does not.
    const bool fifth_differs =
        cohort_members(schedule, 0, 5) != cohort_members(kNative, 0, 5);
    assert(fifth_differs == static_cast<bool>(LC_FIX(1)));
    std::cout << "creature update cohorts: PASS\n";
    return 0;
}
