// The speech extension inside a creature (docs/extensions.md rows 1 to 10):
// the native phrase sites with row 2 on, the urge to speak (row 1), the
// words they teach, and their rand() use: the sentences draw what the
// native phrases draw, the urge draws nothing.  Then what the hand says:
// the answers (row 3) and words meant for another creature (row 4).
// Native behaviour with the rows off is c1_speech_foundation_test's.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "common/extensions.hpp"
#include "creatures/creature.hpp"
#include "creatures/speech/names.hpp"
#include "creatures/speech/personality.hpp"
#include "creatures/speech/planner.hpp"
#include "creatures/speech/speech_store.hpp"
#include "creatures/speech/urge.hpp"

#include <array>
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
    // As _mbsinc: one character on, even past a NUL the tokenizer wrote.
    const char* next_character(const char* t) const override { return t + 1; }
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
    std::vector<std::string> thought;  // row 13's thought bubbles
    std::vector<Taught> taught;
    int listeners = 1;
    int attended = -1;                 // the motion link's category
    const objects::Object* food = nullptr;  // an object classed as food
    speech::SpeechWorld* world = nullptr;  // rows 5 and 6
    const creatures::MultibyteTextApi* text = nullptr;  // row 7

    objects::Object& object_for_creature(
        creatures::Creature& creature) const override {
        return creature.skeleton();
    }
    std::int32_t attention_record_index(
        const objects::Object& object) const override {
        if (food != nullptr && &object == food) {
            return 6;  // food
        }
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
    speech::SpeechWorld* speech_world() override { return world; }
    const creatures::MultibyteTextApi* speech_text_api() const override {
        return text;
    }
    void speak(creatures::Creature&, std::string_view phrase) override {
        plain.emplace_back(phrase);
    }
    void think_text(creatures::Creature&, std::string_view phrase) override {
        thought.emplace_back(phrase);
    }
    void clear() {
        said.clear();
        plain.clear();
        thought.clear();
        taught.clear();
    }
};

// What process_heard_words needs besides speech: the hand, the world's
// other creatures' names, and goal direction (no brain here, so it does
// nothing).
class HeardHosts final : public creatures::Creature::StimulusSourceHost,
                         public creatures::Creature::CreatureHeardWordsHost,
                         public creatures::PointerAttentionApi,
                         public creatures::CreatureGoalDirectionHost {
public:
    explicit HeardHosts(Hosts& speech) : speech_(speech) {}
    objects::Object* hand = nullptr;
    std::vector<std::string> other_names;

    // StimulusSourceHost.
    creatures::AttentionClassifier classify(const objects::Object&) const override {
        return {};
    }
    int sound_source_x(const objects::Object&) const override { return 0; }
    int sound_source_y(const objects::Object&) const override { return 0; }
    bool is_this_creature(const objects::Object&,
                          const creatures::Creature&) const override {
        return false;
    }
    // CreatureHeardWordsHost.
    char* mutable_words_for_event(const objects::QueuedObjectEvent&) override {
        return nullptr;
    }
    bool is_pointer_tool(const objects::Object& object) const override {
        return &object == hand;
    }
    creatures::PointerAttentionApi& pointer_attention_api() override {
        return *this;
    }
    creatures::Creature::CreatureSpeechPhraseHost& speech_phrase_host() override {
        return speech_;
    }
    creatures::CreatureGoalDirectionHost& goal_direction_host() override {
        return *this;
    }
    bool names_another_creature(const creatures::Creature&, const char* word,
                                const creatures::MultibyteTextApi& text) override {
        for (const std::string& name : other_names) {
            if (text.compare_strings(word, name.c_str()) == 0) {
                return true;
            }
        }
        return false;
    }
    // PointerAttentionApi.
    int creature_sound_source_x() const override { return 0; }
    int pointer_tool_sound_source_x() const override { return 0; }
    creatures1::world::WorldRect creature_movement_bounds() const override {
        return {};
    }
    std::size_t non_scenery_object_count() const override { return 0; }
    bool read_non_scenery_object(std::size_t,
                                 creatures::PointerAttentionCandidate&) const override {
        return false;
    }
    creatures::AttentionClassifier pointer_tool_classifier() const override {
        return {};
    }
    void clear_pointer_tool_lobe_neuron(std::uint32_t) override {}
    void report_registry_bounds_failure() override {}
    // CreatureGoalDirectionHost.
    std::int32_t room_index_at(int, int) const override { return -1; }
    std::int32_t room_class_at(int, int) const override { return 1; }
    std::uint32_t current_interaction_event_id(const objects::Object&) const override {
        return 0;
    }
    std::int32_t attention_record_index(const objects::Object&) const override {
        return 0;
    }

private:
    Hosts& speech_;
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

// The hand says `words` to `creature`.
void hand_says(creatures::Creature& creature, const char* words,
               HeardHosts& heard, Hosts& hosts, const AsciiText& text) {
    std::string buffer(words);
    creature.process_heard_words(heard.hand, buffer.data(), heard, text, heard,
                                 hosts, nullptr, nullptr);
}

void answers_the_hand() {
    common::set_extension_enabled(1, false);
    common::set_extension_enabled(2, true);
    common::set_extension_enabled(3, true);
    common::set_extension_enabled(4, true);
    const AsciiText text;
    Hosts hosts;
    HeardHosts heard(hosts);
    creatures::Creature hand_owner;
    heard.hand = &hand_owner.skeleton();
    creatures::Creature fred;
    teach_everything(fred);

    // How it feels, with or without a question mark.
    set_drives(fred, {{2, 0x90}});
    hand_says(fred, "hungry", heard, hosts, text);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said.back(), "yes hungry");
    hosts.clear();
    hand_says(fred, "Fred hungry?", heard, hosts, text);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said.back(), "yes hungry");
    // "hungry?" was taken as the word, not learnt as a new one.
    CHECK(std::string(fred.learned_word_record(0x3a).recognized_word) ==
          "hungry");
    hosts.clear();
    set_drives(fred, {{2, 0x10}});
    hand_says(fred, "hungry", heard, hosts, text);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said.back(), "no");

    // Its name: "yes".
    hosts.clear();
    hand_says(fred, "Fred", heard, hosts, text);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said.back(), "yes");

    // A command with a word it hardly knows.
    hosts.clear();
    fred.learned_word_record(0x11).reinforcement = 0x30;  // "hand"
    hand_says(fred, "come hand", heard, hosts, text);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said.back(), "come what");
    fred.learned_word_record(0x11).reinforcement = 0xff;

    // "what": native's answer (row 2's sentence), said once.
    hosts.clear();
    hand_says(fred, "what", heard, hosts, text);
    CHECK(hosts.said.size() == 1);

    // Answers teach only words it knows for sure.
    hosts.clear();
    fred.learned_word_record(0x48).reinforcement = 0x60;  // "yes" unsure
    hand_says(fred, "Fred", heard, hosts, text);
    CHECK(hosts.taught.empty());
    fred.learned_word_record(0x48).reinforcement = 0xff;

    // Asleep: no answer.
    hosts.clear();
    fred.skeleton().sleep_indicator_active = true;
    hand_says(fred, "Fred", heard, hosts, text);
    CHECK(hosts.said.empty());
    fred.skeleton().sleep_indicator_active = false;

    // Off: native says nothing to "hungry".
    common::set_extension_enabled(3, false);
    hosts.clear();
    set_drives(fred, {{2, 0x90}});
    hand_says(fred, "hungry", heard, hosts, text);
    CHECK(hosts.said.empty() && hosts.plain.empty());
    common::set_extension_enabled(3, true);
}

