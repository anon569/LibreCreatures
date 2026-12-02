// The learning computer's second page (docs/extensions.md, row 11): the
// newborn's sounds for its words, the board's pages, the pictures and the
// page key, over plain data.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "brain/blackboard.hpp"
#include "brain/word_page.hpp"
#include "creatures/learned_words.hpp"
#include "creatures/speech/speech_store.hpp"
#include "creatures/speech/word_page.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace brain = creatures1::brain;
namespace creatures = creatures1::creatures;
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

// Every word the vocabulary banks of one partition (0: the banks of
// classifier 0x0401...., 4: the others) hold.
std::set<std::string> bank_words(std::size_t partition) {
    std::set<std::string> words;
    for (std::size_t b = partition; b < partition + 4; ++b) {
        const creatures::VocabularyWordBank& bank =
            creatures::kRandomizedVocabularyBanks[b];
        for (const char* w : {bank.word_0, bank.word_1, bank.word_2,
                              bank.word_3, bank.word_4}) {
            if (w != nullptr) {
                words.insert(w);
            }
        }
    }
    return words;
}

void newborn_sounds() {
    speech::ExtraWordRecords a{};
    speech::ExtraWordRecords b{};
    speech::babble_extra_words(a, 0x12345678u, 0x04010000u);
    speech::babble_extra_words(b, 0x12345678u, 0x04010000u);
    const std::set<std::string> first = bank_words(0);
    for (std::size_t i = 0; i < speech::kExtraWordCount; ++i) {
        // The same each time for one creature.
        CHECK(std::strcmp(a[i].recognized_word, b[i].recognized_word) == 0);
        CHECK(a[i].reinforcement == b[i].reinforcement);
        // A weak newborn's word from its own partition's banks, heard and
        // said alike.
        CHECK(a[i].recognized_word[0] != '\0');
        CHECK(first.count(a[i].recognized_word) == 1);
        CHECK(std::strcmp(a[i].recognized_word, a[i].response_word) == 0);
        CHECK(a[i].reinforcement >= 0x1eu && a[i].reinforcement <= 0x32u);
    }

    // The other partition's banks for the other classifiers.
    speech::ExtraWordRecords c{};
    speech::babble_extra_words(c, 0x12345678u, 0x04020000u);
    const std::set<std::string> second = bank_words(4);
    for (const creatures::LearnedWordRecord& word : c) {
        CHECK(second.count(word.recognized_word) == 1);
    }

    // Each creature its own: some word or strength differs between two.
    speech::ExtraWordRecords d{};
    speech::babble_extra_words(d, 0x12345679u, 0x04010000u);
    bool differs = false;
    for (std::size_t i = 0; i < speech::kExtraWordCount; ++i) {
        differs = differs ||
                  std::strcmp(a[i].recognized_word, d[i].recognized_word) != 0 ||
                  a[i].reinforcement != d[i].reinforcement;
    }
    CHECK(differs);
}

void records_and_texts() {
    CHECK(speech::extra_word_record(speech::ExtraWord::want) == 0x50);
    CHECK(speech::extra_word_record(speech::ExtraWord::baby) == 0x5d);
    CHECK(!speech::is_extra_word_record(0x4f));
    CHECK(speech::is_extra_word_record(0x50));
    CHECK(speech::is_extra_word_record(0x5d));
    CHECK(!speech::is_extra_word_record(0x5e));
    for (const char* text : speech::kExtraWordTexts) {
        // Each fits the computer's ten-character word slot.
        CHECK(text != nullptr && std::strlen(text) > 0 &&
              std::strlen(text) < brain::Blackboard::kWordCapacity);
    }
    CHECK(std::strcmp(speech::kExtraWordTexts[9], "buddy") == 0);
}

void set_word(brain::Blackboard& board, std::size_t i, const char* text,
              std::uint32_t value) {
    board.word(i).text.fill('\0');
    std::memcpy(board.word(i).text.data(), text, std::strlen(text));
    board.set_word_value(i, value);
}

std::string word_text(const brain::Blackboard& board, std::size_t i) {
    return board.word(i).text.data();
}

