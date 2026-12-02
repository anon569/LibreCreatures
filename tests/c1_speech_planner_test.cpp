// The speech planner and the urge to speak (creatures/speech/planner.*,
// urge.*; docs/extensions.md rows 1 and 2), as tables over snapshots.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "creatures/speech/planner.hpp"
#include "creatures/speech/urge.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace speech = creatures1::creatures::speech;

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

constexpr int kNorn = 0x24;
constexpr int kGrendel = 0x25;

// A creature that knows every native word exactly (as after the learning
// computer and the hand), called Fred.
struct World {
    std::array<std::string, speech::kSpokenWordCount> text;
    std::array<const char*, speech::kSpokenWordCount> words{};

    World() {
        const char* verbs[16] = {"stay", "push", "pull", "stop", "come", "run",
                                 "get",  "drop", "why",  "rest", "west", "east",
                                 "aaa",  "bbb",  "ccc",  "ddd"};
        const char* nouns[40] = {
            "",        "hand",    "button", "nature",  "herb",   "egg",
            "food",    "drink",   "dispenser", "music", "animal", "heat",
            "comfort", "toy",     "bigtoy", "weed",    "",       "",
            "",        "",        "",       "",        "",       "",
            "",        "",        "vehicle", "lift",   "computer", "gadget",
            "cannon",  "",        "",       "",        "",       "",
            "Norn",    "Grendel", "",       ""};
        const char* feelings[16] = {
            "pain", "sad",   "hungry", "cold",  "hot",   "tired",
            "sleepy", "lonely", "crowded", "scared", "bored", "angry",
            "friendly", "blib", "wib",  "blub"};
        for (std::size_t i = 0; i < 16; ++i) {
            text[i] = verbs[i];
            text[0x38 + i] = feelings[i];
        }
        for (std::size_t i = 1; i < 40; ++i) {
            text[0x10 + i] = nouns[i];
        }
        text[0x10] = "Fred";
        text[0x48] = "yes";
        text[0x49] = "no";
        text[0x4a] = "look";
        text[0x4b] = "what";
        // Row 11: the second page.
        const char* extra[14] = {"want",   "more",  "very", "like", "hate",
                                 "happy",  "help",  "hello", "thanks",
                                 "buddy",  "who",   "where", "play", "baby"};
        for (std::size_t i = 0; i < 14; ++i) {
            text[0x50 + i] = extra[i];
        }
        refresh();
    }
    void refresh() {
        for (std::size_t i = 0; i < text.size(); ++i) {
            words[i] = text[i].c_str();
        }
    }
};

speech::SpeechSnapshot knowing_everything() {
    speech::SpeechSnapshot s;
    s.word_strength.fill(0xff);
    return s;
}

std::string say(speech::Utterance u, const World& world) {
    return speech::render_utterance(u, world.words);
}

speech::PlanRequest native(speech::Occasion occasion, speech::NativeForm form) {
    speech::PlanRequest request;
    request.occasion = occasion;
    request.form = form;
    request.own_category = kNorn;
    return request;
}

// ---- the planner ----

void drive_phrases_keep_native_words() {
    const World world;
    const speech::PlanRequest roll =
        native(speech::Occasion::spontaneous, speech::NativeForm::drive);
    struct Case {
        std::size_t drive;
        std::uint8_t level;
        const char* native;    // what the native phrase says
        const char* expected;  // what the plan says
    };
    const Case cases[] = {
        {2, 0x80, "Fred food", "Fred hungry food"},
        {2, 0xc0, "Fred food", "Fred hungry hungry food"},
        {0, 0x80, "Fred pain", "Fred pain"},
        {0, 0xc0, "Fred pain", "Fred pain pain"},
        {9, 0x80, "Fred run", "Fred scared run"},
        {7, 0x80, "come Norn", "lonely come Norn"},
        {8, 0x80, "run Norn", "crowded run Norn"},
        {1, 0x80, "get yes Fred", "Fred sad get yes"},
        {5, 0x80, "Fred tired", "Fred tired"},
        {12, 0x80, "Fred friendly", "Fred friendly"},
        {13, 0xc0, "Fred blib", "Fred blib"},  // unused drives: no repeat
        {2, 0x30, "Fred yes", "Fred yes"},     // content
    };
    for (const Case& c : cases) {
        speech::SpeechSnapshot s = knowing_everything();
        s.drives[c.drive] = c.level;
        const speech::Utterance u =
            speech::plan_utterance(s, speech::PlannerMemory{}, roll);
        CHECK_TEXT(say(u, world), c.expected);
        // Every native word is still there.
        const std::string said = " " + say(u, world) + " ";
        std::string native_words = c.native;
        std::size_t start = 0;
        while (start <= native_words.size()) {
            std::size_t end = native_words.find(' ', start);
            if (end == std::string::npos) {
                end = native_words.size();
            }
            const std::string word = native_words.substr(start, end - start);
            CHECK(said.find(" " + word + " ") != std::string::npos);
            start = end + 1;
        }
    }
}

