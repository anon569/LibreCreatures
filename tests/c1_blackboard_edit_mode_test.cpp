// Blackboard::set_edit_mode and the shared text input (row 96).
//
// Blackboard::SetEditMode @0042ca90 empties the typed buffer and gives the
// typing to the hand whether or not the board was in edit mode.  With row 96
// a board that is not in edit mode and is told to leave it (`bbd: edit 0`,
// which the learning computer runs on every push) leaves the typing alone.
// Turning edit mode on, and leaving it from edit mode, are unchanged.
//
// The expectations follow LC_FIX(96), so the test also holds for a native
// build of the engine.
#include "brain/blackboard.hpp"
#include "common/compat.hpp"
#include "objects/entity.hpp"
#include "objects/object.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace c1 = creatures1;
using c1::brain::Blackboard;

namespace {

int g_failures = 0;

// The hand's maximum length that SetEditMode @0042ca90 sets (0x18).
constexpr std::uint32_t kHandMaximumLength = 0x18;

#define CHECK(condition)                                                      \
    do {                                                                      \
        if (!(condition)) {                                                   \
            std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__,      \
                        #condition);                                          \
            ++g_failures;                                                     \
        }                                                                     \
    } while (false)

// The shared text input as the document keeps it: a target (nullptr is the
// hand), a maximum length, the allowed characters and the typed text.
class Runtime final : public c1::brain::BlackboardRuntimeHost {
public:
    c1::objects::Object hand;
    c1::objects::Object* target = nullptr;
    std::uint32_t maximum = 0x50;
    std::uint32_t allowed = c1::brain::kNormalTextInputFlags;
    std::string typed;
    int clears = 0;
    int configures = 0;