void board_pages() {
    static const char* const kNative[] = {
        "sleep", "look", "push", "pull", "stop", "yes",  "no",
        "come",  "run",  "get",  "drop", "what", "left", "right"};
    auto board = brain::Blackboard::create();
    for (std::size_t i = 0; i < brain::kComputerWordCount; ++i) {
        set_word(*board, i, kNative[i], brain::kComputerFirstPageValues[i]);
    }
    set_word(*board, 14, "spare", 0x77);
    CHECK(brain::is_learning_computer(*board));

    // Another board (a changed value) is not the computer.
    auto other = brain::Blackboard::create();
    for (std::size_t i = 0; i < brain::kComputerWordCount; ++i) {
        set_word(*other, i, kNative[i], brain::kComputerFirstPageValues[i]);
    }
    other->set_word_value(3, 0x30);
    CHECK(!brain::is_learning_computer(*other));

    // The second page: the page's words, one typed over, the spare slots
    // kept.
    std::array<std::string, brain::kComputerWordCount> typed{};
    typed[0] = "wish";
    std::array<brain::BlackboardWord, brain::Blackboard::kWordCount> words{};
    std::array<std::uint32_t, brain::Blackboard::kWordCount> values{};
    brain::second_page_words(*board, typed, words, values);
    CHECK(std::string(words[0].text.data()) == "wish");
    CHECK(std::string(words[9].text.data()) == "buddy");
    CHECK(values[0] == 0x50 && values[13] == 0x5d);
    CHECK(std::string(words[14].text.data()) == "spare" && values[14] == 0x77);

    // Turning shows it, and back.
    CHECK(!board->has_other_page());
    board->turn_page();  // nothing to turn to
    CHECK(!board->second_page_shown() && word_text(*board, 0) == "sleep");
    board->set_second_page(words, values, nullptr);
    CHECK(board->has_other_page());
    board->turn_page();
    CHECK(board->second_page_shown());
    CHECK(word_text(*board, 0) == "wish" && board->word_value(0) == 0x50);
    CHECK(std::string(board->other_page_words()[0].text.data()) == "sleep");
    CHECK(!brain::is_learning_computer(*board));
    board->turn_page();
    CHECK(!board->second_page_shown() && word_text(*board, 0) == "sleep");
    CHECK(brain::is_learning_computer(*board));

    // Forgetting the page while it is shown brings the first back.
    board->turn_page();
    board->remove_second_page();
    CHECK(!board->has_other_page() && !board->second_page_shown());
    CHECK(word_text(*board, 0) == "sleep" && board->word_value(0) == 0x09);
}

void pictures() {
    std::vector<std::uint8_t> ground(brain::kPictureWidth *
                                     brain::kPictureHeight, 26);
    const brain::ComputerFrame frames = [&](std::size_t frame) {
        return frame < brain::kComputerFrameCount ? ground.data() : nullptr;
    };
    const brain::ComputerFrame none = [](std::size_t) {
        return static_cast<const std::uint8_t*>(nullptr);
    };
    std::vector<std::uint8_t> out(brain::kPictureWidth * brain::kPictureHeight);
    bool some_copy = false;
    for (std::size_t i = 0; i < brain::kWordPagePictureCount; ++i) {
        const brain::WordPagePicture& picture = brain::kWordPagePictures[i];
        CHECK(picture.part_count > 0 || picture.row_count > 0);
        CHECK(brain::draw_word_page_picture(i, frames, out.data()));
        bool inked = false;
        for (int y = 0; y < brain::kPictureHeight; ++y) {
            // The last two columns stay clear, as in comp.spr's frames.
            CHECK(out[y * brain::kPictureWidth + 34] == 0);
            CHECK(out[y * brain::kPictureWidth + 35] == 0);
            for (int x = 0; x < 34; ++x) {
                inked = inked || out[y * brain::kPictureWidth + x] != 26;
            }
        }
        // (A picture that is only the game's own frame shows its ground
        // here, where the frames are ground.)
        CHECK(inked || picture.row_count == 0);
        if (picture.part_count > 0) {
            some_copy = true;
            // Without the game's frame it cannot be drawn.
            CHECK(!brain::draw_word_page_picture(i, none, out.data()));
        }
    }
    CHECK(some_copy);
    CHECK(!brain::draw_word_page_picture(brain::kWordPagePictureCount, frames,
                                         out.data()));
}

