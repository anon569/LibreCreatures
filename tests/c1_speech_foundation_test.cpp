// The speech extension's foundations (creatures/speech/, docs/extensions.md):
// its own random numbers, the reward and punishment inputs read from the
// genome's rules, the snapshot the planner reads, and the `speech` lab
// trace -- and that none of it changes what a creature says natively, or
// the C runtime's random sequence.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "brain/brain.hpp"
#include "common/extensions.hpp"
#include "brain/lobe.hpp"
#include "brain/rules.hpp"
#include "creatures/creature.hpp"
#include "creatures/speech/reinforcement_signal.hpp"
#include "creatures/speech/snapshot.hpp"
#include "creatures/speech/speech_random.hpp"
#include "creatures/speech/speech_state.hpp"
#include "creatures/speech/speech_trace.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace creatures = creatures1::creatures;
namespace speech = creatures1::creatures::speech;
namespace brain = creatures1::brain;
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

// ---- hosts ----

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

struct Heard {
    std::vector<std::string> said;           // Speak / SpeakTextWithVoice
    std::vector<std::uint32_t> taught;       // event-7 word slots
};

class SpeechOutput final : public creatures::Creature::CreatureSpeechHost {
public:
    explicit SpeechOutput(Heard& heard) : heard_(heard) {}
    void speak(creatures::Creature&, std::string_view phrase) override {
        heard_.said.emplace_back(phrase);
    }

private:
    Heard& heard_;
};

class PhraseHost final : public creatures::Creature::CreatureSpeechPhraseHost {
public:
    explicit PhraseHost(Heard& heard) : heard_(heard) {}
    objects::Object& object_for_creature(
        creatures::Creature& creature) const override {
        return creature.skeleton();
    }
    std::int32_t attention_record_index(const objects::Object&) const override {
        return 0x24;  // a norn: word 0x34
    }
    void speak_text_with_voice(creatures::Creature&, std::string_view phrase,
                               std::int32_t& delay) override {
        heard_.said.emplace_back(phrase);
        delay = 3;
    }
    void queue_speech_event(objects::Object&, std::uint32_t slot,
                            std::int32_t) override {
        heard_.taught.push_back(slot);
    }

private:
    Heard& heard_;
};

void name_creature(creatures::Creature& creature, const char* name) {
    creatures::LearnedWordRecord& record = creature.learned_word_record(0x10);
    std::snprintf(record.recognized_word, sizeof record.recognized_word, "%s",
                  name);
    std::snprintf(record.response_word, sizeof record.response_word, "%s",
                  name);
    record.reinforcement = 0xff;
}

brain::SVRule rule(std::initializer_list<brain::SVRuleToken> tokens) {
    brain::SVRule result;
    std::size_t i = 0;
    for (const brain::SVRuleToken token : tokens) {
        result.tokens[i++] = static_cast<std::uint8_t>(token);
    }
    return result;
}

// ---- tests ----

void own_random_numbers() {
    // The extension's generator is reproducible from its seed and never
    // draws from the C runtime.
    std::srand(1234);
    const int first = std::rand();
    const int second = std::rand();

    std::srand(1234);
    speech::SpeechRandom a(42);
    speech::SpeechRandom b(42);
    std::set<std::uint32_t> seen;
    for (int i = 0; i < 1000; ++i) {
        const std::uint32_t value = a.below(1000);
        CHECK(value == b.below(1000));
        CHECK(value < 1000);
        seen.insert(value);
    }
    CHECK(seen.size() > 500);  // spread, not stuck
    CHECK(a.below(0) == 0);
    CHECK(!a.chance(1, 0));
    CHECK(a.chance(5, 5));
    CHECK(!a.chance(0, 5));
    int hits = 0;
    for (int i = 0; i < 6000; ++i) {
        hits += a.chance(1, 6) ? 1 : 0;
    }
    CHECK(hits > 800 && hits < 1200);
    CHECK(std::rand() == first);
    CHECK(std::rand() == second);
}

