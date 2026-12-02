#include "planner.hpp"

#include <algorithm>
#include <cstring>

namespace creatures1::creatures::speech {

namespace {

// The native action-phrase tables, as creature.cpp has them (recovered at
// 00454304 and 00454314).
constexpr std::array<std::uint8_t, 16> kActionNamesTarget = {
    1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0};
constexpr std::array<std::uint8_t, 16> kActionWordSlots = {
    0x4a, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0x0a, 0x0b, 0xff, 0xff, 0xff, 0xff};

// Native vocabulary slots the frames use.
constexpr std::uint8_t kVerbCome = 4;
constexpr std::uint8_t kVerbRun = 5;
constexpr std::uint8_t kVerbGet = 6;
constexpr int kFoodCategory = 6;  // slot 0x16, "food"
constexpr int kHandCategory = 1;  // slot 0x11, "hand"
constexpr int kToyCategory = 13;     // slot 0x1d, "toy"
constexpr int kBigToyCategory = 14;  // slot 0x1e, "bigtoy"

// Drives, by native index.
constexpr std::size_t kPain = 0;  // its feeling word is native too
constexpr std::size_t kNeedForPleasure = 1;
constexpr std::size_t kHunger = 2;
constexpr std::size_t kLoneliness = 7;
constexpr std::size_t kCrowdedness = 8;
constexpr std::size_t kFear = 9;
constexpr std::size_t kBoredom = 10;
constexpr std::size_t kLastNamedDrive = 12;  // 13..15 are unused drives

// Word priorities: what goes last when a sentence is too long.  A word
// the native phrase would have said outranks every word the plan adds.
constexpr std::uint8_t kAddedRepeat = 0;
constexpr std::uint8_t kAddedWord = 2;
constexpr std::uint8_t kAddedObject = 3;
constexpr std::uint8_t kNativeName = 4;
constexpr std::uint8_t kNativeObject = 5;
constexpr std::uint8_t kNativeVerb = 6;

std::uint8_t slot_of_category(int category) {
    return static_cast<std::uint8_t>(category_word_slot(
        static_cast<std::size_t>(category)));
}

bool known(const SpeechSnapshot& snapshot, std::size_t slot) {
    return snapshot.word_strength[slot] >= kKnownWord;
}

void add(Utterance& u, std::size_t slot, std::uint8_t priority) {
    u.words.push_back({static_cast<std::uint8_t>(slot), priority});
}

}  // namespace

const char* frame_name(Frame frame) {
    switch (frame) {
    case Frame::none:
        return "none";
    case Frame::content:
        return "content";
    case Frame::need:
        return "need";
    case Frame::address:
        return "address";
    case Frame::intent:
        return "intent";
    case Frame::reaction:
        return "reaction";
    case Frame::answer:
        return "answer";
    case Frame::question:
        return "question";
    case Frame::correction:
        return "correction";
    case Frame::recall:
        return "recall";
    case Frame::dream:
        return "dream";
    }
    return "?";
}

bool Utterance::same_words(const Utterance& other) const {
    if (words.size() != other.words.size()) {
        return false;
    }
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (words[i].slot != other.words[i].slot ||
            words[i].name_of != other.words[i].name_of) {
            return false;
        }
    }
    return true;
}

std::uint8_t action_word_slot(int action) {
    return action >= 0 && action < 16
               ? kActionWordSlots[static_cast<std::size_t>(action)]
               : 0xff;
}

bool action_names_target(int action) {
    return action >= 0 && action < 16 &&
           kActionNamesTarget[static_cast<std::size_t>(action)] != 0;
}

bool is_creature_category(int category) {
    // Vocabulary records 0x34 and 0x35, "Norn" and "Grendel".
    return category == 0x24 || category == 0x25;
}