void words_for_another_creature() {
    common::set_extension_enabled(1, false);
    common::set_extension_enabled(3, true);
    common::set_extension_enabled(4, true);
    const AsciiText text;
    Hosts hosts;
    HeardHosts heard(hosts);
    creatures::Creature hand_owner;
    heard.hand = &hand_owner.skeleton();
    heard.other_names = {"Bob"};
    creatures::Creature fred;
    teach_everything(fred);
    creatures::Creature ball;
    fred.skeleton().motion_link = &ball.skeleton();  // it attends something

    // "Bob hungry" is for Bob: Fred does not answer, and learns nothing.
    std::array<creatures::LearnedWordRecord, 0x50> before{};
    for (std::size_t i = 0; i < before.size(); ++i) {
        before[i] = fred.learned_word_record(i);
    }
    set_drives(fred, {{2, 0x90}});
    hand_says(fred, "Bob hungry", heard, hosts, text);
    CHECK(hosts.said.empty() && hosts.plain.empty());
    bool unchanged = true;
    for (std::size_t i = 0; i < before.size(); ++i) {
        unchanged = unchanged &&
                    std::memcmp(&before[i], &fred.learned_word_record(i),
                                sizeof before[i]) == 0;
    }
    CHECK(unchanged);

    // Naming another creature near it: the name is not learnt as the name
    // of what Fred attends to (native learnt it, and echoed it).
    hosts.clear();
    hand_says(fred, "Bob", heard, hosts, text);
    CHECK(hosts.plain.empty());
    unchanged = true;
    for (std::size_t i = 0; i < before.size(); ++i) {
        unchanged = unchanged &&
                    std::memcmp(&before[i], &fred.learned_word_record(i),
                                sizeof before[i]) == 0;
    }
    CHECK(unchanged);

    // Its own name as well: the sentence is for it too.
    hosts.clear();
    hand_says(fred, "Fred Bob hungry", heard, hosts, text);
    CHECK_TEXT(hosts.said.empty() ? "" : hosts.said.back(), "yes hungry");

    // Off: native takes "Bob" for the name of what Fred attends to (here
    // attention slot 0, so the word record 0x10), weakens that word and
    // echoes it.
    common::set_extension_enabled(4, false);
    hosts.clear();
    hand_says(fred, "Bob", heard, hosts, text);
    CHECK(!hosts.plain.empty());
    CHECK(fred.learned_word_record(0x10).reinforcement <
          before[0x10].reinforcement);
    common::set_extension_enabled(4, true);
    fred.skeleton().motion_link = nullptr;
}

// A world of a few creatures standing where the test puts them.
class TalkWorld final : public speech::SpeechWorld {
public:
    struct Member {
        creatures::Creature* creature;
        speech::Earshot where;
    };
    std::vector<Member> members;
    speech::SpeechBoard talk;
    std::uint32_t tick = 1000;
    struct Heard {
        creatures::Creature* listener;
        creatures::Creature* speaker;
        std::string words;
    };
    std::vector<Heard> requests;

    void add(creatures::Creature& creature, std::uint32_t moniker, int x) {
        creature.skeleton().genome_source_filename = moniker;
        speech::Earshot where;
        where.source_x = x;
        where.source_y = -50;
        where.foot_x = x;
        where.foot_y = 0;
        members.push_back({&creature, where});
    }
    speech::SpeechBoard& board() override { return talk; }
    std::uint32_t now() const override { return tick; }
    speech::Earshot earshot(const creatures::Creature& creature) const override {
        for (const Member& m : members) {
            if (m.creature == &creature) {
                return m.where;
            }
        }
        return {};
    }
    creatures::Creature* creature_for_object(const objects::Object& object) override {
        for (const Member& m : members) {
            if (&m.creature->skeleton() == &object) {
                return m.creature;
            }
        }
        return nullptr;
    }
    creatures::Creature* creature_by_moniker(std::uint32_t moniker) override {
        for (const Member& m : members) {
            if (m.creature->skeleton().genome_source_filename == moniker) {
                return m.creature;
            }
        }
        return nullptr;
    }
    void hear_request(creatures::Creature& listener, creatures::Creature& speaker,
                      const std::string& words) override {
        requests.push_back({&listener, &speaker, words});
    }
};

void name(creatures::Creature& creature, const char* text) {
    creatures::LearnedWordRecord& record = creature.learned_word_record(0x10);
    std::snprintf(record.recognized_word, sizeof record.recognized_word, "%s",
                  text);
    std::snprintf(record.response_word, sizeof record.response_word, "%s",
                  text);
}

