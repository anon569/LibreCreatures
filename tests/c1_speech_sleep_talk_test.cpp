// Sleep talk (docs/extensions.md, row 13): the moments of a day, what a
// sleeping creature thinks and when, over plain data.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "creatures/speech/planner.hpp"
#include "creatures/speech/sleep_talk.hpp"

#include <array>
#include <cstdio>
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

constexpr int kNorn = 0x24;
constexpr int kHand = 1;
constexpr int kFood = 6;
constexpr int kToy = 13;
constexpr std::size_t kPain = 0;
constexpr std::size_t kHunger = 2;
constexpr std::size_t kTired = 5;
constexpr std::size_t kSleepy = 6;
constexpr std::size_t kFear = 9;
constexpr std::size_t kBored = 10;
constexpr int kNormalPause = 40;

speech::SpeechSnapshot awake(int attended) {
    speech::SpeechSnapshot s;
    s.attended_category = attended;
    s.reinforcement_known = true;
    for (auto& strength : s.word_strength) {
        strength = 0xff;
    }
    return s;
}

std::string think(const speech::Utterance& planned, const char* bob = "Bob") {
    std::array<const char*, speech::kSpokenWordCount> words{};
    for (const char*& w : words) {
        w = "";
    }
    words[speech::kNameSlot] = "Fred";
    words[speech::category_word_slot(kNorn)] = "Norn";
    words[speech::category_word_slot(kHand)] = "hand";
    words[speech::category_word_slot(kFood)] = "food";
    words[speech::category_word_slot(kToy)] = "toy";
    words[1] = "push";
    words[speech::kFirstFeelingSlot + kPain] = "pain";
    words[speech::kFirstFeelingSlot + kHunger] = "hungry";
    words[speech::kFirstFeelingSlot + kFear] = "scared";
    words[speech::kFirstFeelingSlot + kBored] = "bored";
    words[speech::kYesSlot] = "yes";
    words[speech::kNoSlot] = "no";
    words[speech::kHappySlot] = "happy";
    words[speech::kBabySlot] = "baby";
    speech::Utterance u = planned;
    return speech::render_utterance(u, words, 24, [bob](std::uint32_t m) {
        return m == 22 ? bob : nullptr;
    });
}

// A moment noticed by a creature whose drives were all 0 when it began to
// attend the thing.
speech::DayMoment notice(const speech::SpeechSnapshot& s,
                         std::uint32_t moniker) {
    return speech::notice_day_moment(s, moniker, {});
}

