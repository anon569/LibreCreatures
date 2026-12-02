// The speech extension inside a creature (docs/extensions.md rows 1 and 2):
// the native phrase sites with row 2 on, the urge to speak (row 1), the
// words they teach, and their rand() use: the sentences draw what the
// native phrases draw, the urge draws nothing.  Native behaviour
// with the rows off is c1_speech_foundation_test's.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "common/extensions.hpp"
#include "creatures/creature.hpp"
#include "creatures/speech/planner.hpp"
#include "creatures/speech/urge.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace creatures = creatures1::creatures;
namespace speech = creatures1::creatures::speech;
namespace common = creatures1::common;
namespace objects = creatures1::objects;

namespace {

int g_failures = 0;

#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__,  \
                        #condition);                                      \
            ++g_failures;                                                 \
        }                                                                 \
    } while (false)

#define CHECK_TEXT(actual, expected)                                       \
    do {                                                                   \
        const std::string a_ = (actual);                                   \
        if (a_ != (expected)) {                                            \
            std::printf("%s:%d: said \"%s\", expected \"%s\"\n", __FILE__, \
                        __LINE__, a_.c_str(), (expected));                 \
            ++g_failures;                                                  \
        }                                                                  \
    } while (false)

class AsciiText final : public creatures::MultibyteTextApi {
public:
    const char* find_character(const char* t, unsigned char c) const override {
        return std::strchr(t, c);
    }
    const char* find_substring(const char* t, const char* f) const override {
        return std::strstr(t, f);
    }
    const char* next_character(const char* t) const override {
        return *t == '\0' ? t : t + 1;
    }
    int compare_strings(const char* l, const char* r) const override {
        for (;; ++l, ++r) {
            const int a = std::tolower(static_cast<unsigned char>(*l));
            const int b = std::tolower(static_cast<unsigned char>(*r));
            if (a != b || a == 0) {
                return a - b;
            }
        }
    }
    void copy_string(char* d, std::size_t n, const char* s) const override {
        std::snprintf(d, n, "%s", s);
    }
    void append_string(char* d, std::size_t n, const char* s) const override {
        const std::size_t used = std::strlen(d);
        if (used < n) {
            std::snprintf(d + used, n - used, "%s", s);
        }
    }
};

struct Taught {
    std::uint32_t slot;
    std::int32_t delay;
};

class Hosts final : public creatures::Creature::CreatureSpeechPhraseHost,
                    public creatures::Creature::CreatureSpeechHost {
public:
    std::vector<std::string> said;     // with voice (one bubble each)
    std::vector<std::string> plain;    // Speak, without the voice delay
    std::vector<Taught> taught;
    int listeners = 1;
    int attended = -1;                 // the motion link's category

    objects::Object& object_for_creature(
        creatures::Creature& creature) const override {
        return creature.skeleton();
    }
    std::int32_t attention_record_index(
        const objects::Object& object) const override {
        (void)object;
        return 0x24;  // the creature itself: a norn
    }
    void speak_text_with_voice(creatures::Creature&, std::string_view phrase,
                               std::int32_t& delay) override {
        said.emplace_back(phrase);
        delay = 7;
    }
    void queue_speech_event(objects::Object&, std::uint32_t slot,
                            std::int32_t delay) override {
        taught.push_back({slot, delay});
    }
    int creatures_in_speech_range(creatures::Creature&) override {
        return listeners;
    }
    void speak(creatures::Creature&, std::string_view phrase) override {
        plain.emplace_back(phrase);
    }
    void clear() {
        said.clear();
        plain.clear();
        taught.clear();
    }
};

// A creature that knows the stock vocabulary exactly (CAOS `vocb`),
// called Fred.
void teach_everything(creatures::Creature& creature) {
    creature.initialize_default_vocabulary();
    creatures::LearnedWordRecord& name = creature.learned_word_record(0x10);
    std::snprintf(name.recognized_word, sizeof name.recognized_word, "Fred");
    std::snprintf(name.response_word, sizeof name.response_word, "Fred");
    name.reinforcement = 0xff;
}

void set_drives(creatures::Creature& creature,
                std::initializer_list<std::pair<std::size_t, std::uint8_t>> levels) {
    auto& drives = creature.control_state().goal_direction_drive_levels;
    for (std::size_t i = 0; i < 16; ++i) {
        drives[i] = 0;
    }
    for (const auto& [drive, level] : levels) {
        drives[drive] = level;
    }
}