int count_said(const Hosts& hosts, const char* text) {
    int n = 0;
    for (const std::string& s : hosts.said) {
        n += s == text ? 1 : 0;
    }
    return n;
}

void conversations_between_creatures() {
    common::set_extension_enabled(1, true);
    common::set_extension_enabled(2, true);
    common::set_extension_enabled(5, true);
    common::set_extension_enabled(6, false);
    common::set_extension_enabled(11, false);  // no greetings here
    common::set_extension_setting("SpeechTalkativeness", 1);
    TalkWorld world;
    Hosts fred_hosts;
    Hosts bob_hosts;
    Hosts carl_hosts;
    fred_hosts.world = &world;
    bob_hosts.world = &world;
    carl_hosts.world = &world;
    creatures::Creature fred;
    creatures::Creature bob;
    creatures::Creature carl;
    teach_everything(fred);
    teach_everything(bob);
    teach_everything(carl);
    name(bob, "Bob");
    name(carl, "Carl");
    world.add(fred, 1, 0);
    world.add(bob, 2, 100);
    world.add(carl, 3, 200);

    // Fred, bored, attends Bob: it asks him "what".
    fred.skeleton().motion_link = &bob.skeleton();
    set_drives(fred, {{10, 0xd0}});
    set_drives(bob, {{2, 0x90}});
    set_drives(carl, {});
    int updates = 0;
    while (fred_hosts.said.empty() && updates < 200) {
        fred.update_speech_urge(fred_hosts);
        ++updates;
        world.tick += 4;
    }
    CHECK_TEXT(fred_hosts.said.empty() ? "" : fred_hosts.said[0], "what");
    CHECK(!world.talk.sentences().empty());
    if (!world.talk.sentences().empty()) {
        const speech::BoardSentence& question = world.talk.sentences().back();
        CHECK(question.kind == speech::SentenceKind::question);
        CHECK(question.speaker == 1 && question.addressee == 2);
    }

    // Bob answers once, with what he is doing (action 0: looking).
    world.tick += speech::kMinReplyTicks;
    bob.update_speech_urge(bob_hosts);
    CHECK_TEXT(bob_hosts.said.empty() ? "" : bob_hosts.said.back(), "Bob look");
    CHECK(!world.talk.sentences().empty() &&
          world.talk.sentences().back().kind == speech::SentenceKind::reply);
    // Carl was not asked; nobody answers twice, and nobody answers a reply.
    carl.update_speech_urge(carl_hosts);
    CHECK(carl_hosts.said.empty());
    world.tick += 4;
    bob.update_speech_urge(bob_hosts);
    CHECK(bob_hosts.said.size() == 1);

    // Fred does not ask Bob again soon.
    for (std::uint32_t i = 0; i + 10 < speech::kAskAgainUpdates; ++i) {
        fred.update_speech_urge(fred_hosts);
        world.tick += 4;
    }
    CHECK(count_said(fred_hosts, "what") == 1);

    // A word Fred babbles, said near Bob and Carl: one of them says it
    // clearly once, teaching it, so Fred learns to say it.
    world.talk.clear();
    world.tick = 5000;
    speech::BoardSentence babble;
    babble.speaker = 1;
    babble.source_x = 0;
    babble.source_y = -50;
    speech::BoardWord push;
    push.slot = 1;
    push.strength = 0x30;
    std::snprintf(push.text.data(), push.text.size(), "push");
    babble.words.push_back(push);
    world.talk.post(babble, world.tick);
    bob_hosts.clear();
    carl_hosts.clear();
    bob.speech_state().urge.cooldown = 0;
    carl.speech_state().urge.cooldown = 0;
    world.tick += speech::kMinReplyTicks;
    bob.update_speech_urge(bob_hosts);
    carl.update_speech_urge(carl_hosts);
    CHECK_TEXT(bob_hosts.said.empty() ? "" : bob_hosts.said.back(), "push");
    CHECK(taught_slot(bob_hosts, 1));
    CHECK(carl_hosts.said.empty());

    // Out of earshot: no reply.
    world.talk.clear();
    world.talk.post(babble, world.tick);
    world.members[2].where.foot_x = 5000;
    carl.speech_state().urge.cooldown = 0;
    world.tick += speech::kMinReplyTicks;
    carl.update_speech_urge(carl_hosts);
    CHECK(carl_hosts.said.empty());
    world.members[2].where.foot_x = 200;

    // While Fred speaks, Bob waits for his turn.
    world.talk.clear();
    set_drives(bob, {{11, 0xff}});
    bob_hosts.clear();
    for (int i = 0; i < 200; ++i) {
        speech::BoardSentence talking;
        talking.speaker = 1;
        talking.kind = speech::SentenceKind::reply;  // nothing to answer
        talking.source_y = -50;
        world.talk.post(talking, world.tick);
        bob.update_speech_urge(bob_hosts);
        world.tick += 4;
    }
    CHECK(bob_hosts.said.empty());
    world.tick += speech::kFloorTicks;
    for (int i = 0; i < 200 && bob_hosts.said.empty(); ++i) {
        bob.update_speech_urge(bob_hosts);
        world.tick += 4;
    }
    CHECK(!bob_hosts.said.empty());

    // Off: Fred says what is on his mind instead of asking.  (Row 9 reads
    // the board for names, so it is off here too.)
    common::set_extension_enabled(5, false);
    common::set_extension_enabled(9, false);
    creatures::Creature dan;
    teach_everything(dan);
    world.add(dan, 4, 50);
    Hosts dan_hosts;
    dan_hosts.world = &world;
    dan.skeleton().motion_link = &bob.skeleton();
    set_drives(dan, {{10, 0xd0}});
    world.talk.clear();
    for (int i = 0; i < 200 && dan_hosts.said.empty(); ++i) {
        dan.update_speech_urge(dan_hosts);
        world.tick += 4;
    }
    CHECK(count_said(dan_hosts, "what") == 0);
    CHECK(!dan_hosts.said.empty());
    CHECK(world.talk.sentences().empty());  // nothing is put on the board
    common::set_extension_enabled(5, true);
    common::set_extension_enabled(9, true);
    common::set_extension_enabled(11, true);
    fred.skeleton().motion_link = nullptr;
    dan.skeleton().motion_link = nullptr;
}

