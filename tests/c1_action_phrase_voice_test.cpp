// An action phrase is voiced once (docs/original-bugs.md row 129).
//
// Creature::SpeakActionPhrase @0040afa0 says what the creature is doing.
// It voices the phrase with SpeakTextWithVoice @0040b560, which also raises
// a speech bubble and gives the time the voice takes, queues the words for
// the creatures in earshot, and ends with Speak @0040b5f0 on the same text:
// every syllable a second time, and a second bubble.  With the row on, the
// closing call raises its bubble and has no voice.
//
// The hosts here do what the game's do with a phrase (the Voice's syllables
// to the sound queue, a bubble for each call) and write it down.  The native
// build (-DLC_NATIVE_MODE) checks the original's way, and the runtime build
// (-DLC_COMPAT_RUNTIME) switches the row while running.
#include "common/compat.hpp"
#include "creatures/creature.hpp"
#include "creatures/learned_words.hpp"
#include "creatures/voice.hpp"
#include "objects/object.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace creatures1::creatures {
// Declared a friend in creature.hpp.
class CreatureTestAccess {
public:
    static std::uint32_t& selected_action(Creature& c) {
        return c.selected_action_id_;
    }
};
} // namespace creatures1::creatures

namespace {

using namespace creatures1;
using creatures::Creature;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what);
        std::exit(1);
    }
}

class TextApi final : public creatures::MultibyteTextApi {
public:
    const char* find_character(const char* text,
                               unsigned char character) const override {
        return std::strchr(text, character);
    }
    const char* find_substring(const char* text,
                               const char* fragment) const override {
        return std::strstr(text, fragment);
    }
    const char* next_character(const char* text) const override {
        return text + 1;
    }
    int compare_strings(const char* left, const char* right) const override {
        return std::strcmp(left, right);
    }
    void copy_string(char* destination, std::size_t capacity,
                     const char* source) const override {
        check(std::strlen(source) < capacity, "a copied word fits");
        std::strcpy(destination, source);
    }
    void append_string(char* destination, std::size_t capacity,
                       const char* source) const override {
        check(std::strlen(destination) + std::strlen(source) < capacity,
              "an appended word fits");
        std::strcat(destination, source);
    }
};

// The attention records of the two objects of the test: the creature (a
// norn, record 36) and what it is busy with (a toy, record 13).  Their
// words are learned-word records 0x10 further on.
constexpr std::int32_t kNornRecord = 36;
constexpr std::int32_t kToyRecord = 13;

struct Sound {
    sound::SoundId id;
    int delay;
    bool operator==(const Sound&) const = default;
};
struct Bubble {
    std::string text;
    int lifetime;
    bool operator==(const Bubble&) const = default;
};
struct Event {
    std::uint32_t word;
    std::int32_t delay;
    bool operator==(const Event&) const = default;
};

class Hosts final : public Creature::CreatureSpeechPhraseHost,
                    public Creature::CreatureSpeechHost {
public:
    bool burble = true;
    std::string calls;  // v: SpeakTextWithVoice, s: Speak, b: bubble alone
    std::vector<Sound> sounds;
    std::size_t sounds_of_first_voicing = 0;
    std::vector<Bubble> bubbles;
    std::vector<Event> events;

    void clear() {
        calls.clear();
        sounds.clear();
        sounds_of_first_voicing = 0;
        bubbles.clear();
        events.clear();
    }

    objects::Object& object_for_creature(Creature& creature) const override {
        return creature.skeleton();
    }
    std::int32_t attention_record_index(
        const objects::Object& object) const override {
        return (object.classifier_base() >> 24) == 4 ? kNornRecord
                                                     : kToyRecord;
    }
    // SpeakTextWithVoice @0040b560, as the game's host does it.
    void speak_text_with_voice(Creature& creature, std::string_view phrase,
                               std::int32_t& out_delay) override {
        calls += 'v';
        out_delay = 0;
        voice(creature, phrase);
        sounds_of_first_voicing = sounds.size();
        const creatures::VoiceDelayTicks total =
            creature.voice().accumulated_sound_delay_ticks();
        out_delay = static_cast<std::int32_t>(total);
        bubbles.push_back(
            {std::string(phrase), static_cast<std::uint8_t>(total) + 5});
    }
    void queue_speech_event(objects::Object&, std::uint32_t word,
                            std::int32_t delay) override {
        events.push_back({word, delay});
    }
    // Speak @0040b5f0.
    void speak(Creature& creature, std::string_view phrase) override {
        calls += 's';
        voice(creature, phrase);
        bubbles.push_back({std::string(phrase), 0x14});
    }
    void show_speech_bubble(Creature&, std::string_view phrase) override {
        calls += 'b';
        bubbles.push_back({std::string(phrase), 0x14});
    }

private:
    void voice(Creature& creature, std::string_view phrase) {
        if (!burble || !creature.voice().prepare_speech_text(phrase)) {
            return;
        }
        sound::SoundId id{};
        creatures::VoiceDelayTicks delay{};
        while (creature.voice().get_next_sound_pair(id, delay)) {
            sounds.push_back({id, static_cast<int>(delay)});
        }
    }
};