int best_reliever(const SpeechSnapshot& snapshot, std::size_t drive) {
    int best = -1;
    std::int32_t best_weight = kExperienceWeight - 1;
    // Category 0 is the creature itself (its word is the name slot).
    for (std::size_t category = 1; category < kCategoryCount; ++category) {
        const std::int32_t weight = snapshot.goal_weights[category][drive];
        if (weight > best_weight) {
            best_weight = weight;
            best = static_cast<int>(category);
        }
    }
    return best;
}

Utterance plan_need(const SpeechSnapshot& snapshot, const PlanRequest& request) {
    Utterance u;
    const std::size_t drive = dominant_drive(snapshot);
    const std::uint8_t level = snapshot.drives[drive];
    u.drive = static_cast<int>(drive);

    if (level < kPressingDrive) {
        // Native: "<name> yes".
        u.frame = Frame::content;
        u.score = level / 2;
        add(u, kNameSlot, kNativeName);
        add(u, kYesSlot, kNativeVerb);
        return u;
    }

    u.frame = Frame::need;
    u.score = level;
    const std::size_t feeling = kFirstFeelingSlot + drive;
    // The feeling word is native for most drives.  For the others the plan
    // adds it only once the creature has learned to say it: an added word
    // the creature can only babble would tell the player nothing.
    const bool feeling_known = known(snapshot, feeling);
    const bool urgent = level >= kUrgentDrive && drive <= kLastNamedDrive;
    const bool asking = request.occasion == Occasion::script;
    const int reliever = asking && drive <= kLastNamedDrive
                             ? best_reliever(snapshot, drive)
                             : -1;
    const bool attends_creature =
        is_creature_category(snapshot.attended_category);

    // Row 11: "very" says an urgent feeling instead of saying it twice.
    const bool extra = snapshot.extra_words;
    auto add_feeling = [&](std::uint8_t priority) {
        if (priority == kAddedWord && !feeling_known) {
            return;
        }
        if (urgent && extra) {
            add(u, kVerySlot, kAddedRepeat);
        }
        add(u, feeling, priority);
        if (urgent && !extra) {
            add(u, feeling, kAddedRepeat);
        }
    };
    auto add_reliever = [&]() {
        if (reliever >= 0) {
            // Row 11: what it knows it needs: "want food".
            if (extra) {
                add(u, kWantSlot, kAddedWord);
            }
            add(u, slot_of_category(reliever), kAddedObject);
            u.object_category = reliever;
            u.from_experience = true;
        }
    };

    switch (drive) {
    case kLoneliness:
    case kCrowdedness:
        // Native: "come Norn" / "run Norn", naming its own kind.
        u.frame = Frame::address;
        add_feeling(kAddedWord);
        add(u, drive == kLoneliness ? kVerbCome : kVerbRun, kNativeVerb);
        if (request.own_category >= 0 &&
            request.own_category < static_cast<int>(kCategoryCount)) {
            add(u, slot_of_category(request.own_category), kNativeObject);
            u.object_category = request.own_category;
        }
        break;
    case kFear:
        // Native: "<name> run".  Facing a creature, the plan names it:
        // "<name> scared run Grendel".
        add(u, kNameSlot, kNativeName);
        add_feeling(kAddedWord);
        add(u, kVerbRun, kNativeVerb);
        if (attends_creature) {
            u.frame = Frame::address;
            add(u, slot_of_category(snapshot.attended_category), kAddedObject);
            u.words.back().attended = true;
            u.object_category = snapshot.attended_category;
        }
        if (urgent && extra) {
            add(u, kHelpSlot, kAddedObject);  // row 11
        }
        break;
    case kNeedForPleasure:
        // Native: "get yes <name>".
        add(u, kNameSlot, kNativeName);
        add_feeling(kAddedWord);
        add(u, kVerbGet, kNativeVerb);
        add(u, kYesSlot, kNativeObject);
        break;
    case kHunger:
        // Native: "<name> food".  Asking, it names what has fed it before.
        add(u, kNameSlot, kNativeName);
        add_feeling(kAddedWord);
        if (reliever >= 0) {
            add_reliever();
        } else {
            add(u, slot_of_category(kFoodCategory), kNativeObject);
            u.object_category = kFoodCategory;
        }
        break;
    default:
        // Native: "<name> <feeling>" (pain, cold, hot, tired, sleepy,
        // bored, angry, friendly, and the unused drives' words).
        add(u, kNameSlot, kNativeName);
        add_feeling(kNativeVerb);
        if (extra && drive == kBoredom &&
            (snapshot.attended_category == kToyCategory ||
             snapshot.attended_category == kBigToyCategory)) {
            // Row 11: bored, with a toy at hand: "want play".
            add(u, kWantSlot, kAddedWord);
            add(u, kPlaySlot, kAddedObject);
        } else {
            add_reliever();
        }
        if (extra && drive == kPain && urgent) {
            add(u, kHelpSlot, kAddedObject);  // row 11
        }
        break;
    }
    return u;
}

