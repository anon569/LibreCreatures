#include "conversation.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace creatures1::creatures::speech {

namespace {

constexpr std::size_t kBoredom = 10;
constexpr std::size_t kLoneliness = 7;
constexpr std::uint8_t kVerbWhy = 8;

bool is_verb(std::uint8_t slot) {
    return (slot < kNameSlot && slot != kVerbWhy) || slot == kLookSlot;
}

bool is_object(std::uint8_t slot) {
    return slot >= kFirstNounSlot && slot <= kLastNounSlot;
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
    if (planned.empty() || planned.frame == Frame::content) {
        return true;
    }
    return planned.frame == Frame::need || planned.frame == Frame::address
               ? planned.drive == static_cast<int>(kBoredom) ||
                     planned.drive == static_cast<int>(kLoneliness)
               : false;
}

Utterance plan_question() {
    Utterance u;
    u.frame = Frame::question;
    u.words.push_back({static_cast<std::uint8_t>(kWhatSlot), 6});
    u.score = 0x40;
    return u;
}

int correction_slot(const BoardSentence& sentence,
                    const SpeechSnapshot& listener,
                    const std::array<bool, kWordCount>& same_text) {
    if (sentence.kind == SentenceKind::reply || sentence.replied) {
        return -1;
    }
    for (const BoardWord& word : sentence.words) {
        if (word.slot >= kWordCount || word.slot == kNameSlot ||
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
    if (slot < 0 || slot >= static_cast<int>(kWordCount)) {
        return u;
    }
    u.frame = Frame::correction;
    u.words.push_back({static_cast<std::uint8_t>(slot), 6});
    u.score = 0x40;
    return u;
}

std::vector<std::uint8_t> request_slots(
    const BoardSentence& sentence, const SpeechSnapshot& listener,
    const std::array<bool, kWordCount>& same_text) {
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
