// The main toolbar's layout: pictures grow by whole multiples only and stay
// on one grid, and the room between them follows the window's width.

#include "ui/toolbar_layout.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <set>
#include <vector>

namespace ui = creatures1::ui;

namespace {

// The game's toolbar with ten kits: speak, help, web, play and pause,
// camera, choose and creature's view, then the kits.
constexpr ui::ToolbarItems kTenKits{18, 6};
constexpr ui::ToolbarItems kNoKits{8, 5};
constexpr ui::ToolbarItems kTwentyKits{28, 6};

// The narrowest button for each multiple up to 5, in picture pixels.
constexpr int kNarrowButton[] = {0, 22, 20, 20, 19, 19};

int total(const ui::ToolbarLayout& layout, ui::ToolbarItems items) {
    return layout.box_width + items.buttons * layout.button_width +
           items.separators * layout.separator_width;
}

void original_layout() {
    const ui::ToolbarLayout original;
    // The original's window: 640 pixels, of which the bar's borders take 12.
    assert(ui::lay_out_toolbar(kTenKits, 628, 1) == original);
    assert(ui::lay_out_toolbar(kTenKits, 624, 1) == original);
    assert(total(original, kTenKits) == 624);
    // It stays the original's in every window it fits into.
    for (int width = 624; width < 4000; ++width) {
        assert(ui::lay_out_toolbar(kTenKits, width, 1) == original);
    }
}

void narrow_windows() {
    struct Case {
        int width;
        int multiple;
        int button;
        int separator;
        int box;
    };
    // The speech box gives way first, down to 95 picture pixels, then the
    // separators, down to 3, then the buttons, and then the box again, down
    // to 60.  A still narrower window cuts the last buttons off.
    for (const Case& c :
         {Case{624, 1, 23, 10, 150}, Case{623, 1, 23, 10, 149},
          Case{569, 1, 23, 10, 95}, Case{568, 1, 23, 9, 95},
          Case{527, 1, 23, 3, 95}, Case{526, 1, 22, 3, 95},
          Case{509, 1, 22, 3, 95}, Case{508, 1, 22, 3, 94},
          Case{474, 1, 22, 3, 60}, Case{473, 1, 22, 3, 60},
          Case{4000, 2, 46, 20, 300}, Case{1248, 2, 46, 20, 300},
          Case{1247, 2, 46, 20, 298}, Case{1138, 2, 46, 20, 190},
          Case{1137, 2, 46, 18, 190}, Case{1054, 2, 46, 6, 190},
          Case{1053, 2, 44, 6, 190}, Case{1018, 2, 44, 6, 190},
          Case{1017, 2, 42, 6, 190}, Case{946, 2, 40, 6, 190},
          Case{945, 2, 40, 6, 188}, Case{876, 2, 40, 6, 120},
          Case{875, 2, 40, 6, 120}, Case{300, 2, 40, 6, 120},
          Case{1872, 3, 69, 30, 450}, Case{1419, 3, 60, 9, 285},
          Case{1314, 3, 60, 9, 180}, Case{1313, 3, 60, 9, 180}}) {
        const auto layout = ui::lay_out_toolbar(kTenKits, c.width, c.multiple);
        assert((layout == ui::ToolbarLayout{c.multiple, c.button,
                                            22 * c.multiple, c.separator,
                                            c.box}));
    }
}

void every_width() {
    for (const ui::ToolbarItems items : {kTenKits, kNoKits, kTwentyKits}) {
        for (const int k : {1, 2, 3, 4, 5}) {
            const int narrow = kNarrowButton[k] * k;
            const int least = items.buttons * narrow +
                              items.separators * 3 * k + 60 * k;
            const int natural = items.buttons * 23 * k +
                                items.separators * 10 * k + 150 * k;
            ui::ToolbarLayout last{k, narrow, 22 * k, 3 * k, 60 * k};
            for (int width = 1; width <= 5000; ++width) {
                const auto layout = ui::lay_out_toolbar(items, width, k);
                assert(layout.multiple == k);
                assert(layout.button_height == 22 * k);
                // Everything is on the grid of the enlarged pixels.
                assert(layout.button_width % k == 0 &&
                       layout.separator_width % k == 0 &&
                       layout.box_width % k == 0);
                // No part gets narrower as the window gets wider.
                assert(layout.button_width >= last.button_width &&
                       layout.separator_width >= last.separator_width &&
                       layout.box_width >= last.box_width);
                last = layout;

                const int used = total(layout, items);
                if (width < least) {
                    assert(used == least);  // cut off
                } else if (width >= natural) {
                    assert(used == natural);
                } else {
                    // Fits, and has no room for one more picture pixel in
                    // the parts that gave way last.
                    assert(used <= width);
                    const int parts = layout.box_width != 95 * k ? 1
                                      : layout.button_width < 23 * k
                                          ? items.buttons
                                      : layout.separator_width < 10 * k
                                          ? items.separators
                                          : 1;
                    assert(width - used < parts * k);
                }
            }
            assert(last.button_width == 23 * k &&
                   last.separator_width == 10 * k &&
                   last.box_width == 150 * k);
        }
    }
}

// A picture with one pixel of each kind in its corners and middle.
ui::ToolbarPicture sample_picture() {
    ui::ToolbarPicture picture;
    picture.width = 16;
    picture.height = 16;
    picture.pixels.assign(16 * 16, 0xc0c0c0);
    picture.pixels[0] = 0x000000;
    picture.pixels[15] = 0x808080;
    picture.pixels[7 * 16 + 5] = 0xff0000;
    picture.pixels[7 * 16 + 6] = 0xffffff;
    picture.pixels[14 * 16 + 15] = 0x00ff00;
    picture.pixels[15 * 16 + 3] = 0x0000ff;  // below the part a button shows
    return picture;
}

constexpr ui::ToolbarColours kColours{0x010101, 0x909090, 0xe3e3e3, 0xf0f0f0,
                                      0xfefefe};

// A button of an enlarged toolbar, and the place of its picture's rectangle
// and of the picture in that.
struct Button {
    ui::ToolbarLayout layout;
    int padding;
    int left;
    int top;
};

// Every spacing of every multiple, with the most padding and with less.
std::vector<Button> buttons() {
    std::vector<Button> all;
    for (const int k : {1, 2, 3, 4, 5}) {
        for (int width = kNarrowButton[k]; width <= 23; ++width) {
            for (const int padding : {5 * k, 2, 0, 3 * k}) {
                Button button;
                button.layout = {k, width * k, 22 * k, 10 * k, 150 * k};
                button.padding = padding;
                // The common controls leave 2 pixels of the button free on
                // each side of the rectangle, and half the padding above it.
                button.left = (width - 16) / 2 * k - 2;
                button.top = 3 * k - padding / 2;
                all.push_back(button);
            }
        }
    }
    return all;
}

void enabled_picture() {
    const auto picture = sample_picture();
    for (const Button& button : buttons()) {
        const int k = button.layout.multiple;
        const int left = button.left;
        const int top = button.top;
        const auto cell = ui::toolbar_button_picture(
            picture, kColours, button.layout, button.padding, false);
        // Pressed, it moves a pixel to the right and stays between the
        // button's edges of 2 pixels.
        assert(cell.width == button.layout.button_width - 5);
        assert(cell.height == button.layout.button_height - button.padding);
        assert(left >= 0 && left + 16 * k <= cell.width);
        assert(top >= 0 && top + 15 * k <= cell.height);
        assert(cell.pixels.size() ==
               static_cast<std::size_t>(cell.width * cell.height));
        int found = 0;
        for (int y = 0; y < cell.height; ++y) {
            for (int x = 0; x < cell.width; ++x) {
                const std::uint32_t colour =
                    cell.pixels[static_cast<std::size_t>(y * cell.width + x)];
                // The whole square of k x k pixels has its pixel's colour.
                const int px = x < left ? -1 : (x - left) / k;
                const int py = y < top ? -1 : (y - top) / k;
                std::uint32_t expected = 0xf0f0f0;
                if (px == 0 && py == 0) expected = 0x010101;
                if (px == 15 && py == 0) expected = 0x909090;
                if (px == 5 && py == 7) expected = 0xff0000;
                if (px == 6 && py == 7) expected = 0xfefefe;
                if (px == 15 && py == 14) expected = 0x00ff00;
                assert(colour == expected);
                found += colour != 0xf0f0f0;
            }
        }
        assert(found == 5 * k * k);
    }
}

void disabled_picture() {
    const auto picture = sample_picture();
    for (const Button& button : buttons()) {
        const int k = button.layout.multiple;
        const int left = button.left;
        const int top = button.top;
        const auto cell = ui::toolbar_button_picture(
            picture, kColours, button.layout, button.padding, true);
        assert(cell.width == button.layout.button_width - 4);
        assert(cell.height == button.layout.button_height - button.padding);
        assert(left >= 0 && left + 17 * k <= cell.width);
        assert(top >= 0 && top + 16 * k <= cell.height);
        const auto at = [&](int x, int y) {
            return cell.pixels[static_cast<std::size_t>(
                (top + y * k) * cell.width + left + x * k)];
        };
        // Silver and white do not show; the rest is etched in two colours,
        // and the highlight of the last column and row fits in the margin.
        assert(at(0, 0) == 0x909090 && at(1, 1) == 0xfefefe);
        assert(at(15, 0) == 0x909090 && at(16, 1) == 0xfefefe);
        assert(at(5, 7) == 0x909090 && at(6, 8) == 0xfefefe);
        assert(at(6, 7) == 0xf0f0f0 && at(7, 8) == 0xf0f0f0);
        assert(at(15, 14) == 0x909090 && at(16, 15) == 0xfefefe);
        int shadow = 0;
        int highlight = 0;
        for (const std::uint32_t colour : cell.pixels) {
            shadow += colour == 0x909090;
            highlight += colour == 0xfefefe;
            assert(colour == 0x909090 || colour == 0xfefefe ||
                   colour == 0xf0f0f0);
        }
        assert(shadow == 4 * k * k);
        assert(highlight == 4 * k * k);
    }
    // A shadow pixel wins over the highlight of its neighbour.
    ui::ToolbarPicture line;
    line.width = 16;
    line.height = 15;
    line.pixels.assign(16 * 15, 0xc0c0c0);
    line.pixels[0] = 0x000000;
    line.pixels[17] = 0x000000;
    const auto cell =
        ui::toolbar_button_picture(line, kColours, ui::ToolbarLayout{}, 5,
                                   true);
    assert(cell.width == 19);
    assert(cell.pixels[1 * 19 + 1] == 0x909090);
    assert(cell.pixels[2 * 19 + 2] == 0x909090);
    assert(cell.pixels[3 * 19 + 3] == 0xfefefe);
}

void detailed_picture() {
    ui::ToolbarPicture picture;
    picture.width = 32;
    picture.height = 32;
    picture.pixels.assign(32 * 32, ui::kFacePixel);
    picture.pixels[0] = 0x000000;
    picture.pixels[31] = 0x808080;
    picture.pixels[15 * 32 + 10] = 0xff0000;
    picture.pixels[15 * 32 + 12] = 0xffffff;
    picture.pixels[15 * 32 + 14] = 0xc0c0c0;
    picture.pixels[31 * 32 + 31] = 0x00ff00;
    for (const Button& button : buttons()) {
        // It stands where the picture of 16 x 15 pixels does, with pixels
        // half as large and one row more above and below.
        const int k = button.layout.multiple;
        if (k % 2 != 0) continue;
        const int size = k / 2;
        const int left = button.left;
        const int top = button.top - size;
        const auto enabled = ui::toolbar_button_picture(
            picture, kColours, button.layout, button.padding, false);
        const auto disabled = ui::toolbar_button_picture(
            picture, kColours, button.layout, button.padding, true);
        assert(enabled.width == button.layout.button_width - 5);
        assert(disabled.width == button.layout.button_width - 4);
        assert(enabled.height == button.layout.button_height - button.padding);
        assert(disabled.height == enabled.height);
        assert(left + 32 * size <= enabled.width);
        assert(left + 33 * size <= disabled.width);
        assert(top >= 0 && top + 33 * size <= enabled.height);
        for (int y = 0; y < enabled.height; ++y) {
            for (int x = 0; x < disabled.width; ++x) {
                const int px = x < left ? -1 : (x - left) / size;
                const int py = y < top ? -1 : (y - top) / size;
                const auto drawn = [&](int column, int row) {
                    return px == column && py == row;
                };
                // Black and white are the system's colours, and so is the
                // face.  Grey and silver are the picture's own.
                std::uint32_t expected = 0xf0f0f0;
                if (drawn(0, 0)) expected = 0x010101;
                if (drawn(31, 0)) expected = 0x808080;
                if (drawn(10, 15)) expected = 0xff0000;
                if (drawn(12, 15)) expected = 0xfefefe;
                if (drawn(14, 15)) expected = 0xc0c0c0;
                if (drawn(31, 31)) expected = 0x00ff00;
                if (x < enabled.width) {
                    assert(enabled.pixels[static_cast<std::size_t>(
                               y * enabled.width + x)] == expected);
                }
                // Disabled, it is in shades between the shadow colour and
                // the face, with a highlight one of its pixels further right
                // and down.
                expected = 0xf0f0f0;
                if (drawn(1, 1) || drawn(32, 1) || drawn(11, 16) ||
                    drawn(13, 16) || drawn(15, 16) || drawn(32, 32)) {
                    expected = 0xfefefe;
                }
                if (drawn(0, 0)) expected = 0x909090;
                if (drawn(31, 0)) expected = 0xc9c9c9;
                if (drawn(10, 15)) expected = 0xb9b9b9;
                if (drawn(12, 15)) expected = 0xfefefe;
                if (drawn(14, 15)) expected = 0xdcdcdc;
                if (drawn(31, 31)) expected = 0xd0d0d0;
                assert(disabled.pixels[static_cast<std::size_t>(
                           y * disabled.width + x)] == expected);
            }
        }
    }
}

void disabled_shades() {
    // From black to white, a brighter grey is never darker; only black has
    // the shadow colour itself, and only white the highlight.
    ui::ToolbarPicture picture;
    picture.width = 32;
    picture.height = 32;
    for (std::uint32_t grey = 0; grey < 256; ++grey) {
        picture.pixels.insert(picture.pixels.end(), 4, grey * 0x010101);
    }
    ui::ToolbarLayout layout;
    layout.multiple = 2;
    layout.button_width *= 2;
    layout.button_height *= 2;
    const auto disabled =
        ui::toolbar_button_picture(picture, kColours, layout, 0, true);
    std::uint32_t last = 0;
    for (std::uint32_t grey = 0; grey < 256; ++grey) {
        // Its button is 46 x 44 pixels, 4 less wide without its edges.
        const std::size_t at =
            (5 + grey / 8) * 42 + 4 + static_cast<std::size_t>(grey % 8) * 4;
        const std::uint32_t shade = disabled.pixels[at];
        assert(shade % 0x010101 == 0);
        assert(shade >= last);
        assert((shade == 0x909090) == (grey == 0));
        assert((shade == 0xfefefe) == (grey == 255));
        assert(grey == 255 || shade <= 0xf0f0f0);
        last = shade;
    }
}

void small_picture() {
    // A bitmap smaller than a button's picture is drawn as far as it goes.
    ui::ToolbarPicture picture;
    picture.width = 2;
    picture.height = 1;
    picture.pixels = {0xff0000, 0x0000ff};
    const auto cell = ui::toolbar_button_picture(
        picture, kColours, ui::lay_out_toolbar(kTenKits, 4000, 2), 10, false);
    std::set<std::uint32_t> colours(cell.pixels.begin(), cell.pixels.end());
    assert((colours == std::set<std::uint32_t>{0xf0f0f0, 0xff0000, 0x0000ff}));
}

} // namespace

int main() {
    original_layout();
    narrow_windows();
    every_width();
    enabled_picture();
    disabled_picture();
    detailed_picture();
    disabled_shades();
    small_picture();
    std::puts("c1_toolbar_layout_test: ok");
    return 0;
}
