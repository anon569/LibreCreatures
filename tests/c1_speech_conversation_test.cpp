// The conversation board and rules of the speech extension
// (docs/extensions.md rows 5 and 6): pure functions over plain data.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "creatures/speech/conversation.hpp"

#include <cstdio>
#include <cstring>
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

speech::SpeechSnapshot knowing_everything() {
    speech::SpeechSnapshot s;
    s.word_strength.fill(0xff);
    return s;
}

speech::BoardWord word(std::uint8_t slot, std::uint8_t strength,
                       const char* text) {
    speech::BoardWord w;
    w.slot = slot;
    w.strength = strength;
    std::snprintf(w.text.data(), w.text.size(), "%s", text);
    return w;
}

speech::BoardSentence sentence(std::uint32_t speaker, speech::SentenceKind kind,
                               std::initializer_list<speech::BoardWord> words,
                               int x = 0, int y = 0) {
    speech::BoardSentence s;
    s.speaker = speaker;
    s.kind = kind;
    s.source_x = x;
    s.source_y = y;
    s.words.assign(words.begin(), words.end());
    return s;
}

std::array<bool, speech::kSpokenWordCount> all_same() {
    std::array<bool, speech::kSpokenWordCount> same{};
    same.fill(true);
    return same;
}

void earshot_is_native() {
    // queue_events_in_speech_range: |dx| < 500, foot - 200 < y < foot + 32.
    CHECK(speech::within_earshot(0, 0, 0, 0));
    CHECK(speech::within_earshot(499, 0, 0, 0));
    CHECK(!speech::within_earshot(500, 0, 0, 0));
    CHECK(!speech::within_earshot(-500, 0, 0, 0));
    CHECK(speech::within_earshot(0, -199, 0, 0));
    CHECK(!speech::within_earshot(0, -200, 0, 0));
    CHECK(speech::within_earshot(0, 31, 0, 0));
    CHECK(!speech::within_earshot(0, 32, 0, 0));
}

void board_keeps_recent_sentences() {
    speech::SpeechBoard board;
    const std::uint32_t first =
        board.post(sentence(1, speech::SentenceKind::statement, {}), 100);
    const std::uint32_t second =
        board.post(sentence(2, speech::SentenceKind::statement, {}), 110);
    CHECK(second == first + 1);
    CHECK(board.last_serial() == second);
    CHECK(board.sentences().size() == 2);
    CHECK(board.sentences()[0].tick == 100);

    board.expire(100 + speech::kKeepTicks);
    CHECK(board.sentences().size() == 2);
    board.expire(101 + speech::kKeepTicks);
    CHECK(board.sentences().size() == 1);

    // A clock that went back (a world was loaded) empties it.
    board.expire(50);
    CHECK(board.sentences().empty());

    // It never holds more than its capacity: the oldest go first.
    for (std::uint32_t i = 0; i < speech::kBoardCapacity + 5; ++i) {
        board.post(sentence(i + 1, speech::SentenceKind::statement, {}), 60);
    }
    CHECK(board.sentences().size() == speech::kBoardCapacity);
    CHECK(board.sentences().front().speaker == 6);
}

void one_speaker_at_a_time() {
    speech::SpeechBoard board;
    board.post(sentence(1, speech::SentenceKind::statement, {}, 0, -50), 1000);
    speech::Earshot near;
    near.foot_x = 100;
    near.foot_y = 0;
    speech::Earshot far = near;
    far.foot_x = 900;
    CHECK(board.floor_taken(2, near, 1000));
    CHECK(board.floor_taken(2, near, 1000 + speech::kFloorTicks - 1));
    CHECK(!board.floor_taken(2, near, 1000 + speech::kFloorTicks));
    CHECK(!board.floor_taken(2, far, 1000));
    CHECK(!board.floor_taken(1, near, 1000));  // its own words
}

void when_to_ask() {
    const speech::SpeechSnapshot s = knowing_everything();
    speech::ConversationMemory memory;
    speech::Utterance content;
    content.frame = speech::Frame::content;
    speech::Utterance bored;
    bored.frame = speech::Frame::need;
    bored.drive = 10;
    bored.words.push_back({0x42, 6});
    speech::Utterance hungry = bored;
    hungry.drive = 2;
    speech::Utterance lonely;
    lonely.frame = speech::Frame::address;
    lonely.drive = 7;
    lonely.words.push_back({4, 6});
    speech::Utterance pain;
    pain.frame = speech::Frame::reaction;
    pain.words.push_back({0x38, 6});

    CHECK(speech::should_ask(s, speech::Utterance{}, memory, 2, 10));
    CHECK(speech::should_ask(s, content, memory, 2, 10));
    CHECK(speech::should_ask(s, bored, memory, 2, 10));
    CHECK(speech::should_ask(s, lonely, memory, 2, 10));
    CHECK(!speech::should_ask(s, hungry, memory, 2, 10));  // more pressing
    CHECK(!speech::should_ask(s, pain, memory, 2, 10));
    CHECK(!speech::should_ask(s, content, memory, 0, 10));  // nobody

    // Not the same creature again soon; another one, yes.
    memory.has_asked = true;
    memory.asked = 2;
    memory.asked_update = 10;
    CHECK(!speech::should_ask(s, content, memory, 2, 11));
    CHECK(!speech::should_ask(s, content, memory, 2,
                              10 + speech::kAskAgainUpdates - 1));
    CHECK(speech::should_ask(s, content, memory, 2,
                             10 + speech::kAskAgainUpdates));
    CHECK(speech::should_ask(s, content, memory, 3, 11));

    speech::SpeechSnapshot asleep = s;
    asleep.asleep = true;
    CHECK(!speech::should_ask(asleep, content, speech::ConversationMemory{}, 2,
                              10));

    const speech::Utterance q = speech::plan_question();
    CHECK(q.frame == speech::Frame::question);
    CHECK(q.words.size() == 1 && q.words[0].slot == speech::kWhatSlot);
}

