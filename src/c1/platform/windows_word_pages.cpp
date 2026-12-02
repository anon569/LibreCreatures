#include "windows_word_pages.hpp"

#include "../brain/blackboard.hpp"
#include "../brain/word_page.hpp"
#include "../common/extensions.hpp"
#include "../common/lab_trace.hpp"
#include "../creatures/speech/speech_store.hpp"
#include "../display/image.hpp"
#include "../world/geometry.hpp"
#include "../world/runtime.hpp"
#include "windows_macro_host.hpp"
#include "windows_shell.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace creatures1::platform {

namespace {

namespace brain = creatures1::brain;
namespace display = creatures1::display;
namespace objects = creatures1::objects;
namespace speech = creatures1::creatures::speech;

// The parts of the computer (the world file's learning computer).
constexpr int kBodyPart = 0;
constexpr int kScreenPart = 1;
constexpr int kLampsPart = 2;

// Its screen pictures (comp.spr): the sparkle, and the empty screen.
constexpr std::uint8_t kSparkleFrame = 57;
constexpr std::uint8_t kIdleFrame = 61;

// The show after a turn of the page, as the computer's own script shows a
// word, in world ticks: the sparkle, then the word and its picture.
constexpr int kSparkleTicks = 4;
constexpr int kShowTicks = 70;
constexpr int kKeyPressedTicks = 3;
// How often a world without a computer is searched again.
constexpr int kSearchTicks = 100;

constexpr creatures1::sound::SoundId sound_id(const char (&name)[5]) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(name[0])) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(name[1]))
               << 8 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(name[2]))
               << 16 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(name[3]))
               << 24;
}
// The game's own short click.
constexpr creatures1::sound::SoundId kClickSound = sound_id("clik");

enum class Show { none, sparkle, word };

struct Computer {
    brain::Blackboard* board = nullptr;
    int pressed_ticks = 0;
    Show show = Show::none;
    int show_ticks = 0;
    // The page was turned while the computer's own script was showing a
    // word: after the sparkle its picture comes back as the script had it.
    bool during_script = false;
    bool script_animating = false;
};

struct State {
    bool attached = false;
    int search_ticks = 0;
    std::vector<Computer> computers;
};

State& state() {
    static State instance;
    return instance;
}

// The second page's screen galleries, one per sprite file.  They are kept
// for the whole run: a computer's screen may still show one while its world
// is taken down.
std::map<std::pair<display::SpriteFileId, std::int32_t>,
         std::unique_ptr<display::Gallery>>&
second_page_galleries() {
    static std::map<std::pair<display::SpriteFileId, std::int32_t>,
                    std::unique_ptr<display::Gallery>>
        galleries;
    return galleries;
}

