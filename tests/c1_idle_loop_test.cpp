// SFCApp::OnIdle @ 0x0043f360 and the idle measure it keeps: the average
// number of idle cycles between two messages.  The infection roll reads it
// (1 in 501 at 100 or more, 1 in 251 below).  With row 114 the loop sleeps
// until the next message once the average is far from that limit, and counts
// the cycles that would have fit, so the measure stays the polling loop's.
// The runtime build (-DLC_COMPAT_RUNTIME) checks the row both ways, the
// native build (-DLC_NATIVE_MODE) the original's way.

#include "application/application.hpp"
#include "common/compat.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <random>
#include <string>

namespace application = creatures1::application;

namespace {

constexpr std::int32_t kInfectionLimit = 100;
constexpr std::int32_t kSafeAverage = 200;
constexpr std::int32_t kMostSleptCycles = 400'000'000;
constexpr std::int32_t kLastTimedCycle = 150;
constexpr int kPeriodsPerTiming = 64;

bool row_114() { return LC_FIX(114); }

// MFC's main loop on a clock of its own.  Every cycle takes cycle_time.
class Loop final : public application::IdleCycleHost {
public:
    // MFC reports more work in a cycle that is not positive, and in no other.
    enum class Work { as_mfc, always, never };

    bool run_framework_idle_work(std::int32_t idle_cycle_index) override {
        calls += "work;";
        seen_cycle = state.current_idle_cycle;
        seen_average = state.smoothed_idle_cycle;
        now += cycle_time;
        if (idle_cycle_index == interrupted_cycle ||
            idle_cycle_index == second_interrupted_cycle) {
            now += interruption;
        }
        return work == Work::always ||
               (work == Work::as_mfc && idle_cycle_index <= 0);
    }
    std::int64_t read_clock() override {
        calls += "clock;";
        return clock_stands ? 7 : now;
    }
    void sleep_until_message() override {
        calls += "sleep;";
        ++sleeps;
        now = sleep_is_refused ? now + refusal_time : std::max(now, message);
    }

    void cycle(std::int32_t idle_cycle_index) {
        calls.clear();
        application::run_idle_cycle(state, idle_cycle_index, *this);
    }
    // Idle cycles until the next message, which comes after free_time.
    // Returns the cycle in which the loop slept first, 0 if it only polled.
    std::int32_t idle_period(std::int64_t free_time) {
        message = now + free_time;
        std::int32_t slept_at = 0;
        const long sleeps_before = sleeps;
        for (std::int32_t index = 0; now < message; ++index) {
            cycle(index);
            if (slept_at == 0 && sleeps != sleeps_before) {
                slept_at = index;
            }
        }
        return slept_at;
    }

    application::IdleCadenceState state;
    std::int64_t now = 1'000;
    std::int64_t message = std::numeric_limits<std::int64_t>::max();
    std::int64_t cycle_time = 10;
    std::int32_t interrupted_cycle = -1;
    std::int32_t second_interrupted_cycle = -1;
    std::int64_t interruption = 0;
    std::int64_t refusal_time = 0;
    bool sleep_is_refused = false;
    bool clock_stands = false;
    Work work = Work::as_mfc;
    std::string calls;
    long sleeps = 0;
    // The measure as the framework's work finds it.
    std::int32_t seen_cycle = -1;
    std::int32_t seen_average = -1;
};

// The original's two numbers for the same idle periods.
struct Original {
    std::int32_t current = 0;
    std::int32_t average = 0;