    c1::world::ViewportBounds sound_viewport() const override {
        return {0, 0, 0x2000, 0x1000};
    }
    c1::objects::Object* pointer_tool() const override {
        return const_cast<c1::objects::Object*>(&hand);
    }
    void clear_text_input() override {
        ++clears;
        typed.clear();
    }
    void configure_text_input(c1::objects::Object* t, std::uint32_t m,
                              std::uint32_t a) override {
        ++configures;
        target = t == &hand ? nullptr : t;
        maximum = m;
        allowed = a;
    }
    void update_text_input(c1::objects::Object&, std::string_view) override {
        ++g_failures;
        std::printf("update_text_input called\n");
    }
};

// The board has no part 0 entity, so its redraw draws nothing; these hosts
// are never reached.
class Raster final : public c1::objects::EntityRasterHost {
public:
    std::uint8_t* current_image_pixels(c1::objects::Entity&, int& width,
                                       int& height) override {
        width = 0;
        height = 0;
        return nullptr;
    }
    const std::uint8_t* charset_glyph_rows(std::uint8_t) const override {
        return nullptr;
    }
    int charset_glyph_advance_width(std::uint8_t) const override { return 0; }
};

class Redraw final : public c1::objects::CompoundObjectMoveRedrawHost {
public:
    void redraw_after_compound_object_move(c1::objects::CompoundObject&,
                                           const c1::world::WorldRect&,
                                           const c1::world::WorldRect&) override {}
    void queue_compound_object_dirty_rect(c1::objects::CompoundObject&,
                                          const c1::world::WorldRect&) override {}
};

class Display final : public c1::brain::BlackboardDisplayHost {
public:
    Raster raster;
    Redraw redraw;
    c1::objects::EntityRasterHost& raster_host() override { return raster; }
    c1::objects::CompoundObjectMoveRedrawHost& redraw_host() override {
        return redraw;
    }
};

void set_word(Blackboard& board, std::size_t index, const char* text) {
    auto& word = board.word(index).text;
    word.fill('\0');
    for (std::size_t i = 0; text[i] != '\0' && i + 1 < word.size(); ++i) {
        word[i] = text[i];
    }
}

// The hand is typing; the board is not in edit mode and is told to leave
// it, as a creature's push of the learning computer does.
void edit_off_while_not_editing(bool fixed) {
    Blackboard board;
    Runtime runtime;
    Display display;
    board.set_object_variable(0, 3);
    set_word(board, 3, "ball");
    runtime.typed = "hello";

    board.set_edit_mode(false, runtime, display);

    CHECK(!board.edit_mode_enabled());
    CHECK(std::string_view(board.word(3).text.data()) == "ball");
    CHECK(runtime.target == nullptr);
    if (fixed) {
        CHECK(runtime.typed == "hello");
        CHECK(runtime.clears == 0);
        CHECK(runtime.configures == 0);
    } else {
        CHECK(runtime.typed.empty());
        CHECK(runtime.clears == 1);
        CHECK(runtime.configures == 1);
        CHECK(runtime.maximum == kHandMaximumLength);
        CHECK(runtime.allowed == c1::brain::kNormalTextInputFlags);
    }

    // A second push changes nothing more.
    board.set_edit_mode(false, runtime, display);
    CHECK(runtime.typed == (fixed ? "hello" : ""));
    CHECK(runtime.clears == (fixed ? 0 : 2));
}

// The player clicks the computer to teach it a word, then a push ends the
// edit: both sides of row 96 take the typing back to the hand.
void edit_on_then_off(bool /*fixed*/) {
    Blackboard board;
    Runtime runtime;
    Display display;
    board.set_object_variable(0, 5);
    set_word(board, 5, "lemon");
    runtime.typed = "hello";

    board.set_edit_mode(true, runtime, display);
    CHECK(board.edit_mode_enabled());
    CHECK(runtime.typed.empty());
    CHECK(runtime.clears == 1);
    CHECK(runtime.target == &board);
    CHECK(runtime.allowed ==
          static_cast<std::uint32_t>(c1::brain::TextInputCharacter::letters));
    CHECK(board.word(5).text[0] == '\0');

    runtime.typed = "app";
    board.set_edit_mode(false, runtime, display);
    CHECK(!board.edit_mode_enabled());
    CHECK(runtime.typed.empty());
    CHECK(runtime.clears == 2);
    CHECK(runtime.target == nullptr);
    CHECK(runtime.maximum == kHandMaximumLength);
    CHECK(runtime.allowed == c1::brain::kNormalTextInputFlags);
}

// Turning edit mode on while already in it starts the word again.
void edit_on_twice(bool /*fixed*/) {
    Blackboard board;
    Runtime runtime;
    Display display;
    board.set_edit_mode(true, runtime, display);
    runtime.typed = "ap";
    board.set_edit_mode(true, runtime, display);
    CHECK(board.edit_mode_enabled());
    CHECK(runtime.typed.empty());
    CHECK(runtime.clears == 2);
    CHECK(runtime.target == &board);
}

// Two boards: one in edit mode, the other pushed.  With row 96 the pushed
// board leaves the first board's typing alone; natively the typing goes
// back to the hand, empty.
void other_board_pushed(bool fixed) {
    Blackboard editing;
    Blackboard pushed;
    Runtime runtime;
    Display display;
    editing.set_edit_mode(true, runtime, display);
    runtime.typed = "dol";

    pushed.set_edit_mode(false, runtime, display);
    CHECK(editing.edit_mode_enabled());
    if (fixed) {
        CHECK(runtime.typed == "dol");
        CHECK(runtime.target == &editing);
    } else {
        CHECK(runtime.typed.empty());
        CHECK(runtime.target == nullptr);
    }
}

} // namespace

int main() {
    const bool fixed = LC_FIX(96);
    edit_off_while_not_editing(fixed);
    edit_on_then_off(fixed);
    edit_on_twice(fixed);
    other_board_pushed(fixed);
    if (g_failures != 0) {
        std::printf("%d checks failed (row 96 %s)\n", g_failures,
                    fixed ? "fixed" : "native");
        return 1;
    }
    std::printf("blackboard edit mode: all checks passed (row 96 %s)\n",
                fixed ? "fixed" : "native");
    return 0;
}