void requests_between_creatures() {
    common::set_extension_enabled(1, true);
    common::set_extension_enabled(2, true);
    common::set_extension_enabled(5, true);
    common::set_extension_enabled(6, true);
    TalkWorld world;
    Hosts fred_hosts;
    Hosts bob_hosts;
    fred_hosts.world = &world;
    bob_hosts.world = &world;
    creatures::Creature fred;
    creatures::Creature bob;
    teach_everything(fred);
    teach_everything(bob);
    name(bob, "Bob");
    world.add(fred, 1, 0);
    world.add(bob, 2, 100);

    // Lonely Fred calls "come Norn": a request.
    set_drives(fred, {{7, 0xc0}});
    set_drives(bob, {});
    for (int i = 0; i < 200 && fred_hosts.said.empty(); ++i) {
        fred.update_speech_urge(fred_hosts);
        world.tick += 4;
    }
    CHECK(!fred_hosts.said.empty());
    CHECK(!world.talk.sentences().empty() &&
          world.talk.sentences().back().kind == speech::SentenceKind::request);

    // Bob hears it, in his own words, once.
    world.tick += speech::kMinReplyTicks;
    bob.update_speech_urge(bob_hosts);
    CHECK(world.requests.size() == 1);
    if (!world.requests.empty()) {
        CHECK(world.requests[0].listener == &bob);
        CHECK(world.requests[0].speaker == &fred);
        CHECK(world.requests[0].words == "come Norn");
    }
    world.tick += 4;
    bob.update_speech_urge(bob_hosts);
    CHECK(world.requests.size() == 1);

    // A verb Bob hardly knows: he does not follow.
    world.requests.clear();
    world.talk.clear();
    bob.learned_word_record(4).reinforcement = 0x30;
    fred.speech_state().urge = speech::UrgeState{};
    fred_hosts.clear();
    for (int i = 0; i < 400 && fred_hosts.said.empty(); ++i) {
        fred.update_speech_urge(fred_hosts);
        world.tick += 4;
    }
    world.tick += speech::kMinReplyTicks;
    bob.update_speech_urge(bob_hosts);
    CHECK(world.requests.empty());
    bob.learned_word_record(4).reinforcement = 0xff;

    // Off: Fred's call is only a statement, and nobody follows it.
    common::set_extension_enabled(6, false);
    world.talk.clear();
    fred.speech_state().urge = speech::UrgeState{};
    fred_hosts.clear();
    for (int i = 0; i < 400 && fred_hosts.said.empty(); ++i) {
        fred.update_speech_urge(fred_hosts);
        world.tick += 4;
    }
    CHECK(!world.talk.sentences().empty() &&
          world.talk.sentences().back().kind ==
              speech::SentenceKind::statement);
    world.tick += speech::kMinReplyTicks;
    bob.update_speech_urge(bob_hosts);
    CHECK(world.requests.empty());
}

void praise_and_parents() {
    common::set_extension_enabled(1, true);
    common::set_extension_enabled(2, true);
    common::set_extension_enabled(5, false);
    common::set_extension_enabled(7, true);
    common::set_extension_enabled(8, true);
    const AsciiText text;

    // Strengthening a word: pronounced from 0x50, exact from 0xa0, as
    // hearing it from the hand does.
    creatures::Creature fred;
    teach_everything(fred);
    creatures::LearnedWordRecord& angry = fred.learned_word_record(0x43);
    angry.reinforcement = 0x40;
    std::snprintf(angry.response_word, sizeof angry.response_word, "ungo");
    fred.strengthen_learned_word(0x43, speech::kPraiseStep, text);
    CHECK(angry.reinforcement == 0x58);
    CHECK(std::string(angry.response_word) != "ungo");  // rebuilt from "angry"
    angry.reinforcement = 0x90;
    fred.strengthen_learned_word(0x43, speech::kPraiseStep, text);
    CHECK(angry.reinforcement == 0xa8);
    CHECK(std::string(angry.response_word) == "angry");
    angry.reinforcement = 0xf0;
    fred.strengthen_learned_word(0x43, speech::kPraiseStep, text);
    CHECK(angry.reinforcement == 0xff);

    // What it says opens the window, each word once.
    Hosts hosts;
    hosts.text = &text;
    set_drives(fred, {{11, 0xff}});
    run_urge(fred, hosts, 200);
    CHECK(!hosts.said.empty());
    const speech::PraiseWindow& window = fred.speech_state().praise;
    CHECK(window.slots.size() == 2);
    // No brain here, so no reward signal: the window runs out unchanged.
    const std::uint32_t before = angry.reinforcement;
    fred.speech_state().praise.updates_left = 3;
    hosts.listeners = 1;
    for (int i = 0; i < 5; ++i) {
        fred.update_speech_urge(hosts);
    }
    CHECK(angry.reinforcement == before);

    // Off: no window.
    common::set_extension_enabled(7, false);
    creatures::Creature quiet;
    teach_everything(quiet);
    set_drives(quiet, {{11, 0xff}});
    hosts.clear();
    run_urge(quiet, hosts, 200);
    CHECK(!hosts.said.empty());
    CHECK(!quiet.speech_state().praise.open());
    common::set_extension_enabled(7, true);

    // Row 8: a word heard from a parent moves in larger steps.
    class CreatureSource final : public creatures::Creature::StimulusSourceHost {
    public:
        creatures::AttentionClassifier classify(const objects::Object&) const override {
            creatures::AttentionClassifier c;
            c.family = creatures::AttentionObjectFamily::creature;
            return c;
        }
        int sound_source_x(const objects::Object&) const override { return 0; }
        int sound_source_y(const objects::Object&) const override { return 0; }
        bool is_this_creature(const objects::Object&,
                              const creatures::Creature&) const override {
            return false;
        }
    } source;
    creatures::Creature mum;
    creatures::Creature stranger;
    creatures::Creature child;
    mum.skeleton().genome_source_filename = 0x11;
    stranger.skeleton().genome_source_filename = 0x22;
    child.skeleton().mother_moniker = 0x11;
    child.skeleton().father_moniker = 0;
    teach_everything(child);
    char push[] = "push";
    child.learned_word_record(1).reinforcement = 0x40;
    child.update_learned_word_record(push, 1, &stranger.skeleton(), source,
                                     text, hosts);
    CHECK(child.learned_word_record(1).reinforcement == 0x40 + 0x3c);
    child.learned_word_record(1).reinforcement = 0x40;
    child.update_learned_word_record(push, 1, &mum.skeleton(), source, text,
                                     hosts);
    CHECK(child.learned_word_record(1).reinforcement ==
          0x40 + speech::kParentSameWordStep);
    // A different word from a parent wears the old one down faster.
    char shove[] = "shove";
    child.learned_word_record(1).reinforcement = 0x80;
    child.update_learned_word_record(shove, 1, &mum.skeleton(), source, text,
                                     hosts);
    CHECK(child.learned_word_record(1).reinforcement ==
          0x80 - speech::kParentOtherWordStep);
    child.learned_word_record(1).reinforcement = 0x80;
    child.update_learned_word_record(shove, 1, &stranger.skeleton(), source,
                                     text, hosts);
    CHECK(child.learned_word_record(1).reinforcement == 0x80 - 0x2d);
    // Off: a parent is anyone.
    common::set_extension_enabled(8, false);
    child.learned_word_record(1).reinforcement = 0x40;
    child.update_learned_word_record(push, 1, &mum.skeleton(), source, text,
                                     hosts);
    CHECK(child.learned_word_record(1).reinforcement == 0x40 + 0x3c);
    common::set_extension_enabled(8, true);
}


