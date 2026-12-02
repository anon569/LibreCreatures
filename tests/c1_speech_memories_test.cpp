// Memories (docs/extensions.md, row 12): what is remembered, how memories
// fade and give way, what is told and how, and the speech store's lines,
// over plain data.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "creatures/speech/memories.hpp"
#include "creatures/speech/planner.hpp"
#include "creatures/speech/speech_store.hpp"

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
constexpr int kToy = 13;

speech::SpeechSnapshot calm(int attended) {
    speech::SpeechSnapshot s;
    s.attended_category = attended;
    s.reinforcement_known = true;
    for (auto& strength : s.word_strength) {
        strength = 0xff;
    }
    return s;
}

speech::PlannerMemory before(const speech::SpeechSnapshot& s) {
    speech::PlannerMemory m;
    m.valid = true;
    m.drives = s.drives;
    m.reward = s.reward;
    m.punishment = s.punishment;
    return m;
}

std::string say(const speech::Utterance& planned, const char* bob = "Bob") {
    std::array<const char*, speech::kSpokenWordCount> words{};
    for (const char*& w : words) {
        w = "";
    }
    words[speech::kNameSlot] = "Fred";
    words[speech::category_word_slot(kNorn)] = "Norn";
    words[speech::category_word_slot(kHand)] = "hand";
    words[speech::category_word_slot(kToy)] = "toy";
    words[speech::kFirstFeelingSlot + 0] = "pain";
    words[speech::kFirstFeelingSlot + 9] = "scared";
    words[speech::kYesSlot] = "yes";
    words[speech::kNoSlot] = "no";
    words[speech::kLikeSlot] = "like";
    words[speech::kHateSlot] = "hate";
    words[speech::kBabySlot] = "baby";
    speech::Utterance u = planned;
    return speech::render_utterance(u, words, 24, [bob](std::uint32_t m) {
        return m == 22 ? bob : nullptr;
    });
}

void events() {
    // Nothing before a first snapshot, nor about nothing attended.
    speech::SpeechSnapshot s = calm(kNorn);
    speech::PlannerMemory none;
    s.drives[0] = 0x80;
    CHECK(speech::notice_events(s, none, 22).empty());
    speech::SpeechSnapshot quiet = calm(-1);
    speech::SpeechSnapshot hurt = quiet;
    hurt.drives[0] = 0x80;
    CHECK(speech::notice_events(hurt, before(quiet), 0).empty());

    // A sudden pain from a creature: about it, by moniker.
    speech::SpeechSnapshot was = calm(kNorn);
    s = was;
    s.drives[0] = 0x50;
    auto found = speech::notice_events(s, before(was), 22);
    CHECK(found.size() == 1 && found[0].kind == speech::MemoryKind::hurt &&
          found[0].moniker == 22 && found[0].category == kNorn &&
          found[0].strength == 0x50);
    // A slow rise is not an event.
    s.drives[0] = 0x20;
    CHECK(speech::notice_events(s, before(was), 22).empty());

    // Fear counts only of a creature.
    s = was;
    s.drives[9] = 0x60;
    found = speech::notice_events(s, before(was), 22);
    CHECK(found.size() == 1 && found[0].kind == speech::MemoryKind::frightened);
    speech::SpeechSnapshot toy = calm(kToy);
    speech::SpeechSnapshot scared_of_toy = toy;
    scared_of_toy.drives[9] = 0x60;
    CHECK(speech::notice_events(scared_of_toy, before(toy), 0).empty());

    // Reward and punishment beside something; a thing has no moniker.
    speech::SpeechSnapshot praised = toy;
    praised.reward = 0x60;
    found = speech::notice_events(praised, before(toy), 22);
    CHECK(found.size() == 1 && found[0].kind == speech::MemoryKind::praised &&
          found[0].category == kToy && found[0].moniker == 0);
    speech::SpeechSnapshot scolded = calm(kHand);
    scolded.punishment = 0x70;
    found = speech::notice_events(scolded, before(calm(kHand)), 0);
    CHECK(found.size() == 1 && found[0].kind == speech::MemoryKind::scolded);
    // Not when the genome's rules do not say what reward is.
    praised.reinforcement_known = false;
    CHECK(speech::notice_events(praised, before(toy), 0).empty());

    // Not while asleep.
    s = was;
    s.drives[0] = 0x80;
    s.asleep = true;
    CHECK(speech::notice_events(s, before(was), 22).empty());
}

speech::Memory memory(speech::MemoryKind kind, int category,
                      std::uint32_t moniker, std::uint8_t strength) {
    speech::Memory m;
    m.kind = kind;
    m.category = category;
    m.moniker = moniker;
    m.strength = strength;
    return m;
}