void added_words_only_when_known() {
    const World world;
    speech::SpeechSnapshot s = knowing_everything();
    s.drives[2] = 0x80;
    s.word_strength[0x3a] = 0x40;  // "hungry" not learned yet: babble
    const speech::Utterance u = speech::plan_utterance(
        s, speech::PlannerMemory{},
        native(speech::Occasion::spontaneous, speech::NativeForm::drive));
    CHECK_TEXT(say(u, world), "Fred food");  // exactly native

    // A native word is said however poorly it is known (native babble).
    s.word_strength[0x16] = 0x20;
    const speech::Utterance babble = speech::plan_utterance(
        s, speech::PlannerMemory{},
        native(speech::Occasion::spontaneous, speech::NativeForm::drive));
    CHECK_TEXT(say(babble, world), "Fred food");
}

void asking_names_what_helped() {
    const World world;
    speech::SpeechSnapshot s = knowing_everything();
    s.drives[2] = 0x90;
    const speech::PlanRequest sayn =
        native(speech::Occasion::script, speech::NativeForm::drive);
    const speech::PlanRequest roll =
        native(speech::Occasion::spontaneous, speech::NativeForm::drive);

    // No experience yet: the native hint.
    speech::Utterance u = speech::plan_utterance(s, {}, sayn);
    CHECK_TEXT(say(u, world), "Fred hungry food");
    CHECK(!u.from_experience);

    // Herbs have fed it best: asking, it says so.  Not when it only
    // remarks on its hunger (the native roll), so asking stays its own act.
    s.goal_weights[6][2] = 20;  // food
    s.goal_weights[4][2] = 60;  // herb
    u = speech::plan_utterance(s, {}, sayn);
    CHECK_TEXT(say(u, world), "Fred hungry herb");
    CHECK(u.from_experience && u.object_category == 4);
    CHECK_TEXT(say(speech::plan_utterance(s, {}, roll), world),
               "Fred hungry food");

    // Weights below the threshold are not experience.
    speech::SpeechSnapshot weak = knowing_everything();
    weak.drives[5] = 0x90;
    weak.goal_weights[11][5] = speech::kExperienceWeight - 1;
    CHECK(speech::best_reliever(weak, 5) == -1);
    CHECK_TEXT(say(speech::plan_utterance(weak, {}, sayn), world), "Fred tired");
    weak.goal_weights[11][5] = speech::kExperienceWeight;
    CHECK(speech::best_reliever(weak, 5) == 11);
    CHECK_TEXT(say(speech::plan_utterance(weak, {}, sayn), world),
               "Fred tired heat");
    // Category 0 (the creature itself) is never an answer.
    weak.goal_weights[0][5] = 200;
    CHECK(speech::best_reliever(weak, 5) == 11);
}

void facing_a_grendel() {
    const World world;
    speech::SpeechSnapshot s = knowing_everything();
    s.drives[9] = 0x90;
    s.attended_category = kGrendel;
    const speech::Utterance u = speech::plan_utterance(
        s, {}, native(speech::Occasion::spontaneous, speech::NativeForm::drive));
    CHECK_TEXT(say(u, world), "Fred scared run Grendel");
    CHECK(u.frame == speech::Frame::address);
}

