// What the speech extension keeps beside a world (docs/extensions.md rows 9
// and 10): the speech store's file, learning and using names, and the
// inherited talkativeness, over plain data.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "creatures/speech/names.hpp"
#include "creatures/speech/personality.hpp"
#include "creatures/speech/planner.hpp"
#include "creatures/speech/speech_store.hpp"
#include "creatures/speech/urge.hpp"

#include <cstdio>
#include <set>
#include <string>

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

bool none_alive(std::uint32_t) { return false; }

void store_round_trip() {
    speech::SpeechStore store;
    CHECK(store.empty());
    speech::CreatureRecord& fred = store.record(0x11);
    fred.has_talk = true;
    fred.talk = -12;
    fred.names.push_back({0x22, 0x78, "Bob"});
    fred.names.push_back({0x33, 0x3c, "Carl"});
    speech::CreatureRecord& bob = store.record(0x22);
    bob.has_talk = true;
    bob.talk = 7;
    bob.names.push_back({0x11, 0xa0, "Fred"});
    CHECK(&store.record(0x11) == &fred || store.find(0x11)->talk == -12);
    CHECK(store.size() == 2);

    const std::string text =
        store.write([](std::uint32_t m) { return m == 0x11 || m == 0x22; });
    CHECK(text.rfind("LibreCreatures extension data 1\n", 0) == 0);
    CHECK(text.find("creature 00000011 alive") != std::string::npos);
    CHECK(text.find("  name 00000022 120 Bob\n") != std::string::npos);

    speech::SpeechStore loaded;
    CHECK(loaded.read(text));
    CHECK(loaded.size() == 2);
    const speech::CreatureRecord* f = loaded.find(0x11);
    CHECK(f != nullptr && f->has_talk && f->talk == -12);
    CHECK(f != nullptr && f->names.size() == 2 && f->names[0].text == "Bob" &&
          f->names[0].strength == 0x78 && f->names[1].moniker == 0x33);
    CHECK(loaded.write([](std::uint32_t m) { return m == 0x11 || m == 0x22; }) ==
          text);
}

void dead_creatures() {
    speech::SpeechStore store;
    speech::CreatureRecord& gone = store.record(0x44);
    gone.has_talk = true;
    gone.talk = 9;
    gone.names.push_back({0x11, 0xff, "Fred"});
    store.record(0x55).names.push_back({0x11, 0xff, "Fred"});  // no trait
    speech::SpeechStore loaded;
    CHECK(loaded.read(store.write(none_alive)));
    // What a descendant inherits stays; what it learned does not.
    CHECK(loaded.find(0x44) != nullptr && loaded.find(0x44)->talk == 9 &&
          loaded.find(0x44)->names.empty());
    CHECK(loaded.find(0x55) == nullptr);

    // Only the newest kKeptDeadRecords dead are kept.
    speech::SpeechStore many;
    for (std::uint32_t m = 1; m <= speech::kKeptDeadRecords + 5; ++m) {
        speech::CreatureRecord& r = many.record(m);
        r.has_talk = true;
        r.talk = 1;
    }
    loaded.read(many.write(none_alive));
    CHECK(loaded.size() == speech::kKeptDeadRecords);
    CHECK(loaded.find(5) == nullptr && loaded.find(6) != nullptr);
}