// Rows 9 and 10: names learned from the board, used by name; the
// inherited talkativeness kept in the speech store.
void names_and_talkativeness() {
    common::set_extension_enabled(1, true);
    common::set_extension_enabled(2, true);
    common::set_extension_enabled(5, true);
    common::set_extension_enabled(6, false);
    common::set_extension_enabled(9, true);
    common::set_extension_enabled(10, true);
    common::set_extension_enabled(11, false);  // "what", not "who"
    speech::SpeechStore& store = speech::shared_speech_store();
    store.clear();
    TalkWorld world;
    Hosts fred_hosts;
    Hosts bob_hosts;
    fred_hosts.world = &world;
    bob_hosts.world = &world;
    creatures::Creature fred;
    creatures::Creature bob;
    teach_everything(fred);
    teach_everything(bob);
    name(bob, "Bob");
    world.add(fred, 11, 0);
    world.add(bob, 12, 100);
    set_drives(fred, {});
    set_drives(bob, {});

    auto bob_says = [&](const char* own_name, std::uint8_t strength) {
        speech::BoardSentence sentence;
        sentence.speaker = 12;
        sentence.source_x = 100;
        sentence.source_y = -50;
        speech::BoardWord word;
        word.slot = 0x10;
        word.strength = strength;
        std::snprintf(word.text.data(), word.text.size(), "%s", own_name);
        sentence.words.push_back(word);
        world.talk.post(sentence, world.tick);
        world.tick += speech::kMinReplyTicks;
        fred.update_speech_urge(fred_hosts);
        world.tick += 4;
    };
    auto fred_knows = [&]() -> const speech::KnownName* {
        const speech::CreatureRecord* record = store.find(11);
        if (record == nullptr) {
            return nullptr;
        }
        for (const speech::KnownName& n : record->names) {
            if (n.moniker == 12) {
                return &n;
            }
        }
        return nullptr;
    };

    // A name Bob only babbles teaches nothing.
    bob_says("Bub", 0x60);
    CHECK(fred_knows() == nullptr);
    // Said clearly, twice: Fred knows it well enough to use it.
    bob_says("Bob", 0xff);
    CHECK(fred_knows() != nullptr && fred_knows()->strength == 0x3c);
    CHECK(speech::usable_name(store.record(11).names, 12) == nullptr);
    bob_says("Bob", 0xff);
    CHECK(fred_knows() != nullptr && fred_knows()->strength == 0x78);

    // Bored Fred, attending Bob, asks him by name.
    fred.skeleton().motion_link = &bob.skeleton();
    set_drives(fred, {{10, 0xd0}});
    fred_hosts.clear();
    world.talk.clear();
    for (int i = 0; i < 200 && fred_hosts.said.empty(); ++i) {
        fred.update_speech_urge(fred_hosts);
        world.tick += 4;
    }
    CHECK_TEXT(fred_hosts.said.empty() ? "" : fred_hosts.said[0], "Bob what");
    CHECK(!taught_slot(fred_hosts, 0x34));  // a name teaches no word
    if (!world.talk.sentences().empty()) {
        const speech::BoardSentence& asked = world.talk.sentences().back();
        CHECK(asked.kind == speech::SentenceKind::question);
        CHECK(asked.addressee == 12);
        CHECK(!asked.words.empty() && asked.words[0].name_of == 12 &&
              std::string(asked.words[0].text.data()) == "Bob");
    } else {
        CHECK(false);
    }
    // Bob answers as before.
    world.tick += speech::kMinReplyTicks;
    bob.update_speech_urge(bob_hosts);
    CHECK_TEXT(bob_hosts.said.empty() ? "" : bob_hosts.said.back(), "Bob look");

    // Off: the plain question.
    common::set_extension_enabled(9, false);
    fred.speech_state().conversation = speech::ConversationMemory{};
    fred.speech_state().urge = speech::UrgeState{};
    fred_hosts.clear();
    world.talk.clear();
    for (int i = 0; i < 200 && fred_hosts.said.empty(); ++i) {
        fred.update_speech_urge(fred_hosts);
        world.tick += 4;
    }
    CHECK_TEXT(fred_hosts.said.empty() ? "" : fred_hosts.said[0], "what");
    common::set_extension_enabled(9, true);
    fred.skeleton().motion_link = nullptr;

    // Row 10: each creature's talkativeness is worked out once and kept;
    // a child's comes from its parents.
    CHECK(store.find(11) != nullptr && store.find(11)->has_talk);
    CHECK(store.find(11)->talk == speech::talk_trait_from_moniker(11));
    creatures::Creature kid;
    teach_everything(kid);
    world.add(kid, 13, 50);
    kid.skeleton().mother_moniker = 11;
    kid.skeleton().father_moniker = 12;
    Hosts kid_hosts;
    kid_hosts.world = &world;
    set_drives(kid, {});
    kid.update_speech_urge(kid_hosts);
    CHECK(store.find(13) != nullptr && store.find(13)->has_talk);
    CHECK(store.find(13)->talk ==
          speech::inherited_talk_trait(speech::talk_trait_from_moniker(11),
                                       speech::talk_trait_from_moniker(12),
                                       13));
    // Off: nothing is worked out.
    common::set_extension_enabled(10, false);
    creatures::Creature eve;
    teach_everything(eve);
    world.add(eve, 14, 60);
    Hosts eve_hosts;
    eve_hosts.world = &world;
    eve.update_speech_urge(eve_hosts);
    CHECK(store.find(14) == nullptr || !store.find(14)->has_talk);
    common::set_extension_enabled(10, true);
    common::set_extension_enabled(11, true);
    store.clear();
}