    void idle_period(std::int64_t free_time, std::int64_t cycle_time) {
        const std::int64_t cycles = (free_time + cycle_time - 1) / cycle_time;
        if (cycles >= 1) {
            average = (current + average * 4) / 5;
        }
        if (cycles >= 2) {
            current = static_cast<std::int32_t>(cycles - 1);
        }
    }
};

// A loop that has timed its cycles just now, with this average.
Loop timed_loop(std::int32_t average) {
    Loop loop;
    loop.state.smoothed_idle_cycle = 10'000;
    loop.idle_period(100'000);
    loop.state.smoothed_idle_cycle = average;
    loop.state.current_idle_cycle = average;
    loop.sleeps = 0;
    return loop;
}

// The original's rule, which the row leaves alone: a positive cycle is
// recorded, any other is folded into the average, rounded towards zero.
void test_average() {
    application::IdleCadenceState state;
    application::update_idle_cadence(state, 7);
    assert(state.current_idle_cycle == 7 && state.smoothed_idle_cycle == 0);
    application::update_idle_cadence(state, 503);
    assert(state.current_idle_cycle == 503 && state.smoothed_idle_cycle == 0);
    application::update_idle_cadence(state, 0);
    assert(state.current_idle_cycle == 503 && state.smoothed_idle_cycle == 100);
    // No cycle since: the last one counts again.
    application::update_idle_cadence(state, 0);
    assert(state.smoothed_idle_cycle == (503 + 400) / 5);
    // MFC's socket code runs a cycle of -1 inside a blocking call.
    application::update_idle_cadence(state, -1);
    assert(state.current_idle_cycle == 503);
    assert(state.smoothed_idle_cycle == (503 + 180 * 4) / 5);
    application::update_idle_cadence(state,
                                     std::numeric_limits<std::int32_t>::max());
    assert(state.current_idle_cycle ==
           std::numeric_limits<std::int32_t>::max());
}

// The measure is up to date by the time the framework works, as in the
// original.  The framework's work comes first; the loop sleeps only once that
// is done, and never in the cycle that starts an idle period.
void test_order() {
    Loop loop = timed_loop(500);
    loop.cycle(0);
    assert(loop.calls == "work;");
    assert(loop.seen_cycle == 500 && loop.seen_average == 500);
    loop.cycle(-1);
    assert(loop.calls == "work;");
    loop.message = loop.now + 1'000;
    loop.cycle(3);
    assert(loop.calls == (row_114() ? "work;clock;sleep;clock;" : "work;"));
    assert(loop.seen_cycle == 3 && loop.seen_average == 500);

    loop.work = Loop::Work::always;
    loop.cycle(4);
    assert(loop.calls == "work;");
    loop.work = Loop::Work::never;
    loop.cycle(0);
    loop.cycle(-1);
    assert(loop.calls == "work;" && loop.sleeps == (row_114() ? 1 : 0));
}

// The loop sleeps only when the idle period cannot leave an average under
// 200, twice the infection roll's limit, even if it ends at once.
void test_polls_near_the_limit() {
    for (const std::int32_t average : {0, 1, 99, 100, 101, 199, 200, 201, 249,
                                       250, 251, 1'000, 1'000'000}) {
        Loop loop = timed_loop(average);
        const std::int32_t slept_at = loop.idle_period(100'000);
        assert(loop.sleeps == (row_114() ? 1 : 0));
        assert(slept_at == (row_114() ? std::max(1, 1'000 - 4 * average) : 0));
    }
    // A period that is over before that is polled to its end.
    Loop loop = timed_loop(150);
    loop.idle_period(399 * loop.cycle_time);
    assert(loop.sleeps == 0 && loop.state.current_idle_cycle == 398);
}

// The same free time gives the same two numbers as polling, period by period:
// in worlds with plenty of it, with next to none and in between, on machines
// that take 1 to 997 units for a cycle.
void test_measures_as_polling_does() {
    std::mt19937 random(114);
    const auto below = [&random](std::int64_t limit) {
        return static_cast<std::int64_t>(random() % static_cast<std::uint32_t>(limit));
    };
    long sleeps = 0;
    long under_limit = 0;
    for (int world = 0; world < 300; ++world) {
        Loop loop;
        loop.cycle_time = 1 + below(world % 3 == 0 ? 5 : 997);
        Original original;
        original.average = loop.state.smoothed_idle_cycle =
            static_cast<std::int32_t>(below(20'000));
        std::int64_t most_cycles = 1;
        for (int period = 0; period < 400; ++period) {
            if (period % 40 == 0) {
                static constexpr std::int64_t kMost[] = {2, 90, 130, 250, 600, 20'000};
                most_cycles = kMost[below(6)];
            }
            const std::int64_t free_time =
                below(most_cycles * loop.cycle_time + 1);
            const std::int32_t slept_at = loop.idle_period(free_time);
            original.idle_period(free_time, loop.cycle_time);
            assert(loop.state.current_idle_cycle == original.current);
            assert(loop.state.smoothed_idle_cycle == original.average);
            // What a period with a sleep leaves behind is safe.
            assert(slept_at == 0 ||
                   (original.current + original.average * 4) / 5 >= kSafeAverage);
            if (original.average < kInfectionLimit) {
                ++under_limit;
            }
        }
        sleeps += loop.sleeps;
    }
    assert(under_limit > 10'000);
    assert(row_114() ? sleeps > 10'000 : sleeps == 0);
}

// Every 64th idle period polls its first 150 cycles, to time them again.
void test_times_its_cycles() {
    if (!row_114()) {
        return;
    }
    Loop loop = timed_loop(10'000);
    for (int round = 0; round < 3; ++round) {
        for (int period = 1; period < kPeriodsPerTiming; ++period) {
            assert(loop.idle_period(100'000) == 1);
        }
        // A period that is over too soon leaves the timing to the next one.
        assert(loop.idle_period(100 * loop.cycle_time) == 0);
        assert(loop.idle_period(100'000) == kLastTimedCycle + 1);
    }
    // The machine has become three times as slow.
    loop.cycle_time = 30;
    for (int period = 0; period < kPeriodsPerTiming; ++period) {
        loop.idle_period(100'000);
    }
    loop.idle_period(300'000);
    assert(loop.state.current_idle_cycle == 300'000 / 30 - 1);
}

// One interruption of the timing does no harm.  After two the time slept
// counts for less, but a period with a sleep still leaves a safe average.
void test_interrupted_timing() {
    for (const int interruptions : {0, 1, 2, 3}) {
        Loop loop;
        loop.state.smoothed_idle_cycle = 10'000;
        loop.interruption = 100'000;
        loop.interrupted_cycle = interruptions % 2 == 1 ? 70 : -1;
        loop.second_interrupted_cycle = interruptions >= 2 ? 120 : -1;
        loop.idle_period(1'000'000);
        loop.interrupted_cycle = loop.second_interrupted_cycle = -1;
        loop.idle_period(100'000);
        assert(!row_114() || interruptions == 3 ||
               loop.state.current_idle_cycle == 9'999);
        if (interruptions == 3) {
            for (int period = 0; period < 200; ++period) {
                loop.idle_period(5'000);
                assert(loop.state.smoothed_idle_cycle >= kSafeAverage);
            }
            assert(loop.state.current_idle_cycle == 499);
        }
    }
}

// A repaint does not end the idle period: the sleeps on both sides add up.
void test_several_sleeps() {
    Loop loop = timed_loop(500);
    loop.cycle(0);
    for (std::int32_t index = 1; index <= 3; ++index) {
        loop.message = loop.now + loop.cycle_time + 1'000;
        loop.cycle(index);
    }
    assert(loop.state.current_idle_cycle == (row_114() ? 3 + 3 * 100 : 3));
    // The next period starts from nothing.
    loop.cycle(0);
    loop.message = loop.now;
    loop.cycle(1);
    assert(loop.state.current_idle_cycle == 1);
}

// If the system refuses the sleep the loop polls on, and the time lost to
// asking counts, so the measure stays the polling loop's but for the last
// cycle's share.
void test_refused_sleep() {
    Loop loop = timed_loop(500);
    loop.sleep_is_refused = true;
    loop.refusal_time = 4;
    loop.idle_period(100'000);
    const std::int32_t polled = 100'000 / 10 - 1;
    assert(loop.state.current_idle_cycle >= polled &&
           loop.state.current_idle_cycle <= polled + 2);
}

// With a clock that stands still nothing can be counted, so nothing is slept.
void test_clock_that_stands() {
    Loop loop;
    loop.state.smoothed_idle_cycle = 10'000;
    loop.clock_stands = true;
    for (int period = 0; period < 200; ++period) {
        assert(loop.idle_period(10'000) == 0);
    }
    assert(loop.state.current_idle_cycle == 999);
}

// However long the sleep, the average stays within its 32 bits.
void test_long_sleep() {
    Loop loop;
    loop.cycle_time = 1;
    loop.state.smoothed_idle_cycle = 10'000;
    constexpr std::int64_t kMonth = std::int64_t{30} * 24 * 3600 * 10'000'000;
    if (!row_114()) {
        return;
    }
    for (int period = 0; period < 200; ++period) {
        loop.idle_period(kMonth);
        assert(loop.state.current_idle_cycle > kMostSleptCycles &&
               loop.state.current_idle_cycle <= kMostSleptCycles + kLastTimedCycle + 1);
        assert(loop.state.smoothed_idle_cycle >= kSafeAverage);
    }
    assert(loop.state.smoothed_idle_cycle > kMostSleptCycles - 10);
}

void run_all() {
    test_average();
    test_order();
    test_polls_near_the_limit();
    test_measures_as_polling_does();
    test_times_its_cycles();
    test_interrupted_timing();
    test_several_sleeps();
    test_refused_sleep();
    test_clock_that_stands();
    test_long_sleep();
}

#if defined(LC_COMPAT_RUNTIME)
// The row can be switched while the game runs, also within an idle period.
void test_switching() {
    Loop loop;
    Original original;
    std::mt19937 random(7);
    for (int period = 0; period < 3'000; ++period) {
        const std::int64_t free_time = random() % 20'000;
        loop.message = loop.now + free_time;
        for (std::int32_t index = 0; loop.now < loop.message; ++index) {
            if (random() % 500 == 0) {
                creatures1::common::set_compat_fixed(114, !row_114());
            }
            loop.cycle(index);
        }
        original.idle_period(free_time, loop.cycle_time);
        assert(loop.state.current_idle_cycle == original.current);
        assert(loop.state.smoothed_idle_cycle == original.average);
    }
    assert(loop.sleeps > 500);
}
#endif

} // namespace

int main() {
#if defined(LC_COMPAT_RUNTIME)
    creatures1::common::set_compat_fixed(114, false);
    assert(!row_114());
    run_all();
    creatures1::common::set_compat_fixed(114, true);
    assert(row_114());
    run_all();
    test_switching();
#else
    run_all();
#endif
    std::puts("idle loop tests passed");
    return 0;
}
