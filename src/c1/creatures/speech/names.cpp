#include "names.hpp"

#include <algorithm>

namespace creatures1::creatures::speech {

std::string own_name_in(const BoardSentence& sentence) {
    if (sentence.words.empty()) {
        return {};
    }
    const BoardWord& first = sentence.words.front();
    if (first.slot != kNameSlot || first.name_of != 0 ||
        first.strength < kSureWord || first.text[0] == '\0') {
        return {};
    }
    std::string text;
    for (const char c : first.text) {
        if (c == '\0') {
            break;
        }
        text += c;
    }
    return text;
}

void hear_name(std::vector<KnownName>& names, std::uint32_t moniker,
               std::string_view text) {
    if (moniker == 0 || text.empty()) {
        return;
    }
    const std::string heard(text.substr(0, kNameTextLimit));
    auto found = std::find_if(names.begin(), names.end(),
                              [&](const KnownName& n) {
                                  return n.moniker == moniker;
                              });
    if (found != names.end()) {
        if (same_word(found->text.c_str(), heard.c_str())) {
            found->strength = static_cast<std::uint8_t>(
                std::min(found->strength + kNameSameStep, 0xff));
        } else if (found->strength > kNameOtherStep) {
            found->strength =
                static_cast<std::uint8_t>(found->strength - kNameOtherStep);
        } else {
            found->text = heard;
            found->strength = kNameFirstStrength;
        }
        return;
    }
    if (names.size() >= kMaxKnownNames) {
        auto weakest = std::min_element(
            names.begin(), names.end(),
            [](const KnownName& a, const KnownName& b) {
                return a.strength < b.strength;
            });
        names.erase(weakest);
    }
    names.push_back({moniker, kNameFirstStrength, heard});
}

const KnownName* usable_name(const std::vector<KnownName>& names,
                             std::uint32_t moniker) {
    for (const KnownName& name : names) {
        if (name.moniker == moniker) {
            return name.strength >= kNameUsable && !name.text.empty() ? &name
                                                                      : nullptr;
        }
    }
    return nullptr;
}

bool name_attended(Utterance& utterance, std::uint32_t moniker) {
    if (moniker == 0) {
        return false;
    }
    for (PlannedWord& word : utterance.words) {
        if (word.attended) {
            word.name_of = moniker;
            return true;
        }
    }
    return false;
}

Utterance plan_named_question(int category, std::uint32_t moniker) {
    Utterance u = plan_question();
    if (category < 0 || category >= static_cast<int>(kCategoryCount) ||
        moniker == 0) {
        return u;
    }
    PlannedWord name;
    name.slot = static_cast<std::uint8_t>(
        category_word_slot(static_cast<std::size_t>(category)));
    name.priority = 5;
    name.attended = true;
    name.name_of = moniker;
    u.words.insert(u.words.begin(), name);
    return u;
}

}  // namespace creatures1::creatures::speech