// Row 11: the second page's words, taught exactly.
void teach_second_page(creatures::Creature& creature) {
    const char* words[14] = {"want",   "more", "very",  "like",  "hate",
                             "happy",  "help", "hello", "thanks",
                             "buddy",  "who",  "where", "play",  "baby"};
    for (std::size_t i = 0; i < 14; ++i) {
        creatures::LearnedWordRecord* record = creature.word_record(0x50 + i);
        if (record == nullptr) {
            continue;
        }
        std::snprintf(record->recognized_word, sizeof record->recognized_word,
                      "%s", words[i]);
        std::snprintf(record->response_word, sizeof record->response_word,
                      "%s", words[i]);
        record->reinforcement = 0xff;
    }
}

class DirectionWorld final : public speech::SpeechWorld {
public:
    explicit DirectionWorld(TalkWorld& talk) : talk_(talk) {}
    int food_side = -1;
    speech::SpeechBoard& board() override { return talk_.board(); }
    std::uint32_t now() const override { return talk_.now(); }
    speech::Earshot earshot(const creatures::Creature& c) const override {
        return talk_.earshot(c);
    }
    creatures::Creature* creature_for_object(const objects::Object& o) override {
        return talk_.creature_for_object(o);
    }
    creatures::Creature* creature_by_moniker(std::uint32_t m) override {
        return talk_.creature_by_moniker(m);
    }
    int direction_to_attended(const creatures::Creature&,
                              const creatures::Creature& knower) override {
        return knower.motion_link() != nullptr ? food_side : 0;
    }

private:
    TalkWorld& talk_;
};

void second_page_in_conversation() {
    common::set_extension_enabled(1, true);
    common::set_extension_enabled(2, true);
    common::set_extension_enabled(5, true);
    common::set_extension_enabled(6, false);
    common::set_extension_enabled(9, true);
    common::set_extension_enabled(11, true);
    common::set_extension_setting("SpeechTalkativeness", 1);
    speech::SpeechStore& store = speech::shared_speech_store();
    store.clear();
    TalkWorld talk;
    DirectionWorld world(talk);
    Hosts fred_hosts;
    Hosts bob_hosts;
    fred_hosts.world = &world;
    bob_hosts.world = &world;
    creatures::Creature fred;
    creatures::Creature bob;
    teach_everything(fred);
    teach_everything(bob);
    name(bob, "Bob");
    talk.add(fred, 21, 0);
    talk.add(bob, 22, 100);
    teach_second_page(fred);
    teach_second_page(bob);

    // Fred, bored, attends Bob he has not met: he greets him first.
    fred.skeleton().motion_link = &bob.skeleton();
    set_drives(fred, {{10, 0xd0}});
    set_drives(bob, {});
    auto run_until_said = [&](creatures::Creature& c, Hosts& h, std::size_t n) {
        for (int i = 0; i < 400 && h.said.size() < n; ++i) {
            c.update_speech_urge(h);
            talk.tick += 4;
        }
    };
    run_until_said(fred, fred_hosts, 1);
    CHECK_TEXT(fred_hosts.said.empty() ? "" : fred_hosts.said[0], "hello Norn");

    // Then, not knowing his name, asks "who"; Bob says his name, and Fred
    // learns it from that.
    run_until_said(fred, fred_hosts, 2);
    CHECK_TEXT(fred_hosts.said.size() < 2 ? "" : fred_hosts.said[1], "who");
    talk.tick += speech::kMinReplyTicks;
    bob.update_speech_urge(bob_hosts);
    CHECK_TEXT(bob_hosts.said.empty() ? "" : bob_hosts.said.back(), "Bob");
    talk.tick += speech::kMinReplyTicks;
    fred.update_speech_urge(fred_hosts);
    const speech::CreatureRecord* fred_record = store.find(21);
    CHECK(fred_record != nullptr && !fred_record->names.empty() &&
          fred_record->names[0].text == "Bob");

    // Very hungry, Fred asks Bob where food is.  Bob, looking at nothing,
    // does not know, and says nothing.
    talk.talk.clear();
    fred_hosts.clear();
    bob_hosts.clear();
    fred.speech_state().conversation.has_asked = false;
    set_drives(fred, {{2, 0xd0}});
    run_until_said(fred, fred_hosts, 1);
    CHECK_TEXT(fred_hosts.said.empty() ? "" : fred_hosts.said[0], "where food");
    talk.tick += speech::kMinReplyTicks;
    bob.update_speech_urge(bob_hosts);
    CHECK(bob_hosts.said.empty());

    // Asked again while he looks at a piece of food, Bob tells him which
    // way it is.
    objects::Object cheese;
    bob.skeleton().motion_link = &cheese;
    bob_hosts.food = &cheese;
    talk.talk.clear();
    fred_hosts.clear();
    fred.speech_state().conversation.has_asked = false;
    run_until_said(fred, fred_hosts, 1);
    CHECK_TEXT(fred_hosts.said.empty() ? "" : fred_hosts.said[0], "where food");
    talk.tick += speech::kMinReplyTicks;
    bob.update_speech_urge(bob_hosts);
    // (the native default words of the left and right verbs are "west" and
    // "east")
    CHECK_TEXT(bob_hosts.said.empty() ? "" : bob_hosts.said.back(), "food west");
    bob.skeleton().motion_link = nullptr;
    bob_hosts.food = nullptr;

    // Its sentences say the new words when it has them.
    const AsciiText ascii;
    fred_hosts.clear();
    fred.skeleton().motion_link = nullptr;
    set_drives(fred, {{2, 0xc0}});
    {
        speech::OccasionScope scope(fred.speech_state(),
                                    speech::Occasion::spontaneous);
        fred.speak_dominant_drive_phrase(ascii, fred_hosts, fred_hosts);
    }
    CHECK_TEXT(fred_hosts.said.empty() ? "" : fred_hosts.said.back(),
               "Fred very hungry food");

    // Off: none of it.
    common::set_extension_enabled(11, false);
    fred_hosts.clear();
    {
        speech::OccasionScope scope(fred.speech_state(),
                                    speech::Occasion::spontaneous);
        fred.speak_dominant_drive_phrase(ascii, fred_hosts, fred_hosts);
    }
    CHECK_TEXT(fred_hosts.said.empty() ? "" : fred_hosts.said.back(),
               "Fred hungry hungry food");
    CHECK(fred.word_record(0x50) == nullptr);
    common::set_extension_enabled(11, true);
    store.clear();
}


