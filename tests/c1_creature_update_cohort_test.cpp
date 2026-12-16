// The creature update schedule (docs/original-bugs.md row 1).
//
// SFCDoc::UpdateWorld @004324e0 cycles five cohorts but steps by four, so a
// creature at index 4, 8, 12... is updated twice every five ticks and the
// others once.  The fix steps by five: every creature once every five ticks,
// the pace the others had in CE.
#include "application/document.hpp"
#include "common/compat.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

namespace app = creatures1::application;

namespace {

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
    std::cout << "creature update cohorts: PASS\n";
    return 0;
}