display::Gallery* second_page_gallery(C1WindowsDocument& document,
                                      display::Gallery& source) {
    if (source.images == nullptr ||
        source.image_count < brain::kComputerFrameCount) {
        return nullptr;
    }
    const auto key =
        std::make_pair(source.sprite_file_id, source.header_record_index);
    auto& galleries = second_page_galleries();
    const auto found = galleries.find(key);
    if (found != galleries.end() &&
        found->second->image_count == source.image_count) {
        return found->second.get();
    }

    // Every frame of the computer's own, copied while it is at hand.
    std::vector<std::vector<std::uint8_t>> frames(source.image_count);
    for (std::uint32_t i = 0; i < source.image_count; ++i) {
        display::Image& image = source.images[i];
        const std::uint8_t* pixels = document.indexed_image_pixels(image);
        if (pixels == nullptr) {
            return nullptr;
        }
        frames[i].assign(pixels, pixels + static_cast<std::size_t>(
                                              image.width()) *
                                              static_cast<std::size_t>(
                                                  image.height()));
    }
    const auto native_frame =
        [&](std::size_t frame) -> const std::uint8_t* {
        if (frame >= frames.size() ||
            source.images[frame].width() != brain::kPictureWidth ||
            source.images[frame].height() != brain::kPictureHeight) {
            return nullptr;
        }
        return frames[frame].data();
    };

    auto gallery = std::make_unique<display::Gallery>();
    gallery->sprite_file_id = source.sprite_file_id;
    gallery->header_record_index = source.header_record_index;
    gallery->image_count = source.image_count;
    gallery->reference_count = 1;
    gallery->images = std::make_unique<display::Image[]>(source.image_count);
    for (std::uint32_t i = 0; i < source.image_count; ++i) {
        const display::Image& image = source.images[i];
        const std::size_t size = frames[i].size();
        auto pixels = std::make_unique<std::uint8_t[]>(size == 0 ? 1 : size);
        bool drawn = false;
        const std::size_t picture = i - brain::kFirstPictureFrame;
        if (i >= brain::kFirstPictureFrame &&
            picture < brain::kWordPagePictureCount) {
            if (image.width() != brain::kPictureWidth ||
                image.height() != brain::kPictureHeight ||
                !brain::draw_word_page_picture(picture, native_frame,
                                               pixels.get())) {
                return nullptr;  // not the computer's sprite file
            }
            drawn = true;
        } else if (size != 0) {
            std::memcpy(pixels.get(), frames[i].data(), size);
        }
        gallery->images[i].adopt_pixels(gallery.get(), image.width(),
                                        image.height(), std::move(pixels),
                                        drawn);
    }
    display::Gallery* made = gallery.get();
    galleries[key] = std::move(gallery);
    return made;
}

objects::Entity* part_entity(brain::Blackboard& board, int part) {
    if (part >= board.part_count()) {
        return nullptr;
    }
    return board.part(static_cast<std::size_t>(part)).entity.get();
}

bool is_live(C1WindowsDocument& document, const brain::Blackboard* board) {
    creatures1::world::WorldRuntime* runtime = document.world_runtime();
    return runtime != nullptr && board != nullptr &&
           runtime->owns_non_scenery_object(*board);
}

bool script_running(C1WindowsDocument& document,
                    const brain::Blackboard& board) {
    for (std::size_t i = 0; i < document.running_macro_count(); ++i) {
        const creatures1::scripting::MacroObjectContext* macro =
            document.running_macro_at(i);
        if (macro != nullptr && macro->script_owner == &board) {
            return true;
        }
    }
    return false;
}

void draw_key(C1WindowsDocument& document, brain::Blackboard& board,
              bool pressed) {
    objects::Entity* body = part_entity(board, kBodyPart);
    if (body == nullptr) {
        return;
    }
    std::array<std::uint8_t,
               brain::kPageKeyDrawnWidth * brain::kPageKeyDrawnHeight>
        key{};
    brain::draw_page_key(board.second_page_shown() ? 2 : 1, pressed,
                         key.data());
    body->draw_overlay_pixels(brain::kPageKeyLeft, brain::kPageKeyTop,
                              brain::kPageKeyDrawnWidth,
                              brain::kPageKeyDrawnHeight, key.data());
    board.queue_primary_part_dirty_rect(document);
}

void clear_key(C1WindowsDocument& document, brain::Blackboard& board) {
    objects::Entity* body = part_entity(board, kBodyPart);
    if (body == nullptr || body->text_overlay_pixels() == nullptr) {
        return;
    }
    const std::array<std::uint8_t, brain::kPageKeyDrawnWidth *
                                       brain::kPageKeyDrawnHeight>
        clear{};
    body->draw_overlay_pixels(brain::kPageKeyLeft, brain::kPageKeyTop,
                              brain::kPageKeyDrawnWidth,
                              brain::kPageKeyDrawnHeight, clear.data());
    board.queue_primary_part_dirty_rect(document);
}

void animate(C1WindowsDocument& document, brain::Blackboard& board, int part,
             std::uint8_t base, const char* sequence) {
    WindowsEntityImageSequenceRenderHost redraw(document);
    board.set_image_index(base, part, redraw);
    if (sequence != nullptr) {
        // "[0123R]" and the two characters a script has after it.
        std::array<char, 32> text{};
        std::snprintf(text.data(), text.size(), "[%s] ", sequence);
        board.parse_image_sequence(text.data(), text.data() + text.size(),
                                   part);
    }
}

