#include "conversation.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace creatures1::creatures::speech {

namespace {

constexpr std::size_t kBoredom = 10;
constexpr std::size_t kLoneliness = 7;
constexpr std::size_t kHunger = 2;
constexpr std::uint8_t kVerbWhy = 8;
constexpr std::uint8_t kVerbLeft = 0x0a;
constexpr std::uint8_t kVerbRight = 0x0b;
constexpr int kFoodCategory = 6;

bool is_verb(std::uint8_t slot) {
    return (slot < kNameSlot && slot != kVerbWhy) || slot == kLookSlot;
}

bool is_object(std::uint8_t slot) {
    return slot >= kFirstNounSlot && slot <= kLastNounSlot;
}

// Whether nothing more pressing than a word to another is on its mind.
bool at_leisure(const Utterance& planned) {
    if (planned.empty() || planned.frame == Frame::content) {
        return true;
    }
    return planned.frame == Frame::need || planned.frame == Frame::address
               ? planned.drive == static_cast<int>(kBoredom) ||
                     planned.drive == static_cast<int>(kLoneliness)
               : false;
}

Acquaintance* find(std::array<Acquaintance, kAcquaintanceCount>& list,
                   std::uint32_t moniker) {
    for (Acquaintance& a : list) {
        if (a.moniker == moniker) {
            return &a;
        }
    }
    return nullptr;
}

void word(Utterance& u, std::size_t slot, std::uint8_t priority) {
    u.words.push_back({static_cast<std::uint8_t>(slot), priority});
}

}  // namespace

bool within_earshot(int source_x, int source_y, int foot_x, int foot_y) {
    return std::abs(source_x - foot_x) < 500 && source_y > foot_y - 200 &&
           source_y < foot_y + 32;
}

const char* sentence_kind_name(SentenceKind kind) {
    switch (kind) {
    case SentenceKind::statement:
        return "statement";
    case SentenceKind::question:
        return "question";
    case SentenceKind::reply:
        return "reply";
    case SentenceKind::request:
        return "request";
    }
    return "?";
}

std::uint32_t SpeechBoard::post(BoardSentence sentence, std::uint32_t now) {
    expire(now);
    sentence.serial = next_serial_++;
    sentence.tick = now;
    if (sentences_.size() >= kBoardCapacity) {
        sentences_.erase(sentences_.begin());
    }
    sentences_.push_back(std::move(sentence));
    return next_serial_ - 1;
}

void SpeechBoard::expire(std::uint32_t now) {
    if (now < last_tick_) {
        sentences_.clear();
    }
    last_tick_ = now;
    sentences_.erase(
        std::remove_if(sentences_.begin(), sentences_.end(),
                       [&](const BoardSentence& s) {
                           return now - s.tick > kKeepTicks;
                       }),
        sentences_.end());
}

void SpeechBoard::clear() {
    sentences_.clear();
    last_tick_ = 0;
}

bool SpeechBoard::floor_taken(std::uint32_t self, const Earshot& position,
                              std::uint32_t now) const {
    for (const BoardSentence& s : sentences_) {
        if (s.speaker != self && now - s.tick < kFloorTicks &&
            within_earshot(s.source_x, s.source_y, position.foot_x,
                           position.foot_y)) {
            return true;
        }
    }
    return false;
}

bool same_word(const char* a, const char* b) {
    if (a == nullptr || b == nullptr || *a == '\0') {
        return false;
    }
    for (;; ++a, ++b) {
        const int x = std::tolower(static_cast<unsigned char>(*a));
        const int y = std::tolower(static_cast<unsigned char>(*b));
        if (x != y) {
            return false;
        }
        if (x == 0) {
            return true;
        }
    }
}

bool should_ask(const SpeechSnapshot& snapshot, const Utterance& planned,
                const ConversationMemory& memory, std::uint32_t other,
                std::uint32_t update) {
    if (other == 0 || snapshot.asleep || snapshot.dead) {
        return false;
    }
    if (memory.has_asked && memory.asked == other &&
        update - memory.asked_update < kAskAgainUpdates) {
        return false;
    }
    return at_leisure(planned);
}

Utterance plan_question() {
    Utterance u;
    u.frame = Frame::question;
    u.words.push_back({static_cast<std::uint8_t>(kWhatSlot), 6});
    u.score = 0x40;
    return u;
}

bool should_greet(const SpeechSnapshot& snapshot, const Utterance& planned,
                  const ConversationMemory& memory, std::uint32_t other,
                  std::uint32_t update) {
    if (!snapshot.extra_words || other == 0 || snapshot.asleep ||
        snapshot.dead || !at_leisure(planned)) {
        return false;
    }
    for (const Acquaintance& a : memory.greeted) {
        if (a.moniker == other) {
            return update - a.value >= kGreetAgainUpdates;
        }
    }
    return true;
}

void note_greeting(ConversationMemory& memory, std::uint32_t other,
                   std::uint32_t update) {
    Acquaintance* entry = find(memory.greeted, other);
    if (entry == nullptr) {
        // The one greeted longest ago makes room.
        entry = &memory.greeted[0];
        for (Acquaintance& a : memory.greeted) {
            if (a.moniker == 0) {
                entry = &a;
                break;
            }
            if (update - a.value > update - entry->value) {
                entry = &a;
            }
        }
    }
    entry->moniker = other;
    entry->value = update;
}