void action_phrases() {
    const World world;
    const speech::PlanRequest what =
        native(speech::Occasion::asked_what, speech::NativeForm::action);
    speech::SpeechSnapshot s = knowing_everything();
    s.action = 1;  // push
    s.attended_category = 13;  // toy
    CHECK_TEXT(say(speech::plan_utterance(s, {}, what), world), "Fred push toy");
    s.attended_category = -1;
    CHECK_TEXT(say(speech::plan_utterance(s, {}, what), world), "Fred push");
    s.action = 9;  // rest: names no target
    s.attended_category = 13;
    CHECK_TEXT(say(speech::plan_utterance(s, {}, what), world), "Fred rest");
    s.action = 0;  // native: "look"
    CHECK_TEXT(say(speech::plan_utterance(s, {}, what), world), "Fred look toy");
    s.action = 12;  // native says nothing
    CHECK(speech::plan_utterance(s, {}, what).empty());
    s.action = -1;
    CHECK(speech::plan_utterance(s, {}, what).empty());
    CHECK(speech::action_word_slot(5) == 5 && speech::action_word_slot(0) == 0x4a);
    CHECK(speech::action_names_target(7) && !speech::action_names_target(8));
}

void reactions() {
    const World world;
    speech::PlannerMemory memory;
    memory.valid = true;
    speech::SpeechSnapshot s = knowing_everything();
    s.reinforcement_known = true;
    const speech::PlanRequest urge;  // the urge's own occasion

    // Nothing changed, nothing pressing: nothing to say.
    CHECK(speech::plan_utterance(s, memory, urge).empty());

    s.reward = 0x60;
    CHECK_TEXT(say(speech::plan_utterance(s, memory, urge), world), "yes");
    s.reward = 0;
    s.punishment = 0x60;
    CHECK_TEXT(say(speech::plan_utterance(s, memory, urge), world), "no");
    s.punishment = 0;
    s.drives[0] = 0x50;  // a sudden pain beats a pressing hunger
    s.drives[2] = 0xb0;
    CHECK_TEXT(say(speech::plan_utterance(s, memory, urge), world), "pain");
    s.word_strength[0x38] = 0x20;  // "pain" unknown: "no"
    CHECK_TEXT(say(speech::plan_utterance(s, memory, urge), world), "no");

    // An unknown reward signal (custom genome) is never read.
    speech::SpeechSnapshot custom = knowing_everything();
    custom.reward = 0xff;
    CHECK(speech::plan_reaction(custom, memory).empty());
    // Nor before a first snapshot.
    s.drives[0] = 0x50;
    CHECK(speech::plan_reaction(s, speech::PlannerMemory{}).empty());
}

// ---- row 11: the second page's words ----

speech::SpeechSnapshot with_second_page() {
    speech::SpeechSnapshot s = knowing_everything();
    s.extra_words = true;
    return s;
}

void second_page_in_sentences() {
    const World world;
    const speech::PlanRequest roll =
        native(speech::Occasion::spontaneous, speech::NativeForm::drive);
    const speech::PlanRequest asking =
        native(speech::Occasion::script, speech::NativeForm::drive);

    // "very" instead of the feeling said twice, in sentences and answers.
    speech::SpeechSnapshot s = with_second_page();
    s.drives[2] = 0xc0;
    CHECK_TEXT(say(speech::plan_need(s, roll), world), "Fred very hungry food");
    s.drives[2] = 0x80;
    CHECK_TEXT(say(speech::plan_need(s, roll), world), "Fred hungry food");
    s.drives[2] = 0xc0;
    speech::HeardSentence hungry;
    hungry.slots = {0x3a};
    CHECK_TEXT(say(speech::plan_answer(s, hungry, false), world),
               "yes very hungry");
    // Babbled while untaught, as the native words are.
    World babbling;
    babbling.text[0x52] = "dibu";
    babbling.refresh();
    CHECK_TEXT(say(speech::plan_need(s, roll), babbling), "Fred dibu hungry food");
    // Without the second page, as before.
    s.extra_words = false;
    CHECK_TEXT(say(speech::plan_need(s, roll), world),
               "Fred hungry hungry food");

    // "want": asked, it names what it knows helps.
    s = with_second_page();
    s.drives[2] = 0x80;
    s.goal_weights[0x0d][2] = 40;  // toys have fed it (somehow)
    CHECK_TEXT(say(speech::plan_need(s, asking), world), "Fred hungry want toy");
    // Bored with a toy at hand: "want play".
    s = with_second_page();
    s.drives[10] = 0x80;
    s.attended_category = 0x0d;
    CHECK_TEXT(say(speech::plan_need(s, roll), world), "Fred bored want play");
    s.attended_category = 6;
    CHECK_TEXT(say(speech::plan_need(s, roll), world), "Fred bored");

    // "help" in great pain or fear; the least needed words make room.
    s = with_second_page();
    s.drives[0] = 0xd0;
    CHECK_TEXT(say(speech::plan_need(s, roll), world), "Fred very pain help");
    s.drives[0] = 0;
    s.drives[9] = 0xd0;
    s.attended_category = kGrendel;
    CHECK_TEXT(say(speech::plan_need(s, roll), world), "Fred run Grendel help");
    s.drives[9] = 0x80;
    CHECK_TEXT(say(speech::plan_need(s, roll), world), "Fred scared run Grendel");
}