bool taught_slot(const Hosts& hosts, std::uint32_t slot) {
    for (const Taught& t : hosts.taught) {
        if (t.slot == slot) {
            return true;
        }
    }
    return false;
}

void native_sites_with_row_2() {
    common::set_extension_enabled(1, false);
    common::set_extension_enabled(2, true);
    const AsciiText text;
    Hosts hosts;
    creatures::Creature creature;
    std::srand(3);
    teach_everything(creature);

    // The spontaneous drive phrase: native words kept, the feeling added.
    set_drives(creature, {{2, 0x90}});
    std::srand(11);
    const int next = std::rand();
    std::srand(11);
    {
        const speech::OccasionScope scope(creature.speech_state(),
                                          speech::Occasion::spontaneous);
        creature.speak_dominant_drive_phrase(text, hosts, hosts);
    }
    CHECK(std::rand() == next);  // no rand() drawn
    CHECK(hosts.said.size() == 1 && hosts.plain.empty());  // one bubble
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said[0], "Fred hungry food");
    // Native's drive phrase teaches nothing; the plan teaches only words
    // the creature knows for sure (all of them here), the name as the
    // creature's kind (native), before the voice.
    CHECK(taught_slot(hosts, 0x34) && taught_slot(hosts, 0x3a) &&
          taught_slot(hosts, 0x16));
    CHECK(!hosts.taught.empty() && hosts.taught[0].slot == 0x34 &&
          hosts.taught[0].delay == 0);
    CHECK(hosts.taught.size() == 3 && hosts.taught[2].delay == 7);

    // An untaught feeling word is not added, and an unsure word not taught.
    hosts.clear();
    creature.learned_word_record(0x3a).reinforcement = 0x30;  // "hungry"
    creature.learned_word_record(0x16).reinforcement = 0x60;  // "food"
    {
        const speech::OccasionScope scope(creature.speech_state(),
                                          speech::Occasion::spontaneous);
        creature.speak_dominant_drive_phrase(text, hosts, hosts);
    }
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said[0], "Fred food");
    CHECK(taught_slot(hosts, 0x34) && !taught_slot(hosts, 0x16));
    creature.learned_word_record(0x3a).reinforcement = 0xff;
    creature.learned_word_record(0x16).reinforcement = 0xff;

    // `sayn` (a script): it names what has fed it before.
    hosts.clear();
    creature.goal_direction_weight_matrix()[4][2] = 50;  // herb
    creature.speak_dominant_drive_phrase(text, hosts, hosts);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said[0], "Fred hungry herb");

    // "what": the action phrase teaches every word it says, as native.
    hosts.clear();
    creature.learned_word_record(0x10).reinforcement = 0x30;
    creature.learned_word_record(0x34).reinforcement = 0x30;  // "Norn" unsure
    // It draws the rand() values native's phrase draws, so the world's
    // random sequence is the native one.
    common::set_extension_enabled(2, false);
    std::srand(11);
    creature.speak_action_phrase(text, hosts, hosts);
    const int after_native = std::rand();
    common::set_extension_enabled(2, true);
    hosts.clear();
    std::srand(11);
    {
        const speech::OccasionScope scope(creature.speech_state(),
                                          speech::Occasion::asked_what);
        creature.speak_action_phrase(text, hosts, hosts);  // action 0: look
    }
    CHECK(std::rand() == after_native);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said[0], "Fred look");
    CHECK(hosts.said.size() == 1 && hosts.plain.empty());
    CHECK(taught_slot(hosts, 0x34) && taught_slot(hosts, 0x4a));

    // With something to look at, native rolls once more for naming it.
    creatures::Creature other;
    creature.skeleton().motion_link = &other.skeleton();
    for (unsigned seed = 1; seed < 20; ++seed) {
        common::set_extension_enabled(2, false);
        std::srand(seed);
        creature.speak_action_phrase(text, hosts, hosts);
        const int native_next = std::rand();
        common::set_extension_enabled(2, true);
        std::srand(seed);
        creature.speak_action_phrase(text, hosts, hosts);
        CHECK(std::rand() == native_next);
    }
    hosts.clear();
    creature.speak_action_phrase(text, hosts, hosts);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said[0], "Fred look Norn");
    creature.skeleton().motion_link = nullptr;

    // Asleep: silent, as native.
    hosts.clear();
    creature.skeleton().sleep_indicator_active = true;
    creature.speak_dominant_drive_phrase(text, hosts, hosts);
    creature.speak_action_phrase(text, hosts, hosts);
    CHECK(hosts.said.empty());
    creature.skeleton().sleep_indicator_active = false;
}