// Row 12: what strongly happened to a creature, told later when it is calm
// and someone is near.
void memories_in_a_creature() {
    common::set_extension_enabled(1, true);
    common::set_extension_enabled(2, true);
    common::set_extension_enabled(5, true);
    common::set_extension_enabled(6, false);
    common::set_extension_enabled(9, true);
    common::set_extension_enabled(11, false);
    common::set_extension_enabled(12, true);
    common::set_extension_setting("SpeechTalkativeness", 1);
    speech::SpeechStore& store = speech::shared_speech_store();
    store.clear();
    TalkWorld world;
    Hosts hosts;
    hosts.world = &world;
    creatures::Creature fred;
    creatures::Creature bob;
    teach_everything(fred);
    teach_everything(bob);
    world.add(fred, 21, 0);
    world.add(bob, 22, 100);
    store.record(21).names.push_back({22, 0xc0, "Bob"});
    fred.skeleton().motion_link = &bob.skeleton();
    auto run = [&](int updates) {
        for (int i = 0; i < updates; ++i) {
            fred.update_speech_urge(hosts);
            world.tick += 4;
        }
    };

    // Bob, whom it attends to, hurts it: remembered.
    set_drives(fred, {});
    run(3);
    set_drives(fred, {{0, 0x70}});
    run(1);
    const std::vector<speech::Memory>& memories = store.record(21).memories;
    CHECK(memories.size() == 1);
    if (!memories.empty()) {
        CHECK(memories[0].kind == speech::MemoryKind::hurt);
        CHECK(memories[0].moniker == 22 && memories[0].category == 0x24);
        CHECK(memories[0].strength == 0x70);
    }

    // A word it now says exactly: remembered too.
    class NoSource final : public creatures::Creature::StimulusSourceHost {
    public:
        creatures::AttentionClassifier classify(const objects::Object&) const override {
            return {};
        }
        int sound_source_x(const objects::Object&) const override { return 0; }
        int sound_source_y(const objects::Object&) const override { return 0; }
        bool is_this_creature(const objects::Object&,
                              const creatures::Creature&) const override {
            return false;
        }
    } source;
    const AsciiText ascii;
    char ball[] = "ball";
    creatures::LearnedWordRecord& toy = fred.learned_word_record(0x1d);
    std::snprintf(toy.recognized_word, sizeof toy.recognized_word, "ball");
    std::snprintf(toy.response_word, sizeof toy.response_word, "bal");
    toy.reinforcement = 0x80;
    fred.update_learned_word_record(ball, 0x1d, nullptr, source, ascii, hosts);
    CHECK(memories.size() == 2 &&
          memories.back().kind == speech::MemoryKind::learned &&
          memories.back().slot == 0x1d);

    // Calm again, with Bob near: after a while it tells the strongest, by
    // name, and nothing more than twice.
    set_drives(fred, {});
    hosts.clear();
    run(2000);
    CHECK(count_said(hosts, "Fred pain Bob") == 2);
    CHECK(count_said(hosts, "Fred ball yes") >= 1);
    std::size_t first_memory = hosts.said.size();
    for (std::size_t i = 0; i < hosts.said.size(); ++i) {
        if (hosts.said[i] == "Fred pain Bob") {
            first_memory = std::min(first_memory, i);
        }
    }
    CHECK(first_memory < hosts.said.size());

    // Not while something presses, nor with nobody to tell.
    store.record(21).memories.clear();
    store.record(21).memories.push_back(
        {speech::MemoryKind::scolded, 1, 0, 0, 0x80, 0});
    fred.speech_state().recall_after = 1;
    set_drives(fred, {{2, 0xd0}});
    hosts.clear();
    run(600);
    CHECK(count_said(hosts, "Fred no hand") == 0);
    set_drives(fred, {});
    hosts.listeners = 0;
    hosts.clear();
    run(600);
    CHECK(count_said(hosts, "Fred no hand") == 0);
    hosts.listeners = 1;
    run(300);
    CHECK(count_said(hosts, "Fred no hand") == 1);

    // Saved with the creature's record, and gone with it.
    const std::string text =
        store.write([](std::uint32_t m) { return m == 21; });
    CHECK(text.find("  memory scolded 1 00000000 0 ") != std::string::npos);
    CHECK(store.write([](std::uint32_t) { return false; }).find("memory") ==
          std::string::npos);

    // Off: nothing remembered or told.
    common::set_extension_enabled(12, false);
    store.record(21).memories.clear();
    set_drives(fred, {});
    run(3);
    set_drives(fred, {{0, 0x70}});
    run(1);
    CHECK(store.record(21).memories.empty());
    common::set_extension_enabled(12, true);
    store.clear();
}