void keeping_and_fading() {
    std::vector<speech::Memory> kept;
    CHECK(speech::remember_event(
        kept, memory(speech::MemoryKind::hurt, kNorn, 22, 0x40)));
    // The same again: stronger, untold.
    kept[0].told = 1;
    CHECK(speech::remember_event(
        kept, memory(speech::MemoryKind::hurt, kNorn, 22, 0x60)));
    CHECK(kept.size() == 1 && kept[0].strength == 0x60 && kept[0].told == 0);
    // Weaker again keeps the stronger.
    speech::remember_event(kept,
                           memory(speech::MemoryKind::hurt, kNorn, 22, 0x30));
    CHECK(kept[0].strength == 0x60);

    // Full: the faintest gives way to a stronger one, not to a weaker.
    for (std::uint32_t i = 0; kept.size() < speech::kMemoryLimit; ++i) {
        speech::remember_event(
            kept, memory(speech::MemoryKind::praised, kToy, 0,
                         static_cast<std::uint8_t>(0x80 + i)));
        kept.back().slot = static_cast<std::uint8_t>(i);  // all different
    }
    CHECK(kept.size() == speech::kMemoryLimit);
    CHECK(!speech::remember_event(
        kept, memory(speech::MemoryKind::scolded, kHand, 0, 0x50)));
    CHECK(speech::remember_event(
        kept, memory(speech::MemoryKind::scolded, kHand, 0, 0xf0)));
    CHECK(kept.size() == speech::kMemoryLimit);
    bool hurt_left = false;
    for (const speech::Memory& m : kept) {
        hurt_left = hurt_left || m.kind == speech::MemoryKind::hurt;
    }
    CHECK(!hurt_left);  // 0x60 was the faintest

    // Fading: a point a step; nothing left, forgotten.
    std::vector<speech::Memory> one{
        memory(speech::MemoryKind::hurt, kNorn, 22, 2)};
    speech::fade_memories(one);
    CHECK(one.size() == 1 && one[0].strength == 1);
    speech::fade_memories(one);
    CHECK(one.empty());

    // Telling wears a memory down, and it is told at most twice.
    std::vector<speech::Memory> two{
        memory(speech::MemoryKind::hurt, kNorn, 22, 0x80),
        memory(speech::MemoryKind::praised, kToy, 0, 0x70)};
    const speech::Memory* first = speech::memory_to_tell(two);
    CHECK(first == &two[0]);
    two[0].told = 1;
    CHECK(speech::memory_weight(two[0]) < 0x80);
    CHECK(speech::memory_to_tell(two) == &two[1]);
    two[1].told = 2;
    CHECK(speech::memory_to_tell(two) == &two[0]);
    two[0].told = 2;
    CHECK(speech::memory_to_tell(two) == nullptr);
}

