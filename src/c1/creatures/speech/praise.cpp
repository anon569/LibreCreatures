#include "praise.hpp"

#include <algorithm>

namespace creatures1::creatures::speech {

void open_praise_window(PraiseWindow& window, const Utterance& said) {
    window.slots.clear();
    for (const PlannedWord& word : said.words) {
        if (word.slot < kSpokenWordCount &&
            std::find(window.slots.begin(), window.slots.end(), word.slot) ==
                window.slots.end()) {
            window.slots.push_back(word.slot);
        }
    }
    window.updates_left = window.slots.empty() ? 0 : kPraiseUpdates;
    window.fresh = true;
}

Feedback feedback(const SpeechSnapshot& snapshot, const PlannerMemory& memory) {
    if (!memory.valid || !snapshot.reinforcement_known) {
        return Feedback::none;
    }
    if (snapshot.punishment >= kSignalLevel &&
        snapshot.punishment >= memory.punishment + kSignalRise) {
        return Feedback::scold;
    }
    if (snapshot.reward >= kSignalLevel &&
        snapshot.reward >= memory.reward + kSignalRise) {
        return Feedback::praise;
    }
    return Feedback::none;
}

Feedback step_praise_window(PraiseWindow& window, const SpeechSnapshot& snapshot,
                            const PlannerMemory& memory) {
    if (!window.open()) {
        return Feedback::none;
    }
    if (window.fresh) {
        window.fresh = false;
        return Feedback::none;
    }
    Feedback reaction = feedback(snapshot, memory);
    if (reaction == Feedback::praise && (snapshot.asleep || snapshot.dead)) {
        reaction = Feedback::none;
    }
    if (reaction == Feedback::none) {
        --window.updates_left;
    } else {
        window.updates_left = 0;
    }
    return reaction;
}

bool is_parent(std::uint32_t speaker, std::uint32_t mother,
               std::uint32_t father) {
    return speaker != 0 &&
           ((mother != 0 && speaker == mother) ||
            (father != 0 && speaker == father));
}

}  // namespace creatures1::creatures::speech