void damaged_files() {
    speech::SpeechStore store;
    store.record(0x11).talk = 3;
    CHECK(!store.read(""));
    CHECK(store.empty());
    CHECK(!store.read("World file\ncreature 00000011 alive\n"));
    CHECK(!store.read("LibreCreatures extension data x\n"));
    // A later version: unknown lines are skipped, known ones read.
    CHECK(store.read("LibreCreatures extension data 7\r\n"
                     "world page 2\n"
                     "creature 00000011 alive\r\n"
                     "  mood 12\n"
                     "  talk 40\n"
                     "  talk 500\n"        // out of range: skipped
                     "  name 00000022 999 Bob\n"  // bad strength
                     "  name zz 10 Bob\n"         // bad moniker
                     "  name 00000033 80 Carl the Great\n"
                     "creature nothex alive\n"
                     "  talk 5\n"          // belongs to no creature
                     "# a comment\n"));
    const speech::CreatureRecord* fred = store.find(0x11);
    CHECK(fred != nullptr && fred->has_talk && fred->talk == 40);
    CHECK(fred != nullptr && fred->names.size() == 1 &&
          fred->names[0].text == "Carl");
    CHECK(store.size() == 1);
}

void exported_creature() {
    speech::SpeechStore world;
    speech::CreatureRecord& fred = world.record(0x11);
    fred.has_talk = true;
    fred.talk = 4;
    fred.names.push_back({0x22, 0x78, "Bob"});
    const std::string file = world.write_creature(0x11);
    CHECK(file.find("creature 00000011 alive") != std::string::npos);

    // Imported elsewhere under a new moniker.
    speech::SpeechStore other;
    CHECK(other.read_creature(file, 0x99));
    const speech::CreatureRecord* got = other.find(0x99);
    CHECK(got != nullptr && got->talk == 4 && got->names.size() == 1 &&
          got->names[0].text == "Bob");
    CHECK(!other.read_creature("nonsense", 0x98));
    CHECK(other.find(0x98) == nullptr);

    // A pregnant creature carries its child's talkativeness, settled at
    // conception; the child may get a new moniker on import too.
    world.record(0x12).has_talk = true;
    world.record(0x12).talk = -8;
    const std::string pregnant = world.write_creature(0x11, 0x12);
    CHECK(pregnant.find("creature 00000012 absent\n  talk -8\n") !=
          std::string::npos);
    speech::SpeechStore third;
    CHECK(third.read_creature(pregnant, 0x55, 0x56));
    CHECK(third.find(0x56) != nullptr && third.find(0x56)->talk == -8);
    CHECK(third.find(0x55) != nullptr && third.find(0x55)->talk == 4);
    CHECK(third.find(0x12) == nullptr);
    // A child with no settled trait is left out.
    CHECK(world.write_creature(0x11, 0x13) == file);

    // A creature the store knows nothing of still gets a file.
    speech::SpeechStore empty;
    CHECK(empty.read_creature(world.write_creature(0x77), 0x77));
}

void paths_and_files() {
    CHECK(speech::world_sidecar_path("C:\\Creatures\\World.sfc") ==
          "C:\\Creatures\\World.lcx");
    CHECK(speech::world_sidecar_path("/saves/my.world/World") ==
          "/saves/my.world/World.lcx");
    CHECK(speech::export_sidecar_path("Fred.exp") == "Fred.exp.lcx");

    const std::string path = "c1_speech_store_test.lcx";
    CHECK(speech::write_text_file_replacing(path, "one\n"));
    CHECK(speech::write_text_file_replacing(path, "two\n"));  // replaces
    std::string text;
    CHECK(speech::read_text_file(path, text) && text == "two\n");
    std::remove(path.c_str());
    CHECK(!speech::read_text_file(path, text));
}