Utterance plan_intent(const SpeechSnapshot& snapshot) {
    Utterance u;
    const std::uint8_t verb = action_word_slot(snapshot.action);
    if (verb == 0xff) {
        return u;  // native says nothing for these actions
    }
    // Native: the verb, the name one time in three, the target one time in
    // three.  The plan always says all three it knows.
    u.frame = Frame::intent;
    u.score = 0x50;
    add(u, kNameSlot, kNativeName);
    add(u, verb, kNativeVerb);
    if (action_names_target(snapshot.action) &&
        snapshot.attended_category >= 0) {
        add(u, slot_of_category(snapshot.attended_category), kNativeObject);
        u.words.back().attended = true;
        u.object_category = snapshot.attended_category;
    }
    return u;
}

Utterance plan_reaction(const SpeechSnapshot& snapshot,
                        const PlannerMemory& memory) {
    Utterance u;
    if (!memory.valid) {
        return u;
    }
    u.frame = Frame::reaction;
    // Row 11: what the reaction is about, when it attends to something.
    const bool extra = snapshot.extra_words;
    const int attended = snapshot.attended_category;
    const bool attends_someone =
        is_creature_category(attended) || attended == kHandCategory;
    const bool attends_thing = attended > 0 && !attends_someone;
    auto add_attended = [&]() {
        add(u, slot_of_category(attended), kAddedObject);
        u.words.back().attended = true;
        u.object_category = attended;
    };
    const int pain_rise =
        static_cast<int>(snapshot.drives[kPain]) - memory.drives[kPain];
    if (pain_rise >= kPainJump) {
        add(u, known(snapshot, kFirstFeelingSlot + kPain)
                   ? kFirstFeelingSlot + kPain
                   : kNoSlot,
            kNativeVerb);
        if (extra && attended > 0) {
            add_attended();  // "pain Grendel": what hurt it
        }
        u.drive = static_cast<int>(kPain);
        u.score = 0xe0;
        return u;
    }
    if (snapshot.reinforcement_known) {
        if (snapshot.punishment >= kSignalLevel &&
            snapshot.punishment >= memory.punishment + kSignalRise) {
            // "hate hand" once the creature can say it, else "no hand";
            // "hate" never goes beside "no", which it could be taken for.
            if (extra && attended > 0) {
                add(u, known(snapshot, kHateSlot) ? kHateSlot : kNoSlot,
                    kNativeVerb);
                add_attended();
            } else {
                add(u, kNoSlot, kNativeVerb);
            }
            u.score = 0xd0;
            return u;
        }
        if (snapshot.reward >= kSignalLevel &&
            snapshot.reward >= memory.reward + kSignalRise) {
            add(u, kYesSlot, kNativeVerb);
            u.score = 0xc0;
            if (!extra) {
                return u;
            }
            const std::size_t drive = dominant_drive(snapshot);
            const bool pressing = snapshot.drives[drive] >= kPressingDrive;
            if (!pressing) {
                // Nothing wanting and just rewarded: "yes Fred happy".
                add(u, kNameSlot, kNativeName);
                add(u, kHappySlot, kAddedWord);
            } else if (attends_someone) {
                add(u, kThanksSlot, kAddedWord);  // "yes thanks hand"
                add_attended();
            } else if (attends_thing) {
                // Still wanting: "yes more food"; else "like food" once the
                // creature can say it ("like" never beside "yes"), or
                // "yes food".
                const bool relieves =
                    drive <= kLastNamedDrive &&
                    snapshot.goal_weights[static_cast<std::size_t>(attended)]
                                         [drive] >= kExperienceWeight;
                if (relieves) {
                    add(u, kMoreSlot, kAddedWord);
                    add_attended();
                } else {
                    if (known(snapshot, kLikeSlot)) {
                        u.words.back().slot =
                            static_cast<std::uint8_t>(kLikeSlot);
                    }
                    add_attended();
                }
            }
            return u;
        }
    }
    return Utterance{};
}