void telling() {
    speech::SpeechSnapshot native = calm(-1);
    speech::SpeechSnapshot extra = native;
    extra.extra_words = true;
    const speech::Memory hurt = memory(speech::MemoryKind::hurt, kNorn, 22, 0x60);
    CHECK(say(speech::plan_recall(hurt, native)) == "Fred pain Bob");
    CHECK(say(speech::plan_recall(hurt, extra)) == "Fred pain Bob");
    // A name it does not know: the kind's word.
    CHECK(say(speech::plan_recall(hurt, native), nullptr) == "Fred pain Norn");
    CHECK(say(speech::plan_recall(
              memory(speech::MemoryKind::praised, kToy, 0, 0x60), extra)) ==
          "Fred like toy");
    CHECK(say(speech::plan_recall(
              memory(speech::MemoryKind::praised, kToy, 0, 0x60), native)) ==
          "Fred yes toy");
    CHECK(say(speech::plan_recall(
              memory(speech::MemoryKind::scolded, kHand, 0, 0x60), native)) ==
          "Fred no hand");
    CHECK(say(speech::plan_recall(
              memory(speech::MemoryKind::scolded, kHand, 0, 0x60), extra)) ==
          "Fred hate hand");
    // "like" and "hate" only once said right; "yes" and "no" until then.
    speech::SpeechSnapshot unsure = extra;
    unsure.word_strength[speech::kLikeSlot] = 0x30;
    unsure.word_strength[speech::kHateSlot] = 0x30;
    CHECK(say(speech::plan_recall(
              memory(speech::MemoryKind::praised, kToy, 0, 0x60), unsure)) ==
          "Fred yes toy");
    CHECK(say(speech::plan_recall(
              memory(speech::MemoryKind::scolded, kHand, 0, 0x60), unsure)) ==
          "Fred no hand");
    CHECK(say(speech::plan_recall(
              memory(speech::MemoryKind::frightened, kNorn, 22, 0x60),
              native)) == "Fred scared Bob");
    speech::Memory learned = memory(speech::MemoryKind::learned, -1, 0, 0x80);
    learned.slot = static_cast<std::uint8_t>(speech::category_word_slot(kToy));
    CHECK(say(speech::plan_recall(learned, native)) == "Fred toy yes");
    // A second-page word, only while the page is on.
    learned.slot = speech::kBabySlot;
    CHECK(speech::plan_recall(learned, native).empty());
    CHECK(say(speech::plan_recall(learned, extra)) == "Fred baby yes");
    // Not "like" or "hate", which would go beside "yes".
    learned.slot = speech::kLikeSlot;
    CHECK(speech::plan_recall(learned, extra).empty());
    learned.slot = speech::kHateSlot;
    CHECK(speech::plan_recall(learned, extra).empty());
    // A baby needs the word.
    const speech::Memory baby = memory(speech::MemoryKind::baby, kNorn, 22, 0xc0);
    CHECK(speech::plan_recall(baby, native).empty());
    CHECK(say(speech::plan_recall(baby, extra)) == "Fred baby Bob");
    CHECK(speech::plan_recall(hurt, native).frame == speech::Frame::recall);

    // Calm: awake, nothing pressing.
    CHECK(speech::calm_enough(native));
    speech::SpeechSnapshot hungry = native;
    hungry.drives[2] = 0x60;
    CHECK(!speech::calm_enough(hungry));
    speech::SpeechSnapshot asleep = native;
    asleep.asleep = true;
    CHECK(!speech::calm_enough(asleep));
}

void store_lines() {
    speech::SpeechStore store;
    speech::CreatureRecord& fred = store.record(0x11);
    fred.memories.push_back(memory(speech::MemoryKind::hurt, kNorn, 0x22, 0x60));
    fred.memories.push_back(memory(speech::MemoryKind::learned, -1, 0, 0x80));
    fred.memories.back().slot = 0x1d;
    fred.memories.back().told = 1;
    const auto alive = [](std::uint32_t m) { return m == 0x11; };
    const std::string text = store.write(alive);
    CHECK(text.find("  memory hurt 36 00000022 0 96 0\n") != std::string::npos);
    CHECK(text.find("  memory learned -1 00000000 29 128 1\n") !=
          std::string::npos);
    speech::SpeechStore loaded;
    CHECK(loaded.read(text));
    const speech::CreatureRecord* f = loaded.find(0x11);
    CHECK(f != nullptr && f->memories.size() == 2);
    if (f != nullptr && f->memories.size() == 2) {
        CHECK(f->memories[0].kind == speech::MemoryKind::hurt &&
              f->memories[0].category == kNorn &&
              f->memories[0].moniker == 0x22 &&
              f->memories[0].strength == 0x60);
        CHECK(f->memories[1].slot == 0x1d && f->memories[1].told == 1);
    }
    CHECK(loaded.write(alive) == text);

    // Malformed or unknown memory lines are skipped.
    speech::SpeechStore odd;
    CHECK(odd.read("LibreCreatures extension data 1\n"
                   "creature 00000011 alive\n"
                   "  memory dreamt 36 00000022 0 96 0\n"
                   "  memory hurt 99 00000022 0 96 0\n"
                   "  memory hurt 36 00000022 0 0 0\n"
                   "  memory hurt 36 00000022 0 96\n"
                   "  memory praised 13 00000000 0 80 0\n"));
    CHECK(odd.find(0x11) != nullptr && odd.find(0x11)->memories.size() == 1);

    // Dead: forgotten.
    CHECK(store.write([](std::uint32_t) { return false; }).find("memory") ==
          std::string::npos);

    // An exported creature takes its memories along, but none about itself
    // under its new moniker.
    fred.memories.push_back(memory(speech::MemoryKind::baby, kNorn, 0x33, 0xc0));
    const std::string exported = store.write_creature(0x11);
    speech::SpeechStore other;
    CHECK(other.read_creature(exported, 0x33));
    CHECK(other.find(0x33) != nullptr &&
          other.find(0x33)->memories.size() == 2);
}

}  // namespace

int main() {
    events();
    keeping_and_fading();
    telling();
    store_lines();
    if (g_failures != 0) {
        std::printf("speech memories: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech memories: ok\n");
    return 0;
}