void learning_names() {
    std::vector<speech::KnownName> names;
    speech::hear_name(names, 0x22, "Bob");
    CHECK(names.size() == 1 && names[0].strength == speech::kNameFirstStrength);
    CHECK(speech::usable_name(names, 0x22) == nullptr);
    speech::hear_name(names, 0x22, "bob");  // as native, without case
    CHECK(names[0].strength == 0x78);
    CHECK(speech::usable_name(names, 0x22) != nullptr);
    // Another name weakens it, and replaces it once it is gone.
    speech::hear_name(names, 0x22, "Robert");
    CHECK(names[0].text == "Bob" && names[0].strength == 0x78 - 0x2d);
    speech::hear_name(names, 0x22, "Robert");
    CHECK(names[0].text == "Bob" && names[0].strength == 0x78 - 2 * 0x2d);
    speech::hear_name(names, 0x22, "Robert");
    CHECK(names[0].text == "Robert" && names[0].strength == 0x3c);
    for (int i = 0; i < 8; ++i) {
        speech::hear_name(names, 0x22, "Robert");
    }
    CHECK(names[0].strength == 0xff);
    // A full list makes room by forgetting the weakest.
    for (std::uint32_t m = 0x100; names.size() < speech::kMaxKnownNames; ++m) {
        speech::hear_name(names, m, "Norn");
    }
    speech::hear_name(names, 0x999, "Zed");
    CHECK(names.size() == speech::kMaxKnownNames);
    CHECK(speech::usable_name(names, 0x22) != nullptr);
    // Nothing for nobody.
    speech::hear_name(names, 0, "Zed");
    speech::hear_name(names, 0x998, "");
    CHECK(names.size() == speech::kMaxKnownNames);
}

void own_names_on_the_board() {
    speech::BoardSentence sentence;
    speech::BoardWord name;
    name.slot = 0x10;
    name.strength = 0xff;
    std::snprintf(name.text.data(), name.text.size(), "Bob");
    sentence.words.push_back(name);
    CHECK(speech::own_name_in(sentence) == "Bob");
    sentence.words[0].strength = 0x9f;  // still babbled a little
    CHECK(speech::own_name_in(sentence).empty());
    sentence.words[0].strength = 0xff;
    sentence.words[0].slot = 0x34;  // "Norn", not its name
    CHECK(speech::own_name_in(sentence).empty());
    sentence.words[0].slot = 0x10;
    sentence.words[0].name_of = 0x22;  // someone else's name
    CHECK(speech::own_name_in(sentence).empty());
    CHECK(speech::own_name_in(speech::BoardSentence{}).empty());
}

void saying_names() {
    std::array<const char*, speech::kSpokenWordCount> words{};
    words[0x10] = "Fred";
    words[0x34] = "Norn";
    words[0x4b] = "what";
    words[0x05] = "run";
    words[0x38 + 9] = "scared";
    const speech::NameText names = [](std::uint32_t m) -> const char* {
        return m == 0x22 ? "Bob" : nullptr;
    };

    speech::Utterance question = speech::plan_named_question(0x24, 0x22);
    speech::Utterance plain = speech::plan_question();
    CHECK(!question.same_words(plain));
    CHECK(speech::render_utterance(question, words, 24, names) == "Bob what");
    // Without a name for it, the kind's word.
    speech::Utterance unnamed = speech::plan_named_question(0x24, 0x23);
    CHECK(speech::render_utterance(unnamed, words, 24, names) == "Norn what");
    CHECK(speech::render_utterance(plain, words, 24, names) == "what");

    // The planner marks the word for the creature it attends to.
    speech::SpeechSnapshot snapshot;
    snapshot.drives[9] = 0x90;  // fear, not urgent
    snapshot.attended_category = 0x24;
    for (auto& s : snapshot.word_strength) {
        s = 0xff;
    }
    speech::PlanRequest request;
    request.own_category = 0x24;
    speech::Utterance fear = speech::plan_need(snapshot, request);
    CHECK(speech::name_attended(fear, 0x22));
    CHECK(speech::render_utterance(fear, words, 24, names) ==
          "Fred scared run Bob");
    // A name teaches nothing (the speaker's own name, which teaches its
    // kind's word, is left out here); the other words are taught as before.
    bool named_taught = false;
    bool verb_taught = false;
    for (const speech::TeachEvent& e :
         speech::plan_teaching(fear, snapshot, -1, true)) {
        named_taught = named_taught || e.slot == 0x34;
        verb_taught = verb_taught || e.slot == 0x05;
    }
    CHECK(!named_taught);
    CHECK(verb_taught);

    // Lonely, it calls its kind, not a creature: nothing to name.
    speech::SpeechSnapshot lonely;
    lonely.drives[7] = 0xc0;
    lonely.attended_category = 0x24;
    speech::Utterance call = speech::plan_need(lonely, request);
    CHECK(!speech::name_attended(call, 0x22));
}

