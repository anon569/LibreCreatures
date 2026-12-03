#pragma once

#include "planner.hpp"
#include "snapshot.hpp"
#include "speech_types.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace creatures1::objects {
class Object;
}

namespace creatures1::creatures {
class Creature;
}

namespace creatures1::creatures::speech {

// Creatures talking among themselves (extension rows 5 and 6): what was
// said lately, where and by whom, so that creatures in earshot can take
// turns, answer a question, correct a word, or follow a request.
//
// The board lives in memory for the running world only; it is never saved.

// The native speech range (queue_events_in_speech_range): a sound at
// (source_x, source_y) reaches a creature whose feet are at (foot_x,
// foot_y) when it is less than 500 to either side, and between 200 above
// and 32 below the feet.
bool within_earshot(int source_x, int source_y, int foot_x, int foot_y);

// Where a creature's voice comes from and where it stands.
struct Earshot {
    int source_x = 0;
    int source_y = 0;
    int foot_x = 0;
    int foot_y = 0;
};

enum class SentenceKind : std::uint8_t {
    statement,  // anything said (rows 1-3); others may correct a word of it
    question,   // "what", asked of one creature (row 5)
    reply,      // an answer or a correction: nothing answers a reply
    request,    // a verb and an object for others to follow (row 6)
};

const char* sentence_kind_name(SentenceKind kind);

// One word of a sentence, as the speaker knows it.
struct BoardWord {
    std::uint8_t slot = 0;
    std::uint8_t strength = 0;  // the speaker's reinforcement of the word
    std::array<char, 25> text{};  // the speaker's recognized word
    // Row 9: the word was said as this creature's name (the text is the
    // name), 0 when it was the slot's own word.
    std::uint32_t name_of = 0;
};

struct BoardSentence {
    std::uint32_t serial = 0;
    std::uint32_t tick = 0;
    std::uint32_t speaker = 0;    // the speaker's moniker
    std::uint32_t addressee = 0;  // a question's addressee, 0 for none
    SentenceKind kind = SentenceKind::statement;
    int source_x = 0;
    int source_y = 0;
    std::vector<BoardWord> words;
    bool replied = false;  // one reply to a sentence at most
};

// Timing, in world ticks (about 11 a second at normal speed).
constexpr std::uint32_t kFloorTicks = 24;   // one speaker at a time
constexpr std::uint32_t kMinReplyTicks = 8;  // let the speaker finish
constexpr std::uint32_t kReplyTicks = 48;   // how long a reply may come
constexpr std::uint32_t kKeepTicks = 96;    // then the board forgets
constexpr std::size_t kBoardCapacity = 32;

class SpeechBoard {
public:
    // Adds a sentence said at `now`; returns its serial.
    std::uint32_t post(BoardSentence sentence, std::uint32_t now);
    // Forgets old sentences.  A clock that went back (a world was loaded)
    // empties the board.
    void expire(std::uint32_t now);
    void clear();

    std::vector<BoardSentence>& sentences() { return sentences_; }
    const std::vector<BoardSentence>& sentences() const { return sentences_; }
    std::uint32_t last_serial() const { return next_serial_ - 1; }