void set_word(Creature& creature, std::size_t record, const char* word) {
    auto& entry = creature.learned_word_record(record);
    check(std::strlen(word) < sizeof entry.response_word, "the word fits");
    std::strcpy(entry.recognized_word, word);
    std::strcpy(entry.response_word, word);
}

struct Scene {
    std::unique_ptr<Creature> creature = std::make_unique<Creature>();
    objects::Object toy;
    TextApi text;
    Hosts hosts;

    Scene() {
        creature->skeleton().set_classifier_base(0x04010000u);
        toy.set_classifier_base(0x020d0000u);
        // A voice with no trigram masks: every syllable comes from the
        // fall-back slots.  The four pause slots are silent, as in the
        // shipped voices; the others have a sound and a length of their
        // own.
        auto& voice = creature->voice();
        for (std::size_t slot = 0; slot < creatures::kVoiceSelectionCount;
             ++slot) {
            voice.sound_ids()[slot] =
                slot < 4 ? 0 : static_cast<sound::SoundId>(100 + slot);
            voice.durations()[slot] =
                static_cast<creatures::VoiceSoundDuration>(1 + slot % 4);
        }
        set_word(*creature, 0x10, "bob");                       // its name
        set_word(*creature, 1, "push");                         // action 1
        set_word(*creature, 0x10 + kToyRecord, "toy");
    }

    ~Scene() { creature->skeleton().motion_link = nullptr; }

    void say(std::uint32_t action, bool with_toy, unsigned seed) {
        hosts.clear();
        creatures::CreatureTestAccess::selected_action(*creature) = action;
        creature->skeleton().motion_link = with_toy ? &toy : nullptr;
        std::srand(seed);
        creature->speak_action_phrase(text, hosts, hosts);
    }
};

// What one spoken action phrase must have done.  `fixed`: row 129 is on.
void check_spoken(const Scene& scene, bool fixed, bool burble) {
    const Hosts& said = scene.hosts;
    check(said.calls == (fixed ? "vb" : "vs"),
          "the phrase is voiced, then Speak or its bubble alone ends it");

    // The bubbles are native's in either case: one for each call, the
    // same text, the first for the length of the voice and five ticks,
    // the second for twenty.
    const int total = static_cast<int>(
        scene.creature->voice().accumulated_sound_delay_ticks());
    check(said.bubbles.size() == 2, "two bubbles");
    check(said.bubbles[0].text == said.bubbles[1].text,
          "both bubbles hold the phrase");
    check(said.bubbles[0].text.size() <= 24, "of 24 letters at most");
    check(said.bubbles[0].lifetime == (burble ? total + 5 : 5) &&
              said.bubbles[1].lifetime == 0x14,
          "with native's lifetimes");

    // The sounds: every syllable once with the row on, twice without, the
    // second time for the same ticks.
    const std::size_t once = said.sounds_of_first_voicing;
    check(burble ? once > 1 : once == 0, "the voice has syllables");
    if (fixed) {
        check(said.sounds.size() == once, "each syllable is queued once");
    } else {
        check(said.sounds.size() == 2 * once,
              "native queues each syllable twice");
        for (std::size_t i = 0; i < once; ++i) {
            check(said.sounds[i] == said.sounds[once + i],
                  "the second voicing repeats the first, tick for tick");
        }
    }
    for (std::size_t i = 1; i < once; ++i) {
        check(said.sounds[i].delay > said.sounds[i - 1].delay,
              "the syllables follow one another");
    }
    if (burble) {
        check(total > said.sounds[once - 1].delay,
              "the Voice is left at the end of the phrase");
    }
}