void second_page_in_reactions() {
    const World world;
    speech::PlannerMemory memory;
    memory.valid = true;
    speech::SpeechSnapshot s = with_second_page();
    s.reinforcement_known = true;

    // Rewarded with nothing wanting: happy.
    s.reward = 0x60;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "yes Fred happy");
    // Wanting: thanks to the hand or a creature; more of what relieves the
    // drive; else it likes the thing.
    s.drives[2] = 0x80;
    s.attended_category = 1;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "yes thanks hand");
    s.attended_category = kNorn;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "yes thanks Norn");
    s.attended_category = 6;
    s.goal_weights[6][2] = 40;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "yes more food");
    s.goal_weights[6][2] = 0;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "like food");
    // "like" only once it says it right; never beside "yes".
    s.word_strength[speech::kLikeSlot] = 0x30;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "yes food");
    s.word_strength[speech::kLikeSlot] = 0xff;
    s.attended_category = -1;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "yes");

    // Punished: it hates what did it ("no" until it says "hate" right).
    // Hurt: what did it.
    s.reward = 0;
    s.punishment = 0x60;
    s.attended_category = 1;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "hate hand");
    s.word_strength[speech::kHateSlot] = 0x30;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "no hand");
    s.word_strength[speech::kHateSlot] = 0xff;
    s.attended_category = -1;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "no");
    s.attended_category = 1;
    s.punishment = 0;
    s.drives[0] = 0x50;
    s.attended_category = kGrendel;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "pain Grendel");

    // Without the second page, as before.
    s.extra_words = false;
    CHECK_TEXT(say(speech::plan_reaction(s, memory), world), "pain");
}

void urge_picks_what_matters() {
    const World world;
    speech::PlannerMemory memory;
    memory.valid = true;
    memory.last_spoken_action = 1;
    const speech::PlanRequest urge = {speech::Occasion::urge,
                                      speech::NativeForm::none, kNorn};
    speech::SpeechSnapshot s = knowing_everything();
    s.action = 1;
    // A known action, nothing pressing: nothing.
    CHECK(speech::plan_utterance(s, memory, urge).empty());
    // A new action is worth a word.
    s.action = 4;
    s.attended_category = kNorn;
    CHECK_TEXT(say(speech::plan_utterance(s, memory, urge), world),
               "Fred come Norn");
    // A pressing drive outranks it.
    s.drives[10] = 0x90;
    CHECK_TEXT(say(speech::plan_utterance(s, memory, urge), world), "Fred bored");
}