void moments() {
    // Nothing without a strong feeling, nothing attended, or asleep.
    speech::SpeechSnapshot s = awake(kFood);
    s.drives[kHunger] = speech::kDayMomentLevel - 1;
    CHECK(notice(s, 0).strength == 0);
    s.drives[kHunger] = 0x90;
    speech::DayMoment m = notice(s, 0);
    CHECK(m.category == kFood && m.feeling == static_cast<int>(kHunger) &&
          m.strength == 0x90 && m.moniker == 0);
    s.attended_category = -1;
    CHECK(notice(s, 0).strength == 0);
    s.attended_category = 0;
    CHECK(notice(s, 0).strength == 0);
    s.attended_category = kFood;
    s.asleep = true;
    CHECK(notice(s, 0).strength == 0);
    s.asleep = false;
    s.dead = true;
    CHECK(notice(s, 0).strength == 0);

    // Tired and sleepy are not dreamt of; the strongest other feeling is.
    s = awake(kToy);
    s.drives[kTired] = 0xf0;
    s.drives[kSleepy] = 0xf0;
    CHECK(notice(s, 0).strength == 0);
    s.drives[kBored] = 0x70;
    s.drives[kPain] = 0x80;
    m = notice(s, 0);
    CHECK(m.feeling == static_cast<int>(kPain) && m.strength == 0x80);
    // Nor the drives without a real word.
    s = awake(kToy);
    s.drives[13] = 0xf0;
    CHECK(notice(s, 0).strength == 0);

    // A reward is a happy moment, when it beats the feelings.
    s = awake(kToy);
    s.reward = 0x50;
    m = notice(s, 0);
    CHECK(m.feeling == speech::kHappyFeeling && m.strength == 0x50);
    s.punishment = 0x60;
    CHECK(notice(s, 0).strength == 0);
    s.punishment = 0;
    s.drives[kBored] = 0x70;
    CHECK(notice(s, 0).feeling ==
          static_cast<int>(kBored));
    s.reinforcement_known = false;
    s.drives[kBored] = 0;
    CHECK(notice(s, 0).strength == 0);

    // A feeling it already had when it began to attend the thing is not
    // about the thing: it must have risen by kDayMomentRise since.
    s = awake(kToy);
    s.drives[kHunger] = 0xc0;
    std::array<std::uint8_t, speech::kDriveCount> before{};
    before[kHunger] = 0xc0 - speech::kDayMomentRise + 1;
    CHECK(speech::notice_day_moment(s, 0, before).strength == 0);
    before[kHunger] = 0xc0 - speech::kDayMomentRise;
    CHECK(speech::notice_day_moment(s, 0, before).feeling ==
          static_cast<int>(kHunger));

    // The creature's moniker only for a creature.
    s = awake(kNorn);
    s.drives[kFear] = 0xa0;
    CHECK(notice(s, 22).moniker == 22);
    s.attended_category = kToy;
    CHECK(notice(s, 22).moniker == 0);
}

speech::DayMoment moment(int category, int feeling, std::uint8_t strength,
                         std::uint32_t moniker = 0) {
    speech::DayMoment m;
    m.category = category;
    m.feeling = feeling;
    m.strength = strength;
    m.moniker = moniker;
    return m;
}

void keeping() {
    std::vector<speech::DayMoment> day;
    speech::keep_day_moment(day, speech::DayMoment{});
    CHECK(day.empty());
    speech::keep_day_moment(day, moment(kFood, 2, 0x70));
    speech::keep_day_moment(day, moment(kFood, 2, 0x90));
    speech::keep_day_moment(day, moment(kFood, 2, 0x80));
    CHECK(day.size() == 1 && day[0].strength == 0x90);
    // Another feeling or another creature is another moment.
    speech::keep_day_moment(day, moment(kFood, 0, 0x70));
    speech::keep_day_moment(day, moment(kNorn, 9, 0x70, 22));
    speech::keep_day_moment(day, moment(kNorn, 9, 0x70, 23));
    CHECK(day.size() == speech::kDayMomentLimit);
    // Full: a weaker one is not kept, a stronger takes the weakest place.
    speech::keep_day_moment(day, moment(kToy, 10, 0x60));
    CHECK(day.size() == speech::kDayMomentLimit);
    for (const speech::DayMoment& kept : day) {
        CHECK(kept.category != kToy);
    }
    speech::keep_day_moment(day, moment(kToy, 10, 0xa0));
    CHECK(day.size() == speech::kDayMomentLimit);
    int toys = 0;
    for (const speech::DayMoment& kept : day) {
        toys += kept.category == kToy ? 1 : 0;
    }
    CHECK(toys == 1);
}

