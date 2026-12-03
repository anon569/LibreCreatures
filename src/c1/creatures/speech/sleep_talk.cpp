#include "sleep_talk.hpp"

#include <algorithm>

namespace creatures1::creatures::speech {

namespace {

constexpr std::size_t kPain = 0;
constexpr std::size_t kTired = 5;
constexpr std::size_t kSleepy = 6;
constexpr std::size_t kFear = 9;
// Drives after "friendly" have no real word ("blib", "wib", "blub").
constexpr std::size_t kLastFeelingDrive = 12;

// Word priorities, as the planner's: the feeling stays longest.
constexpr std::uint8_t kAbout = 5;
constexpr std::uint8_t kFeeling = 6;

void add(Utterance& u, std::size_t slot, std::uint8_t priority,
         std::uint32_t name_of = 0) {
    PlannedWord word;
    word.slot = static_cast<std::uint8_t>(slot);
    word.priority = priority;
    word.name_of = name_of;
    u.words.push_back(word);
}

bool has_category(int category) {
    return category > 0 && category < static_cast<int>(kCategoryCount);
}

// A drive whose feeling word is dreamt of: not tired or sleepy (it is
// asleep already), and not the drives without a real word.
bool dreamt_drive(std::size_t drive) {
    return drive <= kLastFeelingDrive && drive != kTired && drive != kSleepy;
}

bool same_moment(const DayMoment& a, const DayMoment& b) {
    return a.category == b.category && a.moniker == b.moniker &&
           a.feeling == b.feeling;
}

bool same_memory(const Memory& a, const Memory& b) {
    return a.kind == b.kind && a.category == b.category &&
           a.moniker == b.moniker && a.slot == b.slot;
}

void add_about(Utterance& u, int category, std::uint32_t moniker) {
    if (has_category(category)) {
        add(u, category_word_slot(static_cast<std::size_t>(category)), kAbout,
            moniker);
        u.object_category = category;
    }
}

Utterance finish(Utterance u) {
    if (!u.empty()) {
        u.frame = Frame::dream;
        u.score = 0x40;
    }
    return u;
}

}  // namespace

DayMoment notice_day_moment(
    const SpeechSnapshot& snapshot, std::uint32_t attended_moniker,
    const std::array<std::uint8_t, kDriveCount>& at_attention) {
    DayMoment moment;
    if (snapshot.dead || snapshot.asleep ||
        !has_category(snapshot.attended_category)) {
        return moment;
    }
    int feeling = -1;
    int strength = 0;
    for (std::size_t drive = 0; drive < kDriveCount; ++drive) {
        if (dreamt_drive(drive) && snapshot.drives[drive] >= kDayMomentLevel &&
            snapshot.drives[drive] >= at_attention[drive] + kDayMomentRise &&
            snapshot.drives[drive] > strength) {
            feeling = static_cast<int>(drive);
            strength = snapshot.drives[drive];
        }
    }
    if (snapshot.reinforcement_known && snapshot.reward >= kSignalLevel &&
        snapshot.reward > snapshot.punishment &&
        snapshot.reward > strength) {
        feeling = kHappyFeeling;
        strength = snapshot.reward;
    }
    if (feeling < 0) {
        return moment;
    }
    moment.category = snapshot.attended_category;
    moment.moniker =
        is_creature_category(snapshot.attended_category) ? attended_moniker : 0;
    moment.feeling = feeling;
    moment.strength = static_cast<std::uint8_t>(std::min(strength, 0xff));
    return moment;
}

void keep_day_moment(std::vector<DayMoment>& moments, const DayMoment& moment) {
    if (moment.strength == 0) {
        return;
    }
    for (DayMoment& kept : moments) {
        if (same_moment(kept, moment)) {
            kept.strength = std::max(kept.strength, moment.strength);
            return;
        }
    }
    if (moments.size() < kDayMomentLimit) {
        moments.push_back(moment);
        return;
    }
    auto weakest = std::min_element(
        moments.begin(), moments.end(),
        [](const DayMoment& a, const DayMoment& b) {
            return a.strength < b.strength;
        });
    if (weakest->strength < moment.strength) {
        *weakest = moment;
    }
}

Utterance plan_instinct_thought(const DreamedInstinct& instinct,
                                const SpeechSnapshot& snapshot) {
    (void)snapshot;
    Utterance u;
    // Action 0 is doing nothing; native says "look" for it, which a dream
    // of resting is not.
    const std::uint8_t verb =
        instinct.action > 0 ? action_word_slot(instinct.action) : 0xff;
    if (verb != 0xff) {
        add(u, verb, kAbout);
    } else if (instinct.drive >= 0 &&
               dreamt_drive(static_cast<std::size_t>(instinct.drive))) {
        add(u, kFirstFeelingSlot + static_cast<std::size_t>(instinct.drive),
            kAbout);
        u.drive = instinct.drive;
    } else {
        return Utterance{};
    }
    if (instinct.verdict > 0) {
        add(u, kYesSlot, kFeeling);
    } else if (instinct.verdict < 0) {
        add(u, kNoSlot, kFeeling);
    }
    return finish(u);
}

Utterance plan_moment_thought(const DayMoment& moment,
                              const SpeechSnapshot& snapshot) {
    Utterance u;
    add_about(u, moment.category, moment.moniker);
    if (moment.feeling == kHappyFeeling) {
        if (snapshot.extra_words) {
            add(u, kHappySlot, kFeeling);
        }
    } else if (moment.feeling >= 0 &&
               dreamt_drive(static_cast<std::size_t>(moment.feeling))) {
        add(u, kFirstFeelingSlot + static_cast<std::size_t>(moment.feeling),
            kFeeling);
        u.drive = moment.feeling;
    }
    return finish(u);
}

Utterance plan_memory_thought(const Memory& memory,
                              const SpeechSnapshot& snapshot) {
    Utterance u;
    switch (memory.kind) {
    case MemoryKind::hurt:
        add_about(u, memory.category, memory.moniker);
        add(u, kFirstFeelingSlot + kPain, kFeeling);
        u.drive = static_cast<int>(kPain);
        break;
    case MemoryKind::praised:
        add_about(u, memory.category, memory.moniker);
        add(u, kYesSlot, kFeeling);
        break;
    case MemoryKind::scolded:
        add_about(u, memory.category, memory.moniker);
        add(u, kNoSlot, kFeeling);
        break;
    case MemoryKind::frightened:
        add_about(u, memory.category, memory.moniker);
        add(u, kFirstFeelingSlot + kFear, kFeeling);
        u.drive = static_cast<int>(kFear);
        break;
    case MemoryKind::learned:
        if (memory.slot >= kSpokenWordCount || memory.slot == kNameSlot ||
            (memory.slot >= kWordCount && !snapshot.extra_words)) {
            return Utterance{};
        }
        add(u, memory.slot, kAbout);
        add(u, kYesSlot, kFeeling);
        break;
    case MemoryKind::baby:
        if (!snapshot.extra_words) {
            return Utterance{};
        }
        add_about(u, memory.category, memory.moniker);
        add(u, kBabySlot, kFeeling);
        break;
    }
    return finish(u);
}

std::uint32_t first_thought_wait(int urge_pause) {
    return static_cast<std::uint32_t>(std::max(urge_pause, 1)) * 3 / 2;
}

std::uint32_t thought_interval(int urge_pause) {
    return static_cast<std::uint32_t>(std::max(urge_pause, 1)) * 13 / 2;
}

bool step_sleep_talk(SleepTalkState& state, bool asleep, bool dead,
                     int urge_pause, SpeechRandom& random) {
    if (dead || !asleep) {
        if (state.asleep || dead) {
            // Awake again (or gone): the day starts afresh.
            state.day.clear();
            state.dreamt.clear();
        }
        state.asleep = false;
        state.thoughts = 0;
        return false;
    }
    if (!state.asleep) {
        state.asleep = true;
        state.asleep_for = 0;
        state.thoughts = 0;
        state.instinct_thought = false;
        state.dreamt.clear();
        state.next_at = first_thought_wait(urge_pause);
    }
    ++state.asleep_for;
    if (state.thoughts >= kSleepThoughtLimit ||
        state.asleep_for < state.next_at) {
        return false;
    }
    // The next one about an interval later, give or take a quarter.
    const std::uint32_t interval = thought_interval(urge_pause);
    state.next_at = state.asleep_for + interval - interval / 4 +
                    random.below(interval / 2 + 1);
    return true;
}

bool may_think_of_instinct(const SleepTalkState& state) {
    return state.asleep && state.thoughts < kSleepThoughtLimit &&
           !state.instinct_thought;
}

void choose_thought(const SleepTalkState& state,
                    const std::vector<Memory>* memories, int& moment_index,
                    int& memory_index) {
    moment_index = -1;
    memory_index = -1;
    int best = 0;
    for (std::size_t i = 0; i < state.day.size(); ++i) {
        if (state.day[i].strength > best) {
            best = state.day[i].strength;
            moment_index = static_cast<int>(i);
        }
    }
    if (memories == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < memories->size(); ++i) {
        const Memory& memory = (*memories)[i];
        const bool thought = std::any_of(
            state.dreamt.begin(), state.dreamt.end(),
            [&memory](const Memory& m) { return same_memory(m, memory); });
        if (!thought && memory.strength > best) {
            best = memory.strength;
            memory_index = static_cast<int>(i);
            moment_index = -1;
        }
    }
}

}  // namespace creatures1::creatures::speech