void rendering_and_teaching() {
    World world;
    world.text[0x10] = "Bartholomew";
    world.text[0x3a] = "hungryhungry";
    world.refresh();
    speech::SpeechSnapshot s = knowing_everything();
    s.drives[2] = 0xc0;
    speech::Utterance u = speech::plan_utterance(
        s, {}, native(speech::Occasion::spontaneous, speech::NativeForm::drive));
    // "Bartholomew hungryhungry hungryhungry food" is too long: the
    // repeat goes first, then the added feeling; native words stay.
    CHECK_TEXT(say(u, world), "Bartholomew food");
    std::string text = speech::render_utterance(u, world.words);
    CHECK(text.size() <= 24);
    CHECK(u.words.size() == 2);

    // A word with no text is left out (which here leaves room for the
    // feeling).
    world.text[0x16] = "";
    world.refresh();
    speech::Utterance empty_object = speech::plan_utterance(
        s, {}, native(speech::Occasion::spontaneous, speech::NativeForm::drive));
    CHECK_TEXT(say(empty_object, world), "Bartholomew hungryhungry");

    // Teaching: at a native action occasion every word said, the name as
    // the creature's kind word before the voice (native); otherwise only
    // words it knows for sure.
    World plain;
    speech::SpeechSnapshot t = knowing_everything();
    t.action = 1;
    t.attended_category = 13;
    speech::Utterance intent = speech::plan_intent(t);
    speech::render_utterance(intent, plain.words);
    t.word_strength[0x1d] = 0x90;  // "toy" not sure
    std::vector<speech::TeachEvent> all =
        speech::plan_teaching(intent, t, kNorn, true);
    CHECK(all.size() == 3);
    CHECK(all.size() == 3 && all[0].slot == 0x34 && all[0].before_voice);
    CHECK(all.size() == 3 && all[1].slot == 1 && !all[1].before_voice);
    CHECK(all.size() == 3 && all[2].slot == 0x1d);
    std::vector<speech::TeachEvent> sure =
        speech::plan_teaching(intent, t, kNorn, false);
    CHECK(sure.size() == 2);
    // A repeated word is taught once; no own kind, no name teaching.
    speech::SpeechSnapshot h = knowing_everything();
    h.drives[0] = 0xc0;
    speech::Utterance pain = speech::plan_need(h, {});
    speech::render_utterance(pain, plain.words);
    std::vector<speech::TeachEvent> once = speech::plan_teaching(pain, h, -1, true);
    CHECK(once.size() == 1 && once[0].slot == 0x38);
}

// ---- the urge ----

void urge_quiet_when_content() {
    speech::UrgeState state;
    speech::PlannerMemory memory;
    speech::SpeechSnapshot s = knowing_everything();
    s.drives[2] = 0x30;
    int spoke = 0;
    for (int i = 0; i < 2000; ++i) {
        spoke += speech::step_urge(state, s, memory, {}, {}) ? 1 : 0;
        memory.valid = true;
        memory.drives = s.drives;
    }
    CHECK(spoke == 0);
    CHECK(state.urge == 0);
}

int count_utterances(std::uint8_t level, speech::Talkativeness talk,
                     int listeners, int updates) {
    speech::UrgeState state;
    speech::PlannerMemory memory;
    speech::SpeechSnapshot s = knowing_everything();
    s.drives[11] = level;
    speech::UrgeSettings settings;
    settings.talkativeness = talk;
    speech::UrgeEvents events;
    events.listeners = listeners;
    int spoke = 0;
    for (int i = 0; i < updates; ++i) {
        if (speech::step_urge(state, s, memory, events, settings)) {
            // Each time a different sentence, so the repetition guard
            // does not hold it back.
            speech::Utterance u;
            u.words.push_back({static_cast<std::uint8_t>(i % 80), 1});
            CHECK(speech::worth_saying(state, u));
            speech::accept_utterance(state, u, settings);
            ++spoke;
        }
        memory.valid = true;
        memory.drives = s.drives;
    }
    return spoke;
}

void urge_follows_drive_and_setting() {
    // A strong drive held: speaks again after each pause, more for chatty.
    const int normal = count_utterances(0xff, speech::Talkativeness::normal, 1, 4000);
    const int chatty = count_utterances(0xff, speech::Talkativeness::chatty, 1, 4000);
    const int quiet = count_utterances(0xff, speech::Talkativeness::quiet, 1, 4000);
    CHECK(normal > 0);
    CHECK(chatty > normal);
    CHECK(quiet < normal);
    // Not more than once per pause.
    CHECK(normal <= 4000 / speech::kCooldownUpdates);
    // A mild drive alone does not make it speak at the normal setting.
    CHECK(count_utterances(0x80, speech::Talkativeness::normal, 1, 4000) == 0);
    // Nobody in earshot: less.
    CHECK(count_utterances(0xff, speech::Talkativeness::normal, 0, 4000) <= normal);
}

