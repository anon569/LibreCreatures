#pragma once

#include "snapshot.hpp"
#include "speech_types.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace creatures1::creatures::speech {

// The speech planner (extension row 2): what a creature says.  A pure
// function of a snapshot, so every rule here is a table test.
//
// Every sentence uses the creature's own learned words, in the native word
// order (<name> <verb> <object>, or <verb> <object> when addressing), and
// is pronounced as the creature pronounces each word (its response word):
// an untaught creature still babbles.  At a native occasion the sentence
// keeps every word the native phrase would have had and adds to it, so
// nothing a player could read from native speech is lost.

// Which native phrase an occasion would have said.
enum class NativeForm : std::uint8_t {
    none,    // the extension's own occasion (the urge)
    drive,   // SpeakDominantDrivePhrase: the strongest drive
    action,  // SpeakActionPhrase: what it is doing
};

enum class Frame : std::uint8_t {
    none,
    content,   // no drive is pressing: "<name> yes", as native
    need,      // a drive: "<name> hungry food"
    address,   // to a creature: "come Norn", "scared Grendel"
    intent,    // what it is doing: "<name> push toy"
    reaction,  // to reward, punishment or sudden pain: "yes", "no", "pain"
    answer,    // to what the hand said (row 3): "yes hungry", "what"
    question,  // to another creature (row 5): "what"
    correction,  // a word another creature babbled, said clearly (row 5)
    recall,    // something that happened to it, told later (row 12)
    dream,     // words thought in its sleep (row 13): "Bob scared"
};

const char* frame_name(Frame frame);

struct PlannedWord {
    std::uint8_t slot = 0;      // learned-word record
    std::uint8_t priority = 0;  // the lowest goes first when it is too long
    // The word names the creature or object the speaker attends to (the
    // feared creature, the target of what it is doing).
    bool attended = false;
    // Row 9: said as this creature's name (its moniker) instead of the
    // word of the slot; 0 for the word itself.
    std::uint32_t name_of = 0;
};

struct Utterance {
    Frame frame = Frame::none;
    std::vector<PlannedWord> words;
    int drive = -1;            // the drive it is about, -1 for none
    int object_category = -1;  // the object it names, -1 for none
    bool from_experience = false;  // the object came from its own
                                   // goal-direction weights
    int score = 0;             // how much it matters (0..255)

    bool empty() const { return words.empty(); }
    // The same sentence (same words in the same order).
    bool same_words(const Utterance& other) const;
};

// What the planner remembers between calls (SpeechState keeps it).
struct PlannerMemory {
    bool valid = false;  // false until one snapshot has been seen
    std::array<std::uint8_t, kDriveCount> drives{};
    std::uint8_t reward = 0;
    std::uint8_t punishment = 0;
    int last_spoken_action = -1;
};

struct PlanRequest {
    Occasion occasion = Occasion::urge;
    NativeForm form = NativeForm::none;
    // The creature's own kind as an attention category (the native lonely
    // and crowded phrases name it: "come Norn").
    int own_category = -1;
};

// Thresholds of the plan (docs/extensions.md, row 2).
constexpr std::uint8_t kPressingDrive = 0x40;   // native: below it, "yes"
constexpr std::uint8_t kUrgentDrive = 0xa0;     // the feeling said twice
constexpr std::uint8_t kKnownWord = 0x50;       // native: pronounced right
                                                // from here on
constexpr std::uint8_t kSureWord = 0xa0;        // native: said exactly as
                                                // heard from here on
constexpr std::int32_t kExperienceWeight = 8;   // a goal weight that counts
constexpr std::uint8_t kPainJump = 0x30;
constexpr std::uint8_t kSignalRise = 0x18;
constexpr std::uint8_t kSignalLevel = 0x30;

// The native action-phrase tables (creature.cpp, 00454304/00454314): the
// word an action is said with (0xff: none), and whether it names its
// target.
std::uint8_t action_word_slot(int action);
bool action_names_target(int action);

// Attention categories that are creatures (Norn, Grendel).
bool is_creature_category(int category);

// The kind of object that has relieved `drive` most, from the creature's
// own goal-direction weights; -1 when nothing has yet.
int best_reliever(const SpeechSnapshot& snapshot, std::size_t drive);

Utterance plan_need(const SpeechSnapshot& snapshot, const PlanRequest& request);
Utterance plan_intent(const SpeechSnapshot& snapshot);
Utterance plan_reaction(const SpeechSnapshot& snapshot,
                        const PlannerMemory& memory);

// The sentence for one occasion.  Native occasions always give a sentence
// (as the native phrase always speaks); the urge may give none.
Utterance plan_utterance(const SpeechSnapshot& snapshot,
                         const PlannerMemory& memory,
                         const PlanRequest& request);

// What the creature made of a sentence the hand said (row 3): the word slot
// each word matched, in order, -1 for a word it does not know.  Words that
// name another creature (row 4) are left out.
struct HeardSentence {
    std::vector<int> slots;
};

// Drops one closing "?" from a heard word ("hungry?" -> "hungry") so a
// question matches the word; a lone "?" stays.  True when it dropped one.
bool trim_question_mark(char* word);

// The answer to a sentence the hand said; empty when it says nothing.
// - A feeling word ("hungry", "Fred scared"): "yes <feeling>" when that
//   drive is pressing, "no" when not, "what" when the creature hardly knows
//   the word, so a player can tell whether it was taught.
// - A command: "what" when it understood none of it (an unknown word or
//   one it hardly knows), the words it did understand when it understood
//   part; when it understood all of it, the command back as confirmation
//   only when `confirm` (the caller makes that rare: players repeat
//   commands).
// - Only its name: "yes".
// "yes", "no" (reward and punishment), "what" (native answers it) and
// "why" (the Say Need script speaks) get no answer.
Utterance plan_answer(const SpeechSnapshot& snapshot,
                      const HeardSentence& heard, bool confirm);

// The text: each word's response word, joined by spaces, words dropped
// lowest priority first (the later of equals first) until it fits in
// `limit` bytes (native cuts phrases at 24).  Words that are dropped are
// removed from `utterance`, so the teaching plan names only what was said.
// A word with a name (row 9) says `names(name_of)` when that gives text,
// its slot's word otherwise.
using NameText = std::function<const char*(std::uint32_t)>;
std::string render_utterance(Utterance& utterance,
                             const std::array<const char*, kSpokenWordCount>& words,
                             std::size_t limit = 24,
                             const NameText& names = {});

// Which words the speech teaches listeners (native event 7, argument: the
// word slot).  The name is taught as the creature's own kind word (slot
// 0x10 + own category), queued before the voice, as native's action phrase
// does.  `teach_all` keeps native's rule (every word said); otherwise only
// words the speaker knows for sure (reinforcement >= kSureWord), so more
// speech does not spread babble or wear down taught words.  A word said as
// a name (row 9) teaches nothing: the word of its slot was not said.
struct TeachEvent {
    std::uint32_t slot = 0;
    bool before_voice = false;
};
std::vector<TeachEvent> plan_teaching(const Utterance& utterance,
                                      const SpeechSnapshot& snapshot,
                                      int own_category, bool teach_all);

}  // namespace creatures1::creatures::speech