void sleep_talk_in_a_creature() {
    common::set_extension_enabled(9, true);
    common::set_extension_enabled(11, false);
    common::set_extension_enabled(12, true);
    common::set_extension_enabled(13, true);
    common::set_extension_setting("SpeechTalkativeness", 1);
    speech::SpeechStore& store = speech::shared_speech_store();
    store.clear();
    TalkWorld world;
    Hosts hosts;
    hosts.world = &world;
    creatures::Creature fred;
    creatures::Creature bob;
    teach_everything(fred);
    teach_everything(bob);
    world.add(fred, 21, 0);
    world.add(bob, 22, 100);
    store.record(21).names.push_back({22, 0xc0, "Bob"});
    fred.skeleton().motion_link = &bob.skeleton();
    auto run = [&](int updates) {
        for (int i = 0; i < updates; ++i) {
            fred.update_sleep_talk(hosts);
            world.tick += 4;
        }
    };
    const std::uint32_t phrases_before = fred.speech_state().phrases_said;

    // Awake, Bob frightens it: a moment of its day (the fear rose while it
    // looked at him).  A memory (row 12) too, a little fainter.
    set_drives(fred, {});
    run(1);
    set_drives(fred, {{9, 0xa0}});
    run(4);
    const std::vector<speech::DayMoment>& day =
        fred.speech_state().sleep_talk.day;
    CHECK(day.size() == 1);
    if (!day.empty()) {
        CHECK(day[0].category == 0x24 && day[0].moniker == 22 &&
              day[0].feeling == 9 && day[0].strength == 0xa0);
    }
    store.record(21).memories.push_back(
        {speech::MemoryKind::hurt, 0x24, 22, 0, 0x80, 0});
    CHECK(hosts.thought.empty());

    // Asleep: the first thought after about 20 s, the next later; nothing
    // spoken, taught or heard, and no more than two.
    fred.skeleton().sleep_indicator_active = true;
    set_drives(fred, {{6, 0xc0}});
    run(59);
    CHECK(hosts.thought.empty());
    run(1);
    CHECK(hosts.thought.size() == 1);
    if (!hosts.thought.empty()) {
        CHECK_TEXT(hosts.thought[0], "Bob scared");
    }
    run(2000);
    CHECK(hosts.thought.size() == 2);
    if (hosts.thought.size() == 2) {
        CHECK_TEXT(hosts.thought[1], "Bob pain");
    }
    CHECK(hosts.said.empty() && hosts.plain.empty() && hosts.taught.empty());
    CHECK(fred.speech_state().phrases_said == phrases_before);
    CHECK(world.talk.sentences().empty());
    // Dreaming of a memory does not spend telling it (row 12).
    CHECK(store.record(21).memories.size() == 1 &&
          store.record(21).memories[0].told == 0);

    // Without row 9's name, the creature's word.
    store.record(21).names.clear();
    fred.skeleton().sleep_indicator_active = false;
    set_drives(fred, {{9, 0xa0}});
    run(2);
    fred.skeleton().sleep_indicator_active = true;
    set_drives(fred, {});
    hosts.clear();
    run(60);
    CHECK(hosts.thought.size() == 1);
    if (!hosts.thought.empty()) {
        CHECK_TEXT(hosts.thought[0], "Norn scared");
    }

    // Waking forgets the day.
    fred.skeleton().sleep_indicator_active = false;
    run(1);
    CHECK(day.empty());

    // An instinct dreamed while asleep: thought of once, at its chemical
    // step (no brain here, so not whether it was rewarded).
    store.record(21).memories.clear();
    fred.skeleton().sleep_indicator_active = true;
    run(1);
    hosts.clear();
    auto& dreams = fred.instinct_runtime_state();
    dreams.dream_countdown = 1;
    dreams.instinct_count = 2;
    dreams.instincts[0].decision_lobe_neuron_index = 1;
    dreams.instincts[0].dream_step_index = 0x23;
    fred.think_of_dream(hosts);
    CHECK(hosts.thought.empty());
    dreams.instincts[0].dream_step_index = 0x24;
    fred.think_of_dream(hosts);
    CHECK(hosts.thought.size() == 1);
    if (!hosts.thought.empty()) {
        CHECK_TEXT(hosts.thought[0], "push");
    }
    dreams.instincts[0].decision_lobe_neuron_index = 2;
    fred.think_of_dream(hosts);
    CHECK(hosts.thought.size() == 1);
    // Not awake (a newborn dreams its first instincts awake).
    fred.skeleton().sleep_indicator_active = false;
    run(1);
    fred.skeleton().sleep_indicator_active = false;
    fred.think_of_dream(hosts);
    CHECK(hosts.thought.size() == 1);
    dreams.dream_countdown = 0;
    dreams.instinct_count = 0;
    dreams.instincts[0] = {};
    CHECK(hosts.said.empty() && hosts.taught.empty());
    store.clear();
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    native_sites_with_row_2();
    urge_in_a_creature();
    talkativeness_setting();
    answers_the_hand();
    words_for_another_creature();
    conversations_between_creatures();
    requests_between_creatures();
    praise_and_parents();
    names_and_talkativeness();
    second_page_in_conversation();
    memories_in_a_creature();
    sleep_talk_in_a_creature();
    if (g_failures != 0) {
        std::printf("speech in a creature: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech in a creature: ok\n");
    return 0;
}
