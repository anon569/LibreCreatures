#pragma once

#include "conversation.hpp"
#include "planner.hpp"
#include "speech_store.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace creatures1::creatures::speech {

// Row 9: creatures learn each other's names from how each says its own,
// and then call the creature they mean by its name ("Bob what").  The
// native 80 words never change; the names live in the speech store.

// Learning a name follows native word learning (update_learned_word_record):
// the same name again strengthens it, a different one weakens it, and at
// nothing the new one replaces it.
constexpr std::uint8_t kNameFirstStrength = 0x3c;
constexpr std::uint8_t kNameSameStep = 0x3c;
constexpr std::uint8_t kNameOtherStep = 0x2d;
// A name is used once it was heard twice (kKnownWord, as native words are
// pronounced right from there on).
constexpr std::uint8_t kNameUsable = kKnownWord;
constexpr std::size_t kMaxKnownNames = 32;

// The name a creature says of itself in `sentence`, when it opens with its
// own name (the name slot) said exactly (kSureWord): the text, else empty.
std::string own_name_in(const BoardSentence& sentence);

// `names` heard `text` as the name of `moniker`.  When the list is full,
// the weakest name (the oldest of equals) makes room.
void hear_name(std::vector<KnownName>& names, std::uint32_t moniker,
               std::string_view text);

// The name of `moniker` when it is known well enough to use, else nullptr.
const KnownName* usable_name(const std::vector<KnownName>& names,
                             std::uint32_t moniker);

// Puts `moniker`'s name in place of the word that names the creature it
// attends to (PlannedWord::attended).  False when there is no such word.
bool name_attended(Utterance& utterance, std::uint32_t moniker);

// A question to one creature, opening with its name: "Bob what".
Utterance plan_named_question(int category, std::uint32_t moniker);

}  // namespace creatures1::creatures::speech