void corrections() {
    speech::SpeechSnapshot s = knowing_everything();
    const auto same = all_same();
    // "Fred psh toy": "push" babbled (0x30), the listener knows it for sure.
    const speech::BoardSentence babbled = sentence(
        1, speech::SentenceKind::statement,
        {word(0x10, 0x20, "Fred"), word(1, 0x30, "push"),
         word(0x1d, 0xff, "toy")});
    CHECK(speech::correction_slot(babbled, s, same) == 1);
    const speech::Utterance c = speech::plan_correction(1);
    CHECK(c.frame == speech::Frame::correction);
    CHECK(c.words.size() == 1 && c.words[0].slot == 1);
    CHECK(speech::plan_correction(-1).empty());

    // Not when the listener is not sure of it itself.
    s.word_strength[1] = speech::kSureWord - 1;
    CHECK(speech::correction_slot(babbled, s, same) == -1);
    s.word_strength[1] = 0xff;
    // Not when they mean different words by it: that would teach a new
    // word, not sharpen the old one.
    auto differ = same;
    differ[1] = false;
    CHECK(speech::correction_slot(babbled, s, differ) == -1);
    // Not a word the speaker already says well.
    const speech::BoardSentence clear = sentence(
        1, speech::SentenceKind::statement, {word(1, speech::kKnownWord, "push")});
    CHECK(speech::correction_slot(clear, s, same) == -1);
    // Never a name: each creature's name word is its own.
    const speech::BoardSentence name = sentence(
        1, speech::SentenceKind::statement, {word(0x10, 0x10, "Fred")});
    CHECK(speech::correction_slot(name, s, same) == -1);
    // Never a reply, and never twice.
    speech::BoardSentence reply = babbled;
    reply.kind = speech::SentenceKind::reply;
    CHECK(speech::correction_slot(reply, s, same) == -1);
    speech::BoardSentence done = babbled;
    done.replied = true;
    CHECK(speech::correction_slot(done, s, same) == -1);
}

void requests() {
    speech::SpeechSnapshot s = knowing_everything();
    const auto same = all_same();
    // "lonely come Norn": the feeling is left out, verb and object pass.
    const speech::BoardSentence come = sentence(
        1, speech::SentenceKind::request,
        {word(0x3f, 0xff, "lonely"), word(4, 0xff, "come"),
         word(0x34, 0xff, "Norn")});
    std::vector<std::uint8_t> slots = speech::request_slots(come, s, same);
    CHECK(slots.size() == 2 && slots[0] == 4 && slots[1] == 0x34);

    // Only words the listener knows, as the same word.
    s.word_strength[0x34] = speech::kKnownWord - 1;
    slots = speech::request_slots(come, s, same);
    CHECK(slots.size() == 1 && slots[0] == 4);
    s.word_strength[0x34] = 0xff;
    // Without its verb it is no request.
    auto differ = same;
    differ[4] = false;
    CHECK(speech::request_slots(come, s, differ).empty());
    // "yes", "no", "what", "why" and names never pass.
    const speech::BoardSentence odd = sentence(
        1, speech::SentenceKind::request,
        {word(0x10, 0xff, "Fred"), word(0x48, 0xff, "yes"),
         word(0x49, 0xff, "no"), word(0x4b, 0xff, "what"),
         word(8, 0xff, "why"), word(0x34, 0xff, "Norn")});
    CHECK(speech::request_slots(odd, s, same).empty());
    // "look" is a verb.
    const speech::BoardSentence look = sentence(
        1, speech::SentenceKind::request,
        {word(0x4a, 0xff, "look"), word(0x34, 0xff, "Norn")});
    CHECK(speech::request_slots(look, s, same).size() == 2);
    // Only requests.
    speech::BoardSentence statement = come;
    statement.kind = speech::SentenceKind::statement;
    CHECK(speech::request_slots(statement, s, same).empty());

    // Which sentences are requests: an address with a verb and an object.
    speech::Utterance u;
    u.frame = speech::Frame::address;
    u.words = {{0x3f, 2}, {4, 6}, {0x34, 5}};
    CHECK(speech::is_request(u));
    u.frame = speech::Frame::intent;  // "Fred push toy" tells, not asks
    CHECK(!speech::is_request(u));
    u.frame = speech::Frame::address;
    u.words = {{0x10, 4}, {0x41, 2}, {5, 6}};  // "Fred scared run"
    CHECK(!speech::is_request(u));
}

void words_compare_as_native() {
    CHECK(speech::same_word("Norn", "norn"));
    CHECK(speech::same_word("push", "push"));
    CHECK(!speech::same_word("push", "pull"));
    CHECK(!speech::same_word("push", "pus"));
    CHECK(!speech::same_word("", ""));
    CHECK(!speech::same_word(nullptr, "push"));
}

}  // namespace

int main() {
    earshot_is_native();
    board_keeps_recent_sentences();
    one_speaker_at_a_time();
    when_to_ask();
    corrections();
    requests();
    words_compare_as_native();
    if (g_failures != 0) {
        std::printf("speech conversation: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("speech conversation: ok\n");
    return 0;
}