void pose(C1WindowsDocument& document, brain::Blackboard& board, int part) {
    WindowsEntityImageSequenceRenderHost redraw(document);
    board.set_relative_image_index(0, part, redraw);
}

std::uint8_t word_picture(const brain::Blackboard& board) {
    const std::uint32_t slot = board.object_variable_0();
    return static_cast<std::uint8_t>(
        brain::kFirstPictureFrame +
        4 * (slot < brain::kComputerWordCount ? slot : 0));
}

void attach(C1WindowsDocument& document) {
    State& s = state();
    s.computers.clear();
    creatures1::world::WorldRuntime* runtime = document.world_runtime();
    if (runtime == nullptr) {
        return;
    }
    const speech::ComputerPages& saved =
        speech::shared_speech_store().computer();
    for (std::size_t i = 0; i < runtime->object_count(); ++i) {
        auto* board = dynamic_cast<brain::Blackboard*>(runtime->object_at(i));
        if (board == nullptr || board->has_other_page() ||
            !brain::is_learning_computer(*board)) {
            continue;
        }
        objects::Entity* screen = part_entity(*board, kScreenPart);
        if (screen == nullptr || screen->gallery() == nullptr ||
            part_entity(*board, kBodyPart) == nullptr) {
            continue;
        }
        display::Gallery* pictures =
            second_page_gallery(document, *screen->gallery());
        if (pictures == nullptr) {
            continue;
        }
        std::array<brain::BlackboardWord, brain::Blackboard::kWordCount> words;
        std::array<std::uint32_t, brain::Blackboard::kWordCount> values;
        brain::second_page_words(*board, saved.typed_words, words, values);
        board->set_second_page(words, values, pictures);
        if (saved.second_page_shown) {
            board->turn_page();
        }
        draw_key(document, *board, false);
        s.computers.push_back({board});
    }
    s.attached = true;
    s.search_ticks = kSearchTicks;
    creatures1::common::lab_trace(creatures1::common::LabTrace::lifecycle,
                                  "word pages: %u computers",
                                  static_cast<unsigned>(s.computers.size()));
}

void detach(C1WindowsDocument& document) {
    State& s = state();
    WindowsBlackboardHost host(document);
    for (Computer& computer : s.computers) {
        if (!is_live(document, computer.board)) {
            continue;
        }
        const bool shown = computer.board->second_page_shown();
        computer.board->remove_second_page();
        clear_key(document, *computer.board);
        if (shown && computer.show == Show::word) {
            computer.board->redraw_display(false, host);
        }
    }
    s.computers.clear();
    s.attached = false;
}

void start_show(C1WindowsDocument& document, Computer& computer) {
    brain::Blackboard& board = *computer.board;
    computer.during_script = script_running(document, board);
    computer.script_animating = false;
    if (computer.during_script) {
        // The computer is showing a word already (an arrow, a click on the
        // screen or a creature started it): the sparkle plays over it, and
        // its own script still ends the show.
        const objects::Entity* screen = part_entity(board, kScreenPart);
        computer.script_animating =
            screen != nullptr && !screen->image_sequence_is_empty();
        WindowsBlackboardHost host(document);
        board.redraw_display(false, host);
    }
    animate(document, board, kScreenPart, kSparkleFrame, "0123");
    animate(document, board, kLampsPart,
            part_entity(board, kLampsPart) != nullptr
                ? part_entity(board, kLampsPart)->image_index_base()
                : 0,
            "012R");
    computer.show = Show::sparkle;
    computer.show_ticks = kSparkleTicks;
}