// Action 1, with and without something to name, over many seeds: the
// creature says "push", "bob push", "push toy" or "bob push toy".
void test_phrases(bool fixed, bool burble) {
    Scene scene;
    scene.hosts.burble = burble;
    int plain = 0, named = 0, aimed = 0, both = 0;
    for (unsigned seed = 1; seed <= 400; ++seed) {
        const bool with_toy = seed % 2 == 0;
        scene.say(1, with_toy, seed);
        check_spoken(scene, fixed, burble);

        const Hosts& said = scene.hosts;
        const std::string& phrase = said.bubbles[0].text;
        const std::int32_t delay =
            burble ? static_cast<std::int32_t>(
                         scene.creature->voice()
                             .accumulated_sound_delay_ticks())
                   : 0;
        std::vector<Event> expected;
        const bool has_name = phrase.rfind("bob ", 0) == 0;
        const bool has_toy = phrase.size() > 4 &&
                             phrase.compare(phrase.size() - 4, 4, " toy") == 0;
        if (has_name) {
            expected.push_back({kNornRecord + 0x10, 0});
        }
        if (has_toy) {
            expected.push_back({kToyRecord + 0x10, delay});
        }
        expected.push_back({1, delay});
        check(said.events == expected,
              "the words reach the listeners as in native");
        check(phrase == std::string(has_name ? "bob " : "") + "push" +
                            (has_toy ? " toy" : ""),
              "the phrase is the name, the verb and the object");
        check(with_toy || !has_toy, "nothing is named without a target");
        ++(has_name ? (has_toy ? both : named) : (has_toy ? aimed : plain));
    }
    check(plain > 0 && named > 0 && aimed > 0 && both > 0,
          "all four forms of the phrase were said");
}

// Nothing is said, with the row on or off: asleep, an action with no word
// (12 to 15), and a number outside the table.
void test_silent() {
    Scene scene;
    for (unsigned seed = 1; seed <= 60; ++seed) {
        scene.creature->skeleton().sleep_indicator_active = true;
        scene.say(1, true, seed);
        check(scene.hosts.calls.empty() && scene.hosts.events.empty(),
              "a sleeping creature says nothing");
        scene.creature->skeleton().sleep_indicator_active = false;

        for (std::uint32_t action : {12u, 15u, 16u, 0x7fu, 0x80u, 0xffu}) {
            scene.say(action, true, seed);
            check(scene.hosts.calls.empty() && scene.hosts.sounds.empty() &&
                      scene.hosts.bubbles.empty(),
                  "an action with no word has no voice and no bubble");
        }
    }
}

// The 24 letters a bubble holds: the phrase is cut there before either
// call, so the bubble alone shows what the voice said.
void test_long_words(bool fixed) {
    Scene scene;
    set_word(*scene.creature, 0x10, "abcdefghijkl");
    set_word(*scene.creature, 1, "mnopqrstuvwx");
    set_word(*scene.creature, 0x10 + kToyRecord, "yzabcdefghij");
    bool cut = false;
    for (unsigned seed = 1; seed <= 200; ++seed) {
        scene.say(1, true, seed);
        check_spoken(scene, fixed, true);
        cut = cut || scene.hosts.bubbles[0].text.size() == 24;
    }
    check(cut, "a phrase longer than a bubble was said");
}

void run_all(bool fixed) {
    test_phrases(fixed, true);
    test_phrases(fixed, false);
    test_silent();
    test_long_words(fixed);
}

} // namespace

int main() {
#if defined(LC_COMPAT_RUNTIME)
    creatures1::common::set_compat_fixed(129, false);
    run_all(false);
    creatures1::common::set_compat_fixed(129, true);
    run_all(true);
#else
    run_all(LC_FIX(129));
#endif
    std::puts("action phrase voice tests passed");
    return 0;
}