void reinforcement_channels() {
    using T = brain::SVRuleToken;
    // The stock decision lobe: type 0 adds and is grown by chem0 (Reward),
    // type 1 subtracts and is grown by chem1 (Punishment).
    const brain::SVRule state =
        rule({T::state, T::plus, T::type0, T::minus, T::type1});
    const brain::SVRule chem0 = rule({T::chem0});
    const brain::SVRule chem1 = rule({T::chem1});
    speech::ReinforcementChannels stock =
        speech::identify_reinforcement_channels(state, chem0, chem1);
    CHECK(stock.known());
    CHECK(stock.reward == 0 && stock.punishment == 1);

    // A genome that subtracts type 0 and adds type 1: the roles swap.
    const brain::SVRule swapped_state =
        rule({T::state, T::minus, T::type0, T::plus, T::type1});
    speech::ReinforcementChannels swapped =
        speech::identify_reinforcement_channels(swapped_state, chem0, chem1);
    CHECK(swapped.reward == 1 && swapped.punishment == 0);

    // Type 0 as the first operand counts as added; anded sums count too.
    speech::ReinforcementChannels first = speech::identify_reinforcement_channels(
        rule({T::anded0, T::minus, T::type1}), rule({T::chem2}),
        rule({T::stw, T::times, T::chem3}));
    CHECK(first.reward == 2 && first.punishment == 3);

    // Not identifiable: one chemical grows both, a rule reads none, the
    // state rule does not say, or the chemical sits after <end>.
    CHECK(!speech::identify_reinforcement_channels(state, chem0, chem0).known());
    CHECK(!speech::identify_reinforcement_channels(state, rule({T::one}), chem1)
               .known());
    CHECK(!speech::identify_reinforcement_channels(
               rule({T::state, T::times, T::type0, T::minus, T::type1}), chem0,
               chem1)
               .known());
    CHECK(speech::rule_chemical_input(rule({T::one, T::end, T::chem2})) == -1);
    // Genome bytes are read modulo 30, as the game loads them.
    brain::SVRule wrapped;
    wrapped.tokens[0] = static_cast<std::uint8_t>(30 + 7);  // chem2
    CHECK(speech::rule_chemical_input(wrapped) == 2);
    CHECK(speech::dendrite_type_sign(state, 0) == 1);
    CHECK(speech::dendrite_type_sign(state, 1) == -1);
}

void snapshot() {
    creatures::Creature creature;
    auto& drives = creature.control_state().goal_direction_drive_levels;
    drives.hunger = 0x90;
    drives.fear = 0x90;  // a tie keeps the earlier drive, as native does
    drives.pain = 0x10;
    creature.learned_word_record(0x16).reinforcement = 0xc8;
    creature.goal_direction_weight_matrix()[6][2] = -40;

    const speech::SpeechSnapshot shot = speech::take_speech_snapshot(creature, 6);
    CHECK(shot.drives[2] == 0x90 && shot.drives[9] == 0x90);
    CHECK(shot.drives[0] == 0x10);
    CHECK(speech::dominant_drive(shot) == 2);
    CHECK(shot.word_strength[0x16] == 0xc8);
    CHECK(shot.goal_weights[6][2] == -40);
    CHECK(shot.attended_category == 6);
    CHECK(shot.action == 0);  // a fresh creature's action is 0
    CHECK(!shot.asleep && !shot.dead);
    CHECK(!shot.reinforcement_known);  // no brain yet

    CHECK(speech::take_speech_snapshot(creature, -1).attended_category == -1);
    CHECK(speech::take_speech_snapshot(creature, 40).attended_category == -1);
}

void occasions() {
    creatures::Creature creature;
    speech::SpeechState& state = creature.speech_state();
    CHECK(state.occasion == speech::Occasion::script);
    {
        const speech::OccasionScope outer(state, speech::Occasion::spontaneous);
        CHECK(state.occasion == speech::Occasion::spontaneous);
        {
            const speech::OccasionScope inner(state, speech::Occasion::asked_what);
            CHECK(state.occasion == speech::Occasion::asked_what);
        }
        CHECK(state.occasion == speech::Occasion::spontaneous);
    }
    CHECK(state.occasion == speech::Occasion::script);
    CHECK(std::strcmp(speech::occasion_name(speech::Occasion::urge), "urge") == 0);
}