int run_urge(creatures::Creature& creature, Hosts& hosts, int updates) {
    int spoke = 0;
    for (int i = 0; i < updates; ++i) {
        const std::size_t before = hosts.said.size();
        creature.update_speech_urge(hosts);
        spoke += hosts.said.size() != before ? 1 : 0;
    }
    return spoke;
}

void urge_in_a_creature() {
    common::set_extension_enabled(1, true);
    common::set_extension_enabled(2, true);
    common::set_extension_setting("SpeechTalkativeness", 1);
    Hosts hosts;

    // Content: silent.
    {
        creatures::Creature content;
        teach_everything(content);
        set_drives(content, {{2, 0x30}});
        CHECK(run_urge(content, hosts, 1000) == 0);
    }

    // Very angry for a long while: speaks, pauses, and does not repeat the
    // same sentence until enough time has passed.
    creatures::Creature angry;
    teach_everything(angry);
    set_drives(angry, {{11, 0xff}});
    hosts.clear();
    std::srand(17);
    const int next = std::rand();
    std::srand(17);
    const int spoke = run_urge(angry, hosts, 1500);
    CHECK(std::rand() == next);  // the urge draws no rand()
    CHECK(spoke >= 1);
    CHECK(spoke <= 1500 / speech::kRepeatUpdates + 1);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said[0], "Fred angry angry");
    // The urge's own sentences teach only sure words.
    CHECK(taught_slot(hosts, 0x43));

    // A sudden blow: it cries out at once.
    creatures::Creature hurt;
    teach_everything(hurt);
    set_drives(hurt, {});
    hosts.clear();
    run_urge(hurt, hosts, 5);
    set_drives(hurt, {{0, 0xc0}});
    CHECK(run_urge(hurt, hosts, 1) == 1);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said.back(), "pain");

    // It spoke natively a moment ago: the urge waits its pause out.
    creatures::Creature talker;
    teach_everything(talker);
    set_drives(talker, {});
    hosts.clear();
    run_urge(talker, hosts, 5);
    const AsciiText text;
    talker.speak_dominant_drive_phrase(text, hosts, hosts);  // "Fred yes"
    set_drives(talker, {{0, 0xc0}});
    CHECK(run_urge(talker, hosts, 1) == 0);

    // Off: nothing at all.
    common::set_extension_enabled(1, false);
    creatures::Creature off;
    teach_everything(off);
    set_drives(off, {{0, 0xff}});
    hosts.clear();
    // update_speech_urge itself is only called behind LC_EXT(1) by action
    // selection; the row's switch is what keeps it silent.
    CHECK(!LC_EXT(1));
    common::set_extension_enabled(1, true);
}

void talkativeness_setting() {
    common::set_extension_enabled(1, true);
    common::set_extension_enabled(2, true);
    Hosts hosts;
    int counts[3] = {};
    for (int setting = 0; setting < 3; ++setting) {
        common::set_extension_setting("SpeechTalkativeness", setting);
        creatures::Creature creature;
        teach_everything(creature);
        hosts.clear();
        // Drives that keep rising and changing, so the guard rarely holds
        // it back.
        for (int i = 0; i < 3000; ++i) {
            const std::uint8_t level =
                static_cast<std::uint8_t>(0x80 + (i * 7) % 0x7f);
            set_drives(creature, {{static_cast<std::size_t>(3 + (i / 200) % 9),
                                   level}});
            const std::size_t before = hosts.said.size();
            creature.update_speech_urge(hosts);
            counts[setting] += hosts.said.size() != before ? 1 : 0;
        }
    }
    CHECK(counts[0] < counts[1]);
    CHECK(counts[1] < counts[2]);
    common::set_extension_setting("SpeechTalkativeness", 1);
}

}  // namespace

int main() {
    native_sites_with_row_2();
    urge_in_a_creature();
    talkativeness_setting();
    if (g_failures != 0) {
        std::printf("speech in a creature: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech in a creature: ok\n");
    return 0;
}