void note_talk(ConversationMemory& memory, std::uint32_t other) {
    if (other == 0 || other == kHandMoniker) {
        return;
    }
    Acquaintance* entry = find(memory.talked, other);
    if (entry == nullptr) {
        // The one talked with least makes room.
        entry = &memory.talked[0];
        for (Acquaintance& a : memory.talked) {
            if (a.value < entry->value) {
                entry = &a;
            }
        }
        entry->moniker = other;
        entry->value = 0;
    }
    ++entry->value;
}

std::uint32_t buddy_of(const ConversationMemory& memory) {
    const Acquaintance* best = nullptr;
    for (const Acquaintance& a : memory.talked) {
        if (a.moniker != 0 && a.value >= kBuddyTalks &&
            (best == nullptr || a.value > best->value)) {
            best = &a;
        }
    }
    return best == nullptr ? 0 : best->moniker;
}

Utterance plan_greeting(int category, std::size_t about) {
    Utterance u;
    if (category <= 0 || category >= static_cast<int>(kCategoryCount)) {
        return u;
    }
    u.frame = Frame::address;
    u.score = 0x40;
    word(u, kHelloSlot, 6);
    word(u, category_word_slot(static_cast<std::size_t>(category)), 5);
    u.words.back().attended = true;
    u.object_category = category;
    if (about == kBuddySlot || about == kBabySlot) {
        word(u, about, 2);
    }
    return u;
}

Utterance plan_who_question() {
    Utterance u;
    u.frame = Frame::question;
    u.score = 0x40;
    word(u, kWhoSlot, 6);
    return u;
}

bool should_ask_where(const SpeechSnapshot& snapshot) {
    return snapshot.extra_words && !snapshot.asleep && !snapshot.dead &&
           dominant_drive(snapshot) == kHunger &&
           snapshot.drives[kHunger] >= kPressingDrive &&
           snapshot.attended_category != kFoodCategory;
}

Utterance plan_where_question() {
    Utterance u;
    u.frame = Frame::question;
    u.score = 0x40;
    u.drive = static_cast<int>(kHunger);
    u.object_category = kFoodCategory;
    word(u, kWhereSlot, 6);
    word(u, category_word_slot(kFoodCategory), 5);
    return u;
}

Utterance plan_name_answer() {
    Utterance u;
    u.frame = Frame::answer;
    u.score = 0x40;
    word(u, kNameSlot, 6);
    return u;
}

Utterance plan_where_answer(int category, int direction) {
    Utterance u;
    if (direction == 0 || category <= 0 ||
        category >= static_cast<int>(kCategoryCount)) {
        return u;
    }
    u.frame = Frame::answer;
    u.score = 0x40;
    u.object_category = category;
    word(u, category_word_slot(static_cast<std::size_t>(category)), 5);
    word(u, direction < 0 ? kVerbLeft : kVerbRight, 6);
    return u;
}

int where_question_category(const BoardSentence& sentence) {
    if (sentence.kind != SentenceKind::question) {
        return -1;
    }
    bool where = false;
    for (const BoardWord& w : sentence.words) {
        if (w.slot == kWhereSlot) {
            where = true;
        } else if (where && is_object(w.slot) && w.name_of == 0) {
            return static_cast<int>(w.slot - kNameSlot);
        }
    }
    return -1;
}

bool is_who_question(const BoardSentence& sentence) {
    if (sentence.kind != SentenceKind::question) {
        return false;
    }
    for (const BoardWord& w : sentence.words) {
        if (w.slot == kWhoSlot) {
            return true;
        }
    }
    return false;
}

int correction_slot(const BoardSentence& sentence,
                    const SpeechSnapshot& listener,
                    const std::array<bool, kSpokenWordCount>& same_text) {
    if (sentence.kind == SentenceKind::reply || sentence.replied) {
        return -1;
    }
    for (const BoardWord& word : sentence.words) {
        if (word.slot >= kSpokenWordCount || word.slot == kNameSlot ||
            word.name_of != 0) {
            continue;  // a creature's name is not the slot's word
        }
        if (word.strength < kKnownWord &&
            listener.word_strength[word.slot] >= kSureWord &&
            same_text[word.slot]) {
            return word.slot;
        }
    }
    return -1;
}

Utterance plan_correction(int slot) {
    Utterance u;
    if (slot < 0 || slot >= static_cast<int>(kSpokenWordCount)) {
        return u;
    }
    u.frame = Frame::correction;
    u.words.push_back({static_cast<std::uint8_t>(slot), 6});
    u.score = 0x40;
    return u;
}

std::vector<std::uint8_t> request_slots(
    const BoardSentence& sentence, const SpeechSnapshot& listener,
    const std::array<bool, kSpokenWordCount>& same_text) {
    std::vector<std::uint8_t> slots;
    if (sentence.kind != SentenceKind::request) {
        return slots;
    }
    bool verb = false;
    for (const BoardWord& word : sentence.words) {
        if (word.slot >= kWordCount ||
            !(is_verb(word.slot) || is_object(word.slot))) {
            continue;  // names, feelings, "yes", "no", "what"
        }
        if (listener.word_strength[word.slot] < kKnownWord ||
            !same_text[word.slot]) {
            continue;
        }
        verb = verb || is_verb(word.slot);
        slots.push_back(word.slot);
    }
    if (!verb) {
        slots.clear();
    }
    return slots;
}

bool is_request(const Utterance& utterance) {
    if (utterance.frame != Frame::address) {
        return false;
    }
    bool verb = false;
    bool object = false;
    for (const PlannedWord& word : utterance.words) {
        verb = verb || is_verb(word.slot);
        object = object || is_object(word.slot);
    }
    return verb && object;
}

}  // namespace creatures1::creatures::speech