    // Whether a creature other than `self` has spoken within the last
    // kFloorTicks where a creature standing at `self` hears it.
    bool floor_taken(std::uint32_t self, const Earshot& self_position,
                     std::uint32_t now) const;

private:
    std::vector<BoardSentence> sentences_;
    std::uint32_t next_serial_ = 1;
    std::uint32_t last_tick_ = 0;
};

// The same word, as native compares words (without regard to case); an
// empty word is never the same.
bool same_word(const char* a, const char* b);

// Row 11: a creature (or the hand, kHandMoniker) it greeted, or talked
// with, and when or how often.
struct Acquaintance {
    std::uint32_t moniker = 0;
    std::uint32_t value = 0;
};
constexpr std::size_t kAcquaintanceCount = 8;
constexpr std::uint32_t kHandMoniker = 1;  // no creature's moniker

// What a creature remembers of the conversation (SpeechState keeps it).
struct ConversationMemory {
    std::uint32_t seen_serial = 0;      // board sentences it has looked at
    std::uint32_t asked = 0;            // the creature it last asked
    std::uint32_t asked_update = 0;     // the urge update it asked at
    bool has_asked = false;
    // Row 11: whom it greeted, at which urge update; and how many
    // questions and answers it shared with whom.
    std::array<Acquaintance, kAcquaintanceCount> greeted{};
    std::array<Acquaintance, kAcquaintanceCount> talked{};
};

constexpr std::uint32_t kAskAgainUpdates = 150;  // about 54 s

// Row 5: whether the urge asks the creature it attends to "what" instead
// of saying `planned`.  It asks when the other creature is awake and in
// earshot, it has not asked that one lately, and nothing more pressing is
// on its mind: the planned sentence is empty or content, or it is about
// boredom or loneliness.
bool should_ask(const SpeechSnapshot& snapshot, const Utterance& planned,
                const ConversationMemory& memory, std::uint32_t other,
                std::uint32_t update);

// The question: "what".
Utterance plan_question();

// --- Row 11: the second page's words in conversation -----------------------

// Greeting again only after this many urge updates without one (about
// four minutes).
constexpr std::uint32_t kGreetAgainUpdates = 700;
// A buddy: the one it shared most questions and answers with, at least
// this many.
constexpr std::uint32_t kBuddyTalks = 4;

// Whether the urge greets `other` ("hello Bob"): it has not greeted that
// one for kGreetAgainUpdates, and nothing more pressing is on its mind (as
// should_ask).
bool should_greet(const SpeechSnapshot& snapshot, const Utterance& planned,
                  const ConversationMemory& memory, std::uint32_t other,
                  std::uint32_t update);
void note_greeting(ConversationMemory& memory, std::uint32_t other,
                   std::uint32_t update);

// One more question or answer shared with `other`.
void note_talk(ConversationMemory& memory, std::uint32_t other);
// The buddy, 0 for none.
std::uint32_t buddy_of(const ConversationMemory& memory);

// "hello <who>", and "buddy" or "baby" after it (`about`, 0 for neither).
// `category` is the attention category of the one greeted.
Utterance plan_greeting(int category, std::size_t about);

// "who", asked of a creature whose name it does not know.
Utterance plan_who_question();
// Whether, hungry and attending to another creature rather than food, it
// asks "where food".
bool should_ask_where(const SpeechSnapshot& snapshot);
Utterance plan_where_question();

// The answers: its own name to "who"; to "where <object>" the object and
// "left" or "right" (`direction` < 0 or > 0), nothing when it does not know.
Utterance plan_name_answer();
Utterance plan_where_answer(int category, int direction);
// The object a "where" question asks about, -1 when it is not one.
int where_question_category(const BoardSentence& sentence);
bool is_who_question(const BoardSentence& sentence);

// Row 5: a word of `sentence` that `listener` would correct: one the
// speaker babbles (reinforcement below kKnownWord) and the listener knows
// for sure (kSureWord or more) as the very same word (`same_text[slot]`),
// so the correction only sharpens the speaker's pronunciation.  The
// creature's own name is never corrected.  -1 for none.
int correction_slot(const BoardSentence& sentence,
                    const SpeechSnapshot& listener,
                    const std::array<bool, kSpokenWordCount>& same_text);

// The correction: the one word, said clearly.
Utterance plan_correction(int slot);

// Row 6: the words of a request that `listener` follows: the verb and the
// object, each only if the listener knows it (kKnownWord or more) as the
// same word.  Empty unless a verb remains; "yes" and "no" never pass (they
// would reward or punish the listener).
std::vector<std::uint8_t> request_slots(
    const BoardSentence& sentence, const SpeechSnapshot& listener,
    const std::array<bool, kSpokenWordCount>& same_text);

// Row 6: whether a sentence the creature says is a request: a verb (other
// than "what" or "why") and an object.
bool is_request(const Utterance& utterance);

// What the conversation rows need from the running world.
class SpeechWorld {
public:
    virtual ~SpeechWorld() = default;
    virtual SpeechBoard& board() = 0;
    virtual std::uint32_t now() const = 0;
    virtual Earshot earshot(const Creature& creature) const = 0;
    // The creature an object is, nullptr when it is not one.
    virtual Creature* creature_for_object(const objects::Object& object) = 0;
    // The living creature with this moniker, nullptr when there is none.
    virtual Creature* creature_by_moniker(std::uint32_t moniker) = 0;
    // Row 6: `listener` hears `words` from `speaker` as the native word
    // handler hears a creature (process_heard_words).
    virtual void hear_request(Creature& listener, Creature& speaker,
                              const std::string& words) {
        (void)listener;
        (void)speaker;
        (void)words;
    }
    // Row 11: which way from `from` the object `knower` attends to is:
    // -1 left, 1 right, 0 when it attends to nothing.
    virtual int direction_to_attended(const Creature& from,
                                      const Creature& knower) {
        (void)from;
        (void)knower;
        return 0;
    }
};

}  // namespace creatures1::creatures::speech