void urge_events() {
    speech::PlannerMemory memory;
    memory.valid = true;
    speech::SpeechSnapshot s = knowing_everything();
    memory.drives = s.drives;
    speech::UrgeState state;
    // A sudden pain speaks at once.
    s.drives[0] = 0xd0;
    CHECK(speech::step_urge(state, s, memory, {}, {}));
    // The same jump while it just spoke: held by the pause.
    speech::Utterance said;
    said.words.push_back({0x38, 1});
    said.score = 0xe0;
    speech::accept_utterance(state, said, {});
    CHECK(!speech::step_urge(state, s, memory, {}, {}));
    // Hearing its own name, a new creature in view, reward: each adds.
    speech::UrgeState fresh;
    speech::SpeechSnapshot calm = knowing_everything();
    speech::PlannerMemory calm_memory;
    calm_memory.valid = true;
    calm_memory.drives = calm.drives;
    speech::UrgeEvents name;
    name.heard_own_name = true;
    CHECK(speech::urge_gain(calm, calm_memory, fresh, name) == speech::kOwnNameGain);
    calm.attended_category = kGrendel;
    CHECK(speech::urge_gain(calm, calm_memory, fresh, {}) == speech::kNewCompanyGain);
    fresh.last_attended = kGrendel;  // already attended: nothing new
    CHECK(speech::urge_gain(calm, calm_memory, fresh, {}) == 0);
    calm.reinforcement_known = true;
    calm.reward = 0x40;
    CHECK(speech::urge_gain(calm, calm_memory, fresh, {}) == 0x40);
    // Asleep: no urge at all.
    calm.asleep = true;
    speech::UrgeState sleeper;
    sleeper.urge = 1000;
    CHECK(!speech::step_urge(sleeper, calm, calm_memory, name, {}));
    CHECK(sleeper.urge == 0);
    // Lonely with nobody around still calls out at full strength.
    speech::SpeechSnapshot lonely = knowing_everything();
    lonely.drives[7] = 0xff;
    speech::UrgeEvents alone;
    alone.listeners = 0;
    speech::UrgeState lone_state;
    CHECK(speech::urge_gain(lonely, {}, lone_state, alone) ==
          (0xff - speech::kPressingDrive) >> 3);
    speech::SpeechSnapshot angry = knowing_everything();
    angry.drives[11] = 0xff;
    CHECK(speech::urge_gain(angry, {}, lone_state, alone) ==
          ((0xff - speech::kPressingDrive) >> 3) / 2);
}

void repetition_guard() {
    speech::UrgeState state;
    speech::Utterance hungry;
    hungry.words = {{0x10, 4}, {0x3a, 2}};
    hungry.score = 0x90;
    CHECK(speech::worth_saying(state, hungry));
    speech::accept_utterance(state, hungry, {});
    CHECK(!speech::worth_saying(state, hungry));
    speech::Utterance hungrier = hungry;
    hungrier.score = 0x90 + speech::kRepeatScoreRise;  // its reason grew
    CHECK(speech::worth_saying(state, hungrier));
    speech::Utterance other = hungry;
    other.words[1].slot = 0x3d;
    CHECK(speech::worth_saying(state, other));
    state.updates += speech::kRepeatUpdates;  // long enough ago
    CHECK(speech::worth_saying(state, hungry));
    CHECK(!speech::worth_saying(state, speech::Utterance{}));

    // Declining keeps half the urge; native speech restarts it.
    state.urge = 300;
    speech::decline_utterance(state);
    CHECK(state.urge == 150);
    state.cooldown = 0;
    speech::note_native_speech(state, {});
    CHECK(state.urge == 0 && state.cooldown == speech::kCooldownUpdates);
}

}  // namespace

// ---- answers to the hand (row 3) ----

speech::HeardSentence heard(std::initializer_list<int> slots) {
    speech::HeardSentence h;
    h.slots.assign(slots.begin(), slots.end());
    return h;
}