// With the speech rows off, the native phrases are word for word what they
// were, draw the same number of rand() values, and are traced with their
// occasion.
void native_phrases_unchanged(const std::string& trace_path) {
    creatures1::common::set_extension_enabled(1, false);
    creatures1::common::set_extension_enabled(2, false);
    const AsciiText text;
    Heard heard;
    SpeechOutput output(heard);
    PhraseHost phrase(heard);

    creatures::Creature creature;
    std::srand(99);
    creature.initialize_default_vocabulary();
    name_creature(creature, "Fred");
    auto& drives = creature.control_state().goal_direction_drive_levels;

    // Drive phrases: no rand().
    struct DriveCase {
        std::size_t drive;
        std::uint8_t level;
        const char* expected;
    };
    const DriveCase cases[] = {
        {2, 0x80, "Fred food"},   {0, 0x80, "Fred pain"},
        {9, 0x80, "Fred run"},    {7, 0x80, "come Norn"},
        {8, 0x80, "run Norn"},    {12, 0x80, "Fred friendly"},
        {2, 0x30, "Fred yes"},    {1, 0x80, "get yes Fred"},
    };
    for (const DriveCase& c : cases) {
        for (std::size_t i = 0; i < 16; ++i) {
            drives[i] = 0;
        }
        drives[c.drive] = c.level;
        heard.said.clear();
        std::srand(5);
        const int next = std::rand();
        std::srand(5);
        creature.speak_dominant_drive_phrase(text, phrase, output);
        CHECK(heard.said.size() == 1);
        CHECK(!heard.said.empty() && heard.said.back() == c.expected);
        CHECK(std::rand() == next);
    }

    // The action phrase draws one rand() (the name roll) when the creature
    // attends to nothing, and teaches the verb (and the name, when said).
    for (unsigned seed = 1; seed < 40; ++seed) {
        std::srand(seed);
        const bool with_name = std::rand() % 3 == 0;
        const int next = std::rand();
        heard.said.clear();
        heard.taught.clear();
        std::srand(seed);
        {
            const speech::OccasionScope scope(creature.speech_state(),
                                              speech::Occasion::spontaneous);
            creature.speak_action_phrase(text, phrase, output);  // action 0
        }
        CHECK(std::rand() == next);
        const std::string expected = with_name ? "Fred look" : "look";
        CHECK(heard.said.size() == 2);  // SpeakTextWithVoice, then Speak
        CHECK(heard.said.size() == 2 && heard.said[0] == expected &&
              heard.said[1] == expected);
        const std::vector<std::uint32_t> taught =
            with_name ? std::vector<std::uint32_t>{0x34, 0x4a}
                      : std::vector<std::uint32_t>{0x4a};
        CHECK(heard.taught == taught);
    }

    // Each phrase above is one `speech` trace line with its occasion.
    std::ifstream file(trace_path);
    std::stringstream lines;
    lines << file.rdbuf();
    const std::string trace = lines.str();
    CHECK(trace.find("\tspeech\tmoniker=") != std::string::npos);
    CHECK(trace.find("why=script said=\"Fred food\"") != std::string::npos);
    CHECK(trace.find("why=spontaneous said=\"look\"") != std::string::npos ||
          trace.find("why=spontaneous said=\"Fred look\"") != std::string::npos);
    CHECK(trace.find("native=drive") != std::string::npos);
    CHECK(trace.find("drives=") != std::string::npos);
}

}  // namespace

int main() {
    // The trace reads its settings once, at its first use.
    const std::string trace_path = "c1_speech_foundation_test.trace";
    std::remove(trace_path.c_str());
    setenv("C1_LAB_TRACE", trace_path.c_str(), 1);
    setenv("C1_LAB_TRACE_CATEGORIES", "speech", 1);

    own_random_numbers();
    reinforcement_channels();
    snapshot();
    occasions();
    native_phrases_unchanged(trace_path);
    if (g_failures != 0) {
        std::printf("speech foundation: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech foundation: ok\n");
    return 0;
}
