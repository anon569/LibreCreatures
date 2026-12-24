// The main toolbar's layout: pictures grow by whole multiples only, and the
// room between them follows the window's width.

#include "ui/toolbar_layout.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <set>

namespace ui = creatures1::ui;

namespace {

// The game's toolbar with ten kits: speak, help, web, play and pause,
// camera, choose and creature's view, then the kits.
constexpr ui::ToolbarItems kTenKits{18, 6};
constexpr ui::ToolbarItems kNoKits{8, 5};
constexpr ui::ToolbarItems kTwentyKits{28, 6};
constexpr int kTall = 100000;

int total(const ui::ToolbarLayout& layout, ui::ToolbarItems items) {
    return layout.box_width + items.buttons * layout.button_width +
           items.separators * layout.separator_width;
}

void original_layout() {
    const ui::ToolbarLayout original;
    // The original's window: 640 pixels, of which the bar's borders take 12.
    assert(ui::lay_out_toolbar(kTenKits, 628, 420, 0) == original);
    assert(ui::lay_out_toolbar(kTenKits, 624, 420, 0) == original);
    assert(total(original, kTenKits) == 624);
    // Normal stays the original's layout in every window it fits into.
    for (int width = 624; width < 4000; ++width) {
        assert(ui::lay_out_toolbar(kTenKits, width, kTall, 1) == original);
    }
}

void window_multiples() {
    struct Case {
        int size;
        int multiple;
    };
    // The bar needs 926 pixels at double size and 1353 at triple; between
    // two multiples that fit, the one nearer the window's width is taken.
    for (const Case& c : {Case{300, 1}, Case{925, 1}, Case{926, 2},
                          Case{940, 2}, Case{1248, 2}, Case{1500, 2},
                          Case{1528, 2}, Case{1529, 3}, Case{1908, 3},
                          Case{2161, 3}, Case{2162, 4}, Case{3828, 6}}) {
        const auto layout = ui::lay_out_toolbar(kTenKits, c.size, kTall, 0);
        assert(layout.multiple == c.multiple);
        assert(layout.button_height == 22 * c.multiple);
    }
    // Fewer kits make a shorter bar, which may grow sooner.
    assert(ui::lay_out_toolbar(kNoKits, 560, kTall, 0).multiple == 2);
    assert(ui::lay_out_toolbar(kTwentyKits, 1200, kTall, 0).multiple == 1);

    // The height counts as well: the multiple nearest height / 440.
    for (const Case& c : {Case{0, 1}, Case{440, 1}, Case{622, 1}, Case{623, 2},
                          Case{880, 2}, Case{1077, 2}, Case{1078, 3},
                          Case{1524, 3}, Case{1525, 4}, Case{1967, 4},
                          Case{1968, 5}, Case{2100, 5}}) {
        assert(ui::lay_out_toolbar(kTenKits, 3828, c.size, 0).multiple ==
               c.multiple);
    }
    // A size the player chose is not limited.
    assert(ui::lay_out_toolbar(kTenKits, 1908, 100, 2).multiple == 2);
    assert(ui::lay_out_toolbar(kTenKits, 500, 100, 2).multiple == 2);
}

void every_width() {
    for (const ui::ToolbarItems items : {kTenKits, kNoKits, kTwentyKits}) {
        for (const int asked : {0, 1, 2, 3}) {
            for (int width = 1; width <= 4000; ++width) {
                const auto layout =
                    ui::lay_out_toolbar(items, width, kTall, asked);
                const int k = layout.multiple;
                assert(asked == 0 ? k >= 1 : k == asked);
                assert(layout.button_height == 22 * k);
                assert(layout.button_width >= 18 * k + 4 &&
                       layout.button_width <= 23 * k);
                assert(layout.separator_width >= 3 * k &&
                       layout.separator_width <= 10 * k);
                assert(layout.box_width >= 85 * k &&
                       layout.box_width <= 150 * k);
                assert(layout.box_width % k == 0);

                const int used = total(layout, items);
                const int compact =
                    items.buttons * (18 * k + 4) + items.separators * 3 * k + 85 * k;
                const int natural =
                    items.buttons * 23 * k + items.separators * 10 * k + 150 * k;
                if (width <= compact) {
                    assert(used == compact);  // cut off, as narrow as it gets
                } else if (width >= natural) {
                    assert(used == natural);  // empty room to the right
                } else {
                    // Fits, and ends at the window's edge but for rounding.
                    assert(used <= width);
                    assert(width - used < k ||
                           layout.box_width == 150 * k);
                }
            }
        }
    }
    // The double bar of a 952 pixel window.
    const auto layout = ui::lay_out_toolbar(kTenKits, 940, 694, 0);
    assert(layout.multiple == 2);
    assert(layout.button_width == 40);
    assert(total(layout, kTenKits) == 940);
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

// Multiples with the most padding, and with less.
constexpr struct {
    int multiple;
    int padding;
} kSizes[] = {{1, 5}, {2, 10}, {3, 15}, {5, 25}, {1, 2}, {2, 2}, {3, 2},
              {1, 0}, {2, 5},  {3, 7}};

void enabled_picture() {
    const auto picture = sample_picture();
    for (const auto [k, padding] : kSizes) {
        const auto cell =
            ui::toolbar_button_picture(picture, kColours, k, padding, false);
        assert(cell.width == 18 * k);
        assert(cell.height == 22 * k - padding);
        // Wherever its rectangle starts, the picture is 3 pixels below the
        // top of an original button, and as near to that as half pixels
        // allow in a larger one.
        const int top = 7 * k / 2 - padding / 2;
        assert(top >= k && top + 16 * k <= cell.height);
        assert(cell.pixels.size() ==
               static_cast<std::size_t>(cell.width * cell.height));
        int found = 0;
        for (int y = 0; y < cell.height; ++y) {
            for (int x = 0; x < cell.width; ++x) {
                const std::uint32_t colour =
                    cell.pixels[static_cast<std::size_t>(y * cell.width + x)];
                // The whole square of k x k pixels has its pixel's colour.
                const int px = x < k ? -1 : (x - k) / k;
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
    for (const auto [k, padding] : kSizes) {
        const auto cell =
            ui::toolbar_button_picture(picture, kColours, k, padding, true);
        assert(cell.width == 18 * k);
        assert(cell.height == 22 * k - padding);
        const int top = 7 * k / 2 - padding / 2;
        const int width = cell.width;
        const int step = k;
        const auto at = [&](int x, int y) {
            return cell.pixels[static_cast<std::size_t>(
                (top + y * step) * width + (x + 1) * step)];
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
    const auto cell = ui::toolbar_button_picture(line, kColours, 1, 5, true);
    assert(cell.pixels[1 * 18 + 1] == 0x909090);
    assert(cell.pixels[2 * 18 + 2] == 0x909090);
    assert(cell.pixels[3 * 18 + 3] == 0xfefefe);
}

void small_picture() {
    // A bitmap smaller than a button's picture is drawn as far as it goes.
    ui::ToolbarPicture picture;
    picture.width = 2;
    picture.height = 1;
    picture.pixels = {0xff0000, 0x0000ff};
    const auto cell =
        ui::toolbar_button_picture(picture, kColours, 2, 10, false);
    std::set<std::uint32_t> colours(cell.pixels.begin(), cell.pixels.end());
    assert((colours == std::set<std::uint32_t>{0xf0f0f0, 0xff0000, 0x0000ff}));
}

} // namespace

int main() {
    original_layout();
    window_multiples();
    every_width();
    enabled_picture();
    disabled_picture();
    small_picture();
    std::puts("c1_toolbar_layout_test: ok");
    return 0;
}