void answers_to_the_hand() {
    const World world;
    speech::SpeechSnapshot s = knowing_everything();
    auto answer = [&](std::initializer_list<int> slots, bool confirm = false) {
        return say(speech::plan_answer(s, heard(slots), confirm), world);
    };

    // How it feels: the truth.
    s.drives[2] = 0x90;
    CHECK_TEXT(answer({0x3a}), "yes hungry");          // "hungry"
    CHECK_TEXT(answer({0x10, 0x3a}), "yes hungry");    // "Fred hungry"
    s.drives[2] = 0xc0;
    CHECK_TEXT(answer({0x3a}), "yes hungry hungry");   // urgent, as row 2
    s.drives[2] = 0x20;
    CHECK_TEXT(answer({0x3a}), "no");
    s.drives[9] = 0x10;
    CHECK_TEXT(answer({0x10, 0x41}), "no");            // "Fred scared"
    // A feeling word it hardly knows: "what", so the player sees it.
    s.word_strength[0x41] = 0x30;
    CHECK_TEXT(answer({0x41}), "what");
    s.word_strength[0x41] = 0xff;
    // The answer is always the drive's own level.
    for (int drive = 0; drive < 16; ++drive) {
        for (int level = 0; level < 256; level += 17) {
            speech::SpeechSnapshot t = knowing_everything();
            t.drives[static_cast<std::size_t>(drive)] =
                static_cast<std::uint8_t>(level);
            const speech::Utterance u =
                speech::plan_answer(t, heard({0x38 + drive}), false);
            const bool yes = !u.words.empty() && u.words[0].slot == 0x48;
            CHECK(yes == (level >= speech::kPressingDrive));
            CHECK(u.drive == drive);
        }
    }

    // Its name alone: "yes".
    CHECK_TEXT(answer({0x10}), "yes");

    // Commands.
    CHECK_TEXT(answer({4, 0x11}), "");                 // "come hand": understood
    CHECK_TEXT(answer({4, 0x11}, true), "come hand");  // now and then confirmed
    s.word_strength[0x11] = 0x30;                      // "hand" hardly known
    CHECK_TEXT(answer({4, 0x11}), "come what");        // the part it understood
    s.word_strength[4] = 0x30;
    CHECK_TEXT(answer({4, 0x11}), "what");             // none of it
    s.word_strength[4] = 0xff;
    s.word_strength[0x11] = 0xff;
    CHECK_TEXT(answer({4, -1}), "come what");          // an unknown word
    CHECK_TEXT(answer({0x4a, 0x1d}, true), "look toy");

    // No answer: reward and punishment, "what" (native answers it), "why"
    // (the Say Need script speaks), and words with no verb.
    CHECK_TEXT(answer({0x48}), "");
    CHECK_TEXT(answer({0x10, 0x49}), "");
    CHECK_TEXT(answer({0x4b}), "");
    CHECK_TEXT(answer({8}, true), "");
    CHECK_TEXT(answer({0x1d}, true), "");
    CHECK_TEXT(answer({-1}), "");
    CHECK_TEXT(answer({}), "");
}

void questions_match_their_word() {
    char hungry[] = "hungry?";
    CHECK(speech::trim_question_mark(hungry));
    CHECK(std::string(hungry) == "hungry");
    char plain[] = "hungry";
    CHECK(!speech::trim_question_mark(plain));
    char lone[] = "?";
    CHECK(!speech::trim_question_mark(lone));
    CHECK(std::string(lone) == "?");
    char twice[] = "why??";
    CHECK(speech::trim_question_mark(twice));
    CHECK(std::string(twice) == "why?");
}

int main() {
    drive_phrases_keep_native_words();
    added_words_only_when_known();
    asking_names_what_helped();
    facing_a_grendel();
    action_phrases();
    reactions();
    urge_picks_what_matters();
    rendering_and_teaching();
    urge_quiet_when_content();
    urge_follows_drive_and_setting();
    urge_events();
    repetition_guard();
    answers_to_the_hand();
    second_page_in_sentences();
    second_page_in_reactions();
    questions_match_their_word();
    if (g_failures != 0) {
        std::printf("speech planner: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech planner: ok\n");
    return 0;
}