void talkativeness() {
    // From the moniker: the same every time, within -10..10, and varied.
    std::set<int> seen;
    for (std::uint32_t m = 1; m < 2000; ++m) {
        const int t = speech::talk_trait_from_moniker(m);
        CHECK(t >= -10 && t <= 10);
        CHECK(t == speech::talk_trait_from_moniker(m));
        seen.insert(t);
    }
    CHECK(seen.size() > 15);

    // Inherited: near the parents' mean, within the limit.
    int nudged = 0;
    for (std::uint32_t m = 1; m < 2000; ++m) {
        const int t = speech::inherited_talk_trait(20, 10, m);
        CHECK(t >= 10 && t <= 20);
        nudged += t != 15 ? 1 : 0;
    }
    CHECK(nudged > 200 && nudged < 1000);  // about 6 in 16
    CHECK(speech::inherited_talk_trait(30, 30, 1) <= speech::kTalkTraitLimit);
    CHECK(speech::inherited_talk_trait(-30, -30, 1) >= -speech::kTalkTraitLimit);
    CHECK(speech::inherited_talk_trait(-3, 0, 7) <= 4);  // halved toward 0

    // Worked out once and kept; a child of known parents inherits.
    speech::SpeechStore store;
    CHECK(speech::talk_trait(store, 0, 0, 0) == 0);
    const int mum = speech::talk_trait(store, 0x11, 0, 0);
    CHECK(mum == speech::talk_trait_from_moniker(0x11));
    store.record(0x22).has_talk = true;
    store.record(0x22).talk = 25;
    const int kid = speech::talk_trait(store, 0x33, 0x11, 0x22);
    CHECK(kid == speech::inherited_talk_trait(mum, 25, 0x33));
    store.record(0x11).talk = -30;  // a parent's change no longer matters
    CHECK(speech::talk_trait(store, 0x33, 0x11, 0x22) == kid);
    // A parent never seen counts as one with no known parents.
    CHECK(speech::talk_trait(store, 0x44, 0x99, 0) ==
          speech::inherited_talk_trait(speech::talk_trait_from_moniker(0x99),
                                       speech::talk_trait_from_moniker(0x44),
                                       0x44));

    // Applied to the urge: chattier needs less and pauses less.
    CHECK(speech::apply_talk_trait(256, 0) == 256);
    CHECK(speech::apply_talk_trait(256, 25) == 192);
    CHECK(speech::apply_talk_trait(256, -25) == 320);
    CHECK(speech::apply_talk_trait(256, 99) == speech::apply_talk_trait(256, 30));
    CHECK(speech::apply_talk_trait(1, 30) == 1);
    speech::UrgeSettings settings;
    CHECK(speech::urge_threshold(settings) == speech::kUrgeThreshold);
    CHECK(speech::urge_cooldown(settings) == speech::kCooldownUpdates);
    settings.talk_trait = 20;
    CHECK(speech::urge_threshold(settings) < speech::kUrgeThreshold);
    CHECK(speech::urge_cooldown(settings) < speech::kCooldownUpdates);
    settings.talkativeness = speech::Talkativeness::quiet;
    settings.talk_trait = -20;
    CHECK(speech::urge_threshold(settings) > speech::kQuietThreshold);
}

}  // namespace

int main() {
    store_round_trip();
    dead_creatures();
    damaged_files();
    exported_creature();
    paths_and_files();
    learning_names();
    own_names_on_the_board();
    saying_names();
    talkativeness();
    if (g_failures != 0) {
        std::printf("speech store: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech store: ok\n");
    return 0;
}