void page_key() {
    using Key = std::array<std::uint8_t, brain::kPageKeyDrawnWidth *
                                             brain::kPageKeyDrawnHeight>;
    Key one{};
    Key two{};
    Key pressed{};
    brain::draw_page_key(1, false, one.data());
    brain::draw_page_key(2, false, two.data());
    brain::draw_page_key(1, true, pressed.data());
    // The lit number tells the page; a press sinks the key.
    CHECK(one != two);
    CHECK(one != pressed);
    int painted = 0;
    for (std::uint8_t v : one) {
        painted += v != 0;
    }
    CHECK(painted > brain::kPageKeyWidth * brain::kPageKeyHeight / 2);
    CHECK(brain::on_page_key(brain::kPageKeyLeft, brain::kPageKeyTop));
    CHECK(!brain::on_page_key(brain::kPageKeyLeft - 1, brain::kPageKeyTop));
    CHECK(!brain::on_page_key(brain::kPageKeyLeft + brain::kPageKeyWidth,
                              brain::kPageKeyTop));
}

void store_lines() {
    speech::SpeechStore store;
    store.computer().second_page_shown = true;
    store.computer().typed_words[1] = "again";
    store.computer().typed_words[2] = "very";  // the page's own: not written
    speech::CreatureRecord& fred = store.record(0x11);
    speech::babble_extra_words(fred.words, 0x11, 0x04010000u);
    fred.has_words = true;
    std::snprintf(fred.words[0].recognized_word,
                  sizeof fred.words[0].recognized_word, "want");
    std::snprintf(fred.words[0].response_word,
                  sizeof fred.words[0].response_word, "want");
    fred.words[0].reinforcement = 0xc8;
    const std::string text =
        store.write([](std::uint32_t m) { return m == 0x11; });
    CHECK(text.find("computer page 2\n") != std::string::npos);
    CHECK(text.find("computer word more again\n") != std::string::npos);
    CHECK(text.find("computer word very") == std::string::npos);
    CHECK(text.find("  word want 200 want want\n") != std::string::npos);

    speech::SpeechStore loaded;
    CHECK(loaded.read(text));
    CHECK(loaded.computer().second_page_shown);
    CHECK(loaded.computer().typed_words[1] == "again");
    CHECK(loaded.computer().typed_words[2].empty());
    const speech::CreatureRecord* f = loaded.find(0x11);
    CHECK(f != nullptr && f->has_words);
    if (f != nullptr) {
        for (std::size_t i = 0; i < speech::kExtraWordCount; ++i) {
            CHECK(std::strcmp(f->words[i].recognized_word,
                              fred.words[i].recognized_word) == 0);
            CHECK(std::strcmp(f->words[i].response_word,
                              fred.words[i].response_word) == 0);
            CHECK(f->words[i].reinforcement == fred.words[i].reinforcement);
        }
    }
    CHECK(loaded.write([](std::uint32_t m) { return m == 0x11; }) == text);

    // A file of an earlier version, without the lines: page 1, no words.
    speech::SpeechStore old;
    CHECK(old.read(text.substr(0, text.find('\n') + 1)));
    CHECK(!old.computer().second_page_shown);
    CHECK(old.find(0x11) == nullptr);
}

// "like" and "hate" were once "good" and "bad": a store that names them so
// reads into the same words, now said as the page says them.
void former_words() {
    speech::SpeechStore store;
    CHECK(store.read("LibreCreatures extension data 1\n"
                     "computer word good fine\n"
                     "creature 00000011\n"
                     "  word good 200 good good\n"
                     "  word bad 210 bad bad\n"
                     "  word happy 220 bad bad\n"));
    CHECK(store.computer().typed_words[3] == "fine");
    const speech::CreatureRecord* f = store.find(0x11);
    CHECK(f != nullptr && f->has_words);
    if (f != nullptr) {
        CHECK(std::strcmp(f->words[3].recognized_word, "like") == 0);
        CHECK(std::strcmp(f->words[3].response_word, "like") == 0);
        CHECK(f->words[3].reinforcement == 200);
        CHECK(std::strcmp(f->words[4].recognized_word, "hate") == 0);
        CHECK(f->words[4].reinforcement == 210);
        // Only the renamed word's own record changes.
        CHECK(std::strcmp(f->words[5].recognized_word, "bad") == 0);
    }
    const std::string text =
        store.write([](std::uint32_t m) { return m == 0x11; });
    CHECK(text.find("computer word like fine\n") != std::string::npos);
    CHECK(text.find("  word like 200 like like\n") != std::string::npos);
    CHECK(text.find("  word hate 210 hate hate\n") != std::string::npos);
}

}  // namespace

int main() {
    newborn_sounds();
    records_and_texts();
    board_pages();
    pictures();
    page_key();
    store_lines();
    former_words();
    if (g_failures != 0) {
        std::printf("second word page: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("second word page: ok\n");
    return 0;
}