Utterance plan_utterance(const SpeechSnapshot& snapshot,
                         const PlannerMemory& memory,
                         const PlanRequest& request) {
    if (request.form == NativeForm::drive) {
        return plan_need(snapshot, request);
    }
    if (request.form == NativeForm::action) {
        return plan_intent(snapshot);
    }

    // The urge: whatever matters most now.
    Utterance best = plan_reaction(snapshot, memory);
    Utterance need = plan_need(snapshot, request);
    if (need.frame != Frame::content && need.score > best.score) {
        best = need;
    }
    Utterance intent = plan_intent(snapshot);
    if (!intent.empty()) {
        // A new action is worth a word; one already announced is not.
        intent.score = snapshot.action != memory.last_spoken_action ? 0x50 : 0;
        if (intent.score > best.score) {
            best = intent;
        }
    }
    if (best.score <= 0) {
        return Utterance{};
    }
    return best;
}

bool trim_question_mark(char* word) {
    const std::size_t length = word == nullptr ? 0 : std::strlen(word);
    if (length < 2 || word[length - 1] != '?') {
        return false;
    }
    word[length - 1] = '\0';
    return true;
}

Utterance plan_answer(const SpeechSnapshot& snapshot,
                      const HeardSentence& heard, bool confirm) {
    constexpr int kVerbWhy = 8;  // "why": the Say Need script answers
    Utterance u;
    u.frame = Frame::answer;
    if (heard.slots.empty()) {
        return u;
    }

    int feeling = -1;
    bool any_unknown = false;
    bool any_verb = false;
    bool only_name = true;
    std::vector<int> command;  // verbs, "look" and objects, in order
    for (const int slot : heard.slots) {
        if (slot != static_cast<int>(kNameSlot)) {
            only_name = false;
        }
        if (slot < 0) {
            any_unknown = true;
        } else if (slot == static_cast<int>(kYesSlot) ||
                   slot == static_cast<int>(kNoSlot) ||
                   slot == static_cast<int>(kWhatSlot) || slot == kVerbWhy) {
            return u;  // reward, punishment, native "what", Say Need
        } else if (slot >= static_cast<int>(kFirstFeelingSlot) &&
                   slot < static_cast<int>(kFirstFeelingSlot + kDriveCount)) {
            if (feeling < 0) {
                feeling = slot;
            }
        } else if (slot < static_cast<int>(kNameSlot) ||
                   slot == static_cast<int>(kLookSlot)) {
            any_verb = true;
            command.push_back(slot);
        } else if (slot >= static_cast<int>(kFirstNounSlot) &&
                   slot <= static_cast<int>(kLastNounSlot)) {
            command.push_back(slot);
        }
    }

    if (feeling >= 0) {
        // Asked how it feels: the truth, as far as it knows the word.
        const std::size_t drive =
            static_cast<std::size_t>(feeling) - kFirstFeelingSlot;
        u.drive = static_cast<int>(drive);
        if (!known(snapshot, static_cast<std::size_t>(feeling))) {
            add(u, kWhatSlot, kNativeVerb);
            return u;
        }
        const std::uint8_t level = snapshot.drives[drive];
        u.score = level;
        if (level < kPressingDrive) {
            add(u, kNoSlot, kNativeVerb);
            return u;
        }
        const bool urgent = level >= kUrgentDrive && drive <= kLastNamedDrive;
        add(u, kYesSlot, kNativeVerb);
        if (urgent && snapshot.extra_words) {
            add(u, kVerySlot, kAddedRepeat);  // row 11: "yes very hungry"
        }
        add(u, static_cast<std::size_t>(feeling), kNativeObject);
        if (urgent && !snapshot.extra_words) {
            add(u, static_cast<std::size_t>(feeling), kAddedRepeat);
        }
        return u;
    }

    if (any_verb) {
        // A command: show what it made of it.
        std::vector<int> understood;
        for (const int slot : command) {
            if (known(snapshot, static_cast<std::size_t>(slot))) {
                understood.push_back(slot);
            }
        }
        const bool all = !any_unknown && understood.size() == command.size();
        if (all && !confirm) {
            return u;
        }
        // "what" outlasts the rest when the bubble is short of room.
        for (const int slot : understood) {
            add(u, static_cast<std::size_t>(slot), kNativeObject);
        }
        if (!all) {
            add(u, kWhatSlot, kNativeVerb);
        }
        return u;
    }

    if (only_name) {
        add(u, kYesSlot, kNativeVerb);
    }
    return u;
}

