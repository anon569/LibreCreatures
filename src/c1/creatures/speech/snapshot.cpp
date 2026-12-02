#include "snapshot.hpp"

#include "reinforcement_signal.hpp"

#include "../../common/extensions.hpp"

#include "../../brain/brain.hpp"
#include "../creature.hpp"

namespace creatures1::creatures::speech {

std::size_t dominant_drive(const SpeechSnapshot& snapshot) {
    std::size_t best = 0;
    for (std::size_t i = 1; i < snapshot.drives.size(); ++i) {
        if (snapshot.drives[best] < snapshot.drives[i]) {
            best = i;
        }
    }
    return best;
}

SpeechSnapshot take_speech_snapshot(const Creature& creature,
                                    int attended_category) {
    SpeechSnapshot snapshot;
    const auto& drives = creature.control_state().goal_direction_drive_levels;
    for (std::size_t i = 0; i < kDriveCount; ++i) {
        snapshot.drives[i] = drives[i];
    }
    const int action = static_cast<int>(
        static_cast<std::int8_t>(creature.selected_action_id() & 0xffu));
    snapshot.action = action >= 0 && action < 16 ? action : -1;
    snapshot.attended_category =
        attended_category >= 0 &&
                attended_category < static_cast<int>(kCategoryCount)
            ? attended_category
            : -1;
    snapshot.asleep = creature.is_asleep();
    snapshot.dead = creature.is_dead();
    for (std::size_t i = 0; i < kWordCount; ++i) {
        snapshot.word_strength[i] = static_cast<std::uint8_t>(
            creature.learned_word_record(i).reinforcement & 0xffu);
    }
    if (LC_EXT(11)) {
        // Row 11: the second page's words, babbled from birth.
        snapshot.extra_words = true;
        for (std::size_t i = kWordCount; i < kSpokenWordCount; ++i) {
            const LearnedWordRecord* record = creature.word_record(i);
            if (record == nullptr) {
                snapshot.extra_words = false;
                break;
            }
            snapshot.word_strength[i] =
                static_cast<std::uint8_t>(record->reinforcement & 0xffu);
        }
    }
    const auto& weights = creature.goal_direction_weight_matrix();
    for (std::size_t category = 0; category < kCategoryCount; ++category) {
        for (std::size_t drive = 0; drive < kDriveCount; ++drive) {
            snapshot.goal_weights[category][drive] = weights[category][drive];
        }
    }
    if (const brain::Brain* brain = creature.brain()) {
        const brain::Lobe& decision = brain->lobe(static_cast<std::uint32_t>(
            brain::StandardLobeIndex::decision));
        const ReinforcementChannels channels =
            identify_reinforcement_channels(decision);
        if (channels.known()) {
            snapshot.reinforcement_known = true;
            snapshot.reward = channel_level(decision, channels.reward);
            snapshot.punishment = channel_level(decision, channels.punishment);
        }
    }
    return snapshot;
}

}  // namespace creatures1::creatures::speech
