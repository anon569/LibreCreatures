#include "urge.hpp"

#include "personality.hpp"

namespace creatures1::creatures::speech {

namespace {

constexpr std::size_t kPainDrive = 0;
constexpr std::size_t kLonelinessDrive = 7;
constexpr int kHandCategory = 1;  // slot 0x11, "hand"
constexpr int kRiseFloor = 0x10;

}  // namespace

int urge_threshold(const UrgeSettings& settings) {
    int threshold = kUrgeThreshold;
    switch (settings.talkativeness) {
    case Talkativeness::quiet:
        threshold = kQuietThreshold;
        break;
    case Talkativeness::chatty:
        threshold = kChattyThreshold;
        break;
    case Talkativeness::normal:
        break;
    }
    return settings.talk_trait == 0
               ? threshold
               : apply_talk_trait(threshold, settings.talk_trait);
}

int urge_cooldown(const UrgeSettings& settings) {
    int cooldown = kCooldownUpdates;
    switch (settings.talkativeness) {
    case Talkativeness::quiet:
        cooldown = kQuietCooldownUpdates;
        break;
    case Talkativeness::chatty:
        cooldown = kChattyCooldownUpdates;
        break;
    case Talkativeness::normal:
        break;
    }
    return settings.talk_trait == 0
               ? cooldown
               : apply_talk_trait(cooldown, settings.talk_trait);
}

int urge_gain(const SpeechSnapshot& snapshot, const PlannerMemory& memory,
              const UrgeState& state, const UrgeEvents& events) {
    if (snapshot.asleep || snapshot.dead) {
        return 0;
    }
    int gain = 0;

    // A pressing drive: up to 23 an update at full strength.  The urge
    // settles at sixteen times its gain, so at the normal threshold a drive
    // held above about 0xc0 makes the creature speak again after each
    // pause, a weaker one only with something else.
    const std::size_t dominant = dominant_drive(snapshot);
    const int level = snapshot.drives[dominant];
    if (level >= kPressingDrive) {
        gain += (level - kPressingDrive) >> 3;
    }

    if (memory.valid) {
        // A drive that jumped since the last update; pain counts four
        // times as much as the others, so a hard blow speaks at once.
        for (std::size_t drive = 0; drive < kDriveCount; ++drive) {
            const int rise = static_cast<int>(snapshot.drives[drive]) -
                             memory.drives[drive];
            if (rise >= kRiseFloor) {
                gain += drive == kPainDrive ? rise * 2 : rise / 2;
            }
        }
        // Reward or punishment arriving.
        if (snapshot.reinforcement_known) {
            const int reward_rise =
                static_cast<int>(snapshot.reward) - memory.reward;
            const int punishment_rise =
                static_cast<int>(snapshot.punishment) - memory.punishment;
            if (reward_rise >= kRiseFloor) {
                gain += reward_rise;
            }
            if (punishment_rise >= kRiseFloor) {
                gain += punishment_rise;
            }
        }
    }

    // A creature or the hand newly attended.
    const int attended = snapshot.attended_category;
    if (attended != state.last_attended &&
        (is_creature_category(attended) || attended == kHandCategory)) {
        gain += kNewCompanyGain;
    }
    if (events.heard_own_name) {
        gain += kOwnNameGain;
    }

    // Nobody to hear it: half, unless it is lonely and calling out.
    if (events.listeners == 0 && dominant != kLonelinessDrive) {
        gain /= 2;
    }
    return gain;
}

bool step_urge(UrgeState& state, const SpeechSnapshot& snapshot,
               const PlannerMemory& memory, const UrgeEvents& events,
               const UrgeSettings& settings) {
    ++state.updates;
    if (snapshot.asleep || snapshot.dead) {
        state.urge = 0;
        state.last_attended = snapshot.attended_category;
        return false;
    }
    const int gain = urge_gain(snapshot, memory, state, events);
    state.last_attended = snapshot.attended_category;
    state.urge = state.urge - (state.urge >> 4) + gain;
    if (state.cooldown > 0) {
        --state.cooldown;
        return false;
    }
    return state.urge >= urge_threshold(settings);
}

bool worth_saying(const UrgeState& state, const Utterance& planned) {
    if (planned.empty()) {
        return false;
    }
    if (state.last_said.empty() || !planned.same_words(state.last_said)) {
        return true;
    }
    const std::uint32_t since = state.updates - state.last_said_update;
    return since >= static_cast<std::uint32_t>(kRepeatUpdates) ||
           planned.score >= state.last_said.score + kRepeatScoreRise;
}

void accept_utterance(UrgeState& state, const Utterance& said,
                      const UrgeSettings& settings) {
    state.last_said = said;
    state.last_said_update = state.updates;
    state.urge = 0;
    state.cooldown = urge_cooldown(settings);
}

void decline_utterance(UrgeState& state) {
    state.urge /= 2;
}

void note_native_speech(UrgeState& state, const UrgeSettings& settings) {
    state.urge = 0;
    if (state.cooldown < urge_cooldown(settings)) {
        state.cooldown = urge_cooldown(settings);
    }
}

}  // namespace creatures1::creatures::speech