std::string render_utterance(Utterance& utterance,
                             const std::array<const char*, kSpokenWordCount>& words,
                             std::size_t limit, const NameText& names) {
    auto text_of = [&](const PlannedWord& word) -> const char* {
        if (word.name_of != 0 && names) {
            const char* name = names(word.name_of);
            if (name != nullptr && *name != '\0') {
                return name;
            }
        }
        const char* text = words[word.slot];
        return text == nullptr ? "" : text;
    };
    // A word the creature has no text for says nothing.
    utterance.words.erase(
        std::remove_if(utterance.words.begin(), utterance.words.end(),
                       [&](const PlannedWord& w) { return *text_of(w) == '\0'; }),
        utterance.words.end());

    auto length = [&]() {
        std::size_t total = 0;
        for (std::size_t i = 0; i < utterance.words.size(); ++i) {
            total += std::strlen(text_of(utterance.words[i])) + (i ? 1 : 0);
        }
        return total;
    };
    while (utterance.words.size() > 1 && length() > limit) {
        std::size_t drop = 0;
        for (std::size_t i = 1; i < utterance.words.size(); ++i) {
            if (utterance.words[i].priority <= utterance.words[drop].priority) {
                drop = i;
            }
        }
        utterance.words.erase(utterance.words.begin() +
                              static_cast<std::ptrdiff_t>(drop));
    }

    std::string text;
    for (std::size_t i = 0; i < utterance.words.size(); ++i) {
        if (i != 0) {
            text += ' ';
        }
        text += text_of(utterance.words[i]);
    }
    if (text.size() > limit) {
        text.resize(limit);
    }
    return text;
}

std::vector<TeachEvent> plan_teaching(const Utterance& utterance,
                                      const SpeechSnapshot& snapshot,
                                      int own_category, bool teach_all) {
    std::vector<TeachEvent> events;
    for (const PlannedWord& word : utterance.words) {
        if (word.name_of != 0) {
            continue;  // said as a name (row 9): not the slot's word
        }
        std::uint32_t slot = word.slot;
        const bool name = slot == kNameSlot;
        if (name) {
            if (own_category < 0 ||
                own_category >= static_cast<int>(kCategoryCount)) {
                continue;
            }
            slot = static_cast<std::uint32_t>(
                category_word_slot(static_cast<std::size_t>(own_category)));
        }
        if (!teach_all && snapshot.word_strength[slot] < kSureWord) {
            continue;
        }
        const bool repeated = std::any_of(
            events.begin(), events.end(),
            [&](const TeachEvent& e) { return e.slot == slot; });
        if (!repeated) {
            events.push_back({slot, name});
        }
    }
    return events;
}

}  // namespace creatures1::creatures::speech