void thoughts() {
    speech::SpeechSnapshot s = awake(kFood);
    CHECK(think(speech::plan_moment_thought(
              moment(kFood, static_cast<int>(kHunger), 0x90), s)) ==
          "food hungry");
    const speech::Utterance scared = speech::plan_moment_thought(
        moment(kNorn, static_cast<int>(kFear), 0x90, 22), s);
    CHECK(scared.frame == speech::Frame::dream);
    CHECK(think(scared) == "Bob scared");
    CHECK(think(scared, nullptr) == "Norn scared");
    // Happy is a row 11 word: without it, only what it was about.
    const speech::DayMoment play = moment(kToy, speech::kHappyFeeling, 0x60);
    CHECK(think(speech::plan_moment_thought(play, s)) == "toy");
    s.extra_words = true;
    CHECK(think(speech::plan_moment_thought(play, s)) == "toy happy");

    // Instincts: the action and how it was taken; a drive when the action
    // has no word.
    speech::DreamedInstinct push;
    push.action = 1;
    push.verdict = 1;
    const speech::Utterance pushed = speech::plan_instinct_thought(push, s);
    CHECK(pushed.frame == speech::Frame::dream);
    CHECK(think(pushed) == "push yes");
    push.verdict = -1;
    CHECK(think(speech::plan_instinct_thought(push, s)) == "push no");
    push.verdict = 0;
    CHECK(think(speech::plan_instinct_thought(push, s)) == "push");
    speech::DreamedInstinct rest;
    rest.action = 0;
    rest.drive = static_cast<int>(kBored);
    rest.verdict = -1;
    CHECK(think(speech::plan_instinct_thought(rest, s)) == "bored no");
    rest.drive = -1;
    CHECK(speech::plan_instinct_thought(rest, s).empty());
    rest.drive = static_cast<int>(kSleepy);
    CHECK(speech::plan_instinct_thought(rest, s).empty());
    rest.action = 12;  // no native word
    rest.drive = -1;
    CHECK(speech::plan_instinct_thought(rest, s).empty());

    // Memories (row 12), in dream words.
    speech::Memory hurt;
    hurt.kind = speech::MemoryKind::hurt;
    hurt.category = kNorn;
    hurt.moniker = 22;
    hurt.strength = 0x80;
    CHECK(think(speech::plan_memory_thought(hurt, s)) == "Bob pain");
    speech::Memory praised = hurt;
    praised.kind = speech::MemoryKind::praised;
    praised.category = kToy;
    praised.moniker = 0;
    CHECK(think(speech::plan_memory_thought(praised, s)) == "toy yes");
    speech::Memory scolded = praised;
    scolded.kind = speech::MemoryKind::scolded;
    scolded.category = kHand;
    CHECK(think(speech::plan_memory_thought(scolded, s)) == "hand no");
    speech::Memory frightened = hurt;
    frightened.kind = speech::MemoryKind::frightened;
    CHECK(think(speech::plan_memory_thought(frightened, s)) == "Bob scared");
    speech::Memory learned;
    learned.kind = speech::MemoryKind::learned;
    learned.slot = 0x1d;
    learned.strength = 0x80;
    CHECK(think(speech::plan_memory_thought(learned, s)) == "toy yes");
    learned.slot = speech::kNameSlot;
    CHECK(speech::plan_memory_thought(learned, s).empty());
    speech::Memory baby = hurt;
    baby.kind = speech::MemoryKind::baby;
    CHECK(think(speech::plan_memory_thought(baby, s)) == "Bob baby");
    s.extra_words = false;
    CHECK(speech::plan_memory_thought(baby, s).empty());
}

