#include "toolbar_layout.hpp"

#include <algorithm>
#include <cstddef>

namespace creatures1::ui {
namespace {

constexpr std::uint32_t kBlack = 0x000000;
constexpr std::uint32_t kGrey = 0x808080;
constexpr std::uint32_t kLightGrey = 0xdfdfdf;
constexpr std::uint32_t kSilver = 0xc0c0c0;
constexpr std::uint32_t kWhite = 0xffffff;

// The thickness of a button's raised edges, which the common controls draw
// the same at any size.
constexpr int kButtonEdge = 2;

// What the title bar and the menu left of the height of a 640 x 480 screen,
// which the original's bar was made for.
constexpr int kOriginalHeight = 440;

ToolbarLayout natural_layout(int multiple) {
    const ToolbarLayout original;
    return {multiple, original.button_width * multiple,
            original.button_height * multiple,
            original.separator_width * multiple,
            original.box_width * multiple};
}

// As narrow as the bar gets: the pictures keep one picture pixel on each
// side, a separator's line one on each side of it, and the box still shows
// two short words, such as "push food".
ToolbarLayout compact_layout(int multiple) {
    ToolbarLayout layout = natural_layout(multiple);
    layout.button_width =
        (kToolbarPictureWidth + 2) * multiple + 2 * kButtonEdge;
    layout.separator_width = 3 * multiple;
    layout.box_width = 95 * multiple;
    return layout;
}

int total_width(const ToolbarLayout& layout, ToolbarItems items) {
    return layout.box_width + items.buttons * layout.button_width +
           items.separators * layout.separator_width;
}

int multiple_for_window(ToolbarItems items, int width, int height) {
    // k is nearer to size / original than k - 1 is, once that passes their
    // geometric mean.
    const auto nearer = [](std::int64_t k, std::int64_t size,
                           std::int64_t original) {
        return original * original * k * (k - 1) <= size * size;
    };
    const int natural = total_width(natural_layout(1), items);
    int multiple = 1;
    for (int k = 2; total_width(compact_layout(k), items) <= width &&
                    nearer(k, width, natural) &&
                    nearer(k, height, kOriginalHeight);
         ++k) {
        multiple = k;
    }
    return multiple;
}

std::uint32_t system_colour(std::uint32_t pixel, const ToolbarColours& colours) {
    switch (pixel) {
    case kBlack: return colours.text;
    case kGrey: return colours.shadow;
    case kLightGrey: return colours.light;
    case kSilver: return colours.face;
    case kWhite: return colours.highlight;
    default: return pixel;
    }
}

} // namespace

bool operator==(const ToolbarLayout& a, const ToolbarLayout& b) {
    return a.multiple == b.multiple && a.button_width == b.button_width &&
           a.button_height == b.button_height &&
           a.separator_width == b.separator_width &&
           a.box_width == b.box_width;
}

ToolbarLayout lay_out_toolbar(ToolbarItems items, int width, int height,
                              int multiple) {
    if (multiple <= 0) {
        multiple = multiple_for_window(items, width, height);
    }
    const ToolbarLayout natural = natural_layout(multiple);
    const ToolbarLayout compact = compact_layout(multiple);
    const int range = total_width(natural, items) - total_width(compact, items);
    const int spare = width - total_width(compact, items);
    if (spare >= range) {
        return natural;
    }
    if (spare <= 0) {
        return compact;
    }
    const auto share = [&](int from, int to) {
        return from + static_cast<int>(static_cast<std::int64_t>(to - from) *
                                       spare / range);
    };
    ToolbarLayout layout = compact;
    layout.button_width = share(compact.button_width, natural.button_width);
    layout.separator_width =
        share(compact.separator_width, natural.separator_width);
    // The box takes what the rounding left, so that the last button ends at
    // the window's edge.
    layout.box_width = 0;
    const int box = width - total_width(layout, items);
    layout.box_width =
        (std::min)(box / multiple * multiple, natural.box_width);
    return layout;
}

ToolbarPicture toolbar_button_picture(const ToolbarPicture& picture,
                                      const ToolbarColours& colours,
                                      int multiple, int padding,
                                      bool disabled) {
    const int button_height = natural_layout(multiple).button_height;
    const int top =
        (button_height - kToolbarPictureHeight * multiple) / 2 - padding / 2;
    ToolbarPicture result;
    result.width = (kToolbarPictureWidth + 2) * multiple;
    result.height = button_height - padding;
    result.pixels.assign(static_cast<std::size_t>(result.width) *
                             static_cast<std::size_t>(result.height),
                         colours.face);

    const auto draw = [&](int x, int y, std::uint32_t colour) {
        for (int row = 0; row < multiple; ++row) {
            const auto first =
                result.pixels.begin() +
                static_cast<std::ptrdiff_t>(top + y * multiple + row) *
                    result.width +
                (x + 1) * multiple;
            std::fill(first, first + multiple, colour);
        }
    };

    const int width = (std::min)(picture.width, kToolbarPictureWidth);
    const int height = (std::min)(picture.height, kToolbarPictureHeight);
    const auto pixel = [&](int x, int y) {
        return picture.pixels[static_cast<std::size_t>(y) *
                                  static_cast<std::size_t>(picture.width) +
                              static_cast<std::size_t>(x)];
    };
    if (!disabled) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                draw(x, y, system_colour(pixel(x, y), colours));
            }
        }
        return result;
    }
    // The common controls' own look for a disabled button: everything but
    // the picture's silver and white in the shadow colour, with a highlight
    // one pixel further right and down.  Theirs is one screen pixel at any
    // size; this one grows with the picture.
    for (const int offset : {1, 0}) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (pixel(x, y) != kSilver && pixel(x, y) != kWhite) {
                    draw(x + offset, y + offset,
                         offset != 0 ? colours.highlight : colours.shadow);
                }
            }
        }
    }
    return result;
}

} // namespace creatures1::ui