void tick_show(C1WindowsDocument& document, Computer& computer) {
    if (computer.show == Show::none) {
        return;
    }
    brain::Blackboard& board = *computer.board;
    const bool running = script_running(document, board);
    if (running && !computer.during_script) {
        // A click or a creature started the computer's own show.
        computer.show = Show::none;
        return;
    }
    if (--computer.show_ticks > 0) {
        return;
    }
    WindowsBlackboardHost host(document);
    if (computer.show == Show::sparkle && running) {
        // Back to the word the computer's script is showing, on the new
        // page: animated or held, as the script had it.
        if (computer.script_animating) {
            animate(document, board, kScreenPart, word_picture(board),
                    "0123R");
        } else {
            animate(document, board, kScreenPart, word_picture(board),
                    nullptr);
            pose(document, board, kScreenPart);
        }
        board.redraw_display(true, host);
        computer.show = Show::none;
        computer.during_script = false;
        return;
    }
    computer.during_script = false;
    if (computer.show == Show::sparkle) {
        animate(document, board, kScreenPart, word_picture(board), "0123R");
        board.redraw_display(true, host);
        computer.show = Show::word;
        computer.show_ticks = kShowTicks;
        return;
    }
    board.redraw_display(false, host);
    animate(document, board, kScreenPart, kIdleFrame, "0123R");
    pose(document, board, kLampsPart);
    computer.show = Show::none;
}

}  // namespace

void reset_word_pages() {
    State& s = state();
    s.computers.clear();
    s.attached = false;
    s.search_ticks = 0;
}

void tick_word_pages(C1WindowsDocument& document) {
    State& s = state();
    if (!LC_EXT(11)) {
        if (s.attached) {
            detach(document);
        }
        return;
    }
    if (!s.attached || (s.computers.empty() && --s.search_ticks <= 0)) {
        attach(document);
    }
    for (std::size_t i = 0; i < s.computers.size();) {
        Computer& computer = s.computers[i];
        if (!is_live(document, computer.board)) {
            s.computers.erase(s.computers.begin() +
                              static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if (computer.pressed_ticks > 0 && --computer.pressed_ticks == 0) {
            draw_key(document, *computer.board, false);
        }
        tick_show(document, computer);
        ++i;
    }
}

bool take_word_page_click(C1WindowsDocument& document,
                          creatures1::objects::Object& hit, int world_x,
                          int world_y) {
    State& s = state();
    if (!LC_EXT(11) || !s.attached) {
        return false;
    }
    for (Computer& computer : s.computers) {
        if (computer.board != &hit) {
            continue;
        }
        objects::Entity* body = part_entity(*computer.board, kBodyPart);
        if (body == nullptr) {
            return false;
        }
        int x = world_x - body->world_x();
        if (x < -creatures1::world::kWorldWidth / 2) {
            x += creatures1::world::kWorldWidth;
        } else if (x > creatures1::world::kWorldWidth / 2) {
            x -= creatures1::world::kWorldWidth;
        }
        const int y = world_y - body->world_y();
        if (!brain::on_page_key(x, y)) {
            return false;
        }
        if (computer.board->edit_mode_enabled()) {
            return true;  // a word is being typed: the page stays
        }
        computer.board->turn_page();
        speech::shared_speech_store().computer().second_page_shown =
            computer.board->second_page_shown();
        computer.board->play_sound_effect(kClickSound, 0, false, document);
        draw_key(document, *computer.board, true);
        computer.pressed_ticks = kKeyPressedTicks;
        start_show(document, computer);
        return true;
    }
    return false;
}

void record_word_pages(C1WindowsDocument& document) {
    State& s = state();
    if (!s.attached) {
        return;
    }
    speech::ComputerPages& pages = speech::shared_speech_store().computer();
    for (const Computer& computer : s.computers) {
        if (!is_live(document, computer.board)) {
            continue;
        }
        const brain::Blackboard& board = *computer.board;
        pages.second_page_shown = board.second_page_shown();
        for (std::size_t i = 0; i < brain::kComputerWordCount; ++i) {
            const brain::BlackboardWord& word =
                board.second_page_shown() ? board.word(i)
                                          : board.other_page_words()[i];
            pages.typed_words[i].assign(
                word.text.data(), ::strnlen(word.text.data(), word.text.size()));
        }
        break;  // one world, one computer's words
    }
}

}  // namespace creatures1::platform