void timing() {
    CHECK(speech::first_thought_wait(kNormalPause) == 60);
    CHECK(speech::thought_interval(kNormalPause) == 260);
    CHECK(speech::first_thought_wait(0) == 1);

    speech::SleepTalkState state;
    speech::SpeechRandom random(7);
    state.day.push_back(moment(kFood, 2, 0x90));
    // Awake: nothing due, the day is kept.
    for (int i = 0; i < 1000; ++i) {
        CHECK(!speech::step_sleep_talk(state, false, false, kNormalPause,
                                       random));
    }
    CHECK(state.day.size() == 1);

    // Asleep: the first thought after the first wait, then about an
    // interval apart (a quarter either way).
    std::vector<std::uint32_t> due;
    for (std::uint32_t i = 1; i <= 2000; ++i) {
        if (speech::step_sleep_talk(state, true, false, kNormalPause,
                                    random)) {
            due.push_back(i);
            ++state.thoughts;
        }
    }
    CHECK(due.size() == speech::kSleepThoughtLimit);
    CHECK(due.size() == 2 && due[0] == 60);
    CHECK(due.size() == 2 && due[1] >= 60 + 195 && due[1] <= 60 + 325);
    CHECK(speech::may_think_of_instinct(state) == false);  // two thoughts

    // A thought that found nothing to think is not counted: more are due.
    speech::SleepTalkState empty;
    int empty_due = 0;
    for (int i = 0; i < 2000; ++i) {
        empty_due += speech::step_sleep_talk(empty, true, false, kNormalPause,
                                             random)
                         ? 1
                         : 0;
    }
    CHECK(empty_due > 2);

    // Waking forgets the day and starts the count again.
    CHECK(!speech::step_sleep_talk(state, false, false, kNormalPause, random));
    CHECK(state.day.empty() && state.thoughts == 0 && !state.asleep);
    state.day.push_back(moment(kFood, 2, 0x90));
    CHECK(!speech::step_sleep_talk(state, true, false, kNormalPause, random));
    CHECK(state.asleep && state.asleep_for == 1 && state.day.size() == 1);
    CHECK(speech::may_think_of_instinct(state));
    state.instinct_thought = true;
    CHECK(!speech::may_think_of_instinct(state));
    // A new sleep allows an instinct again.
    speech::step_sleep_talk(state, false, false, kNormalPause, random);
    CHECK(!speech::may_think_of_instinct(state));  // awake
    speech::step_sleep_talk(state, true, false, kNormalPause, random);
    CHECK(speech::may_think_of_instinct(state));
    // Death ends it all.
    state.day.push_back(moment(kFood, 2, 0x90));
    CHECK(!speech::step_sleep_talk(state, true, true, kNormalPause, random));
    CHECK(state.day.empty() && !state.asleep);

    // Talkativeness: a chattier creature thinks sooner.
    speech::SleepTalkState chatty;
    std::uint32_t first = 0;
    for (std::uint32_t i = 1; i <= 200 && first == 0; ++i) {
        if (speech::step_sleep_talk(chatty, true, false, 20, random)) {
            first = i;
        }
    }
    CHECK(first == 30);
}

void choosing() {
    speech::SleepTalkState state;
    int moment_index = 0;
    int memory_index = 0;
    speech::choose_thought(state, nullptr, moment_index, memory_index);
    CHECK(moment_index == -1 && memory_index == -1);
    state.day.push_back(moment(kFood, 2, 0x70));
    state.day.push_back(moment(kToy, 10, 0x90));
    speech::choose_thought(state, nullptr, moment_index, memory_index);
    CHECK(moment_index == 1 && memory_index == -1);

    std::vector<speech::Memory> memories(2);
    memories[0].kind = speech::MemoryKind::hurt;
    memories[0].category = kNorn;
    memories[0].moniker = 22;
    memories[0].strength = 0x80;
    memories[1].kind = speech::MemoryKind::praised;
    memories[1].category = kToy;
    memories[1].strength = 0xa0;
    speech::choose_thought(state, &memories, moment_index, memory_index);
    CHECK(moment_index == -1 && memory_index == 1);
    // Once a sleep: the next strongest is the moment.
    state.dreamt.push_back(memories[1]);
    speech::choose_thought(state, &memories, moment_index, memory_index);
    CHECK(moment_index == 1 && memory_index == -1);
    // Told memories (row 12) may still be dreamt of.
    memories[0].told = speech::kTellLimit;
    memories[0].strength = 0xc0;
    speech::choose_thought(state, &memories, moment_index, memory_index);
    CHECK(moment_index == -1 && memory_index == 0);
}

}  // namespace

int main() {
    moments();
    keeping();
    thoughts();
    timing();
    choosing();
    if (g_failures != 0) {
        std::printf("speech sleep talk: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("speech sleep talk: ok\n");
    return 0;
}
