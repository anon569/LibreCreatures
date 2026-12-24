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

// The least the parts give way to, in picture pixels: a box that shows two
// short words, such as "push food", or in the end one; and a separator's
// line with one pixel on each side of it.
constexpr int kTwoWordBox = 95;
constexpr int kOneWordBox = 60;
constexpr int kNarrowSeparator = 3;

// The picture with one picture pixel on each side of it, inside the raised
// edges.
int narrow_button(int multiple) {
    const int edges = (2 * kButtonEdge + multiple - 1) / multiple;
    return kToolbarPictureWidth + 2 + edges;
}

int total_width(const ToolbarLayout& layout, ToolbarItems items) {
    return layout.box_width + items.buttons * layout.button_width +
           items.separators * layout.separator_width;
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

ToolbarLayout lay_out_toolbar(ToolbarItems items, int width, int multiple) {
    // In picture pixels up to the last step.
    ToolbarLayout layout;
    int missing = total_width(layout, items) - width / multiple;
    const auto narrow = [&](int& size, int least, int count) {
        if (missing > 0 && count > 0) {
            const int each =
                (std::min)((missing + count - 1) / count, size - least);
            size -= each;
            missing -= each * count;
        }
    };
    narrow(layout.box_width, kTwoWordBox, 1);
    narrow(layout.separator_width, kNarrowSeparator, items.separators);
    narrow(layout.button_width, narrow_button(multiple), items.buttons);
    narrow(layout.box_width, kOneWordBox, 1);
    return {multiple, layout.button_width * multiple,
            layout.button_height * multiple,
            layout.separator_width * multiple, layout.box_width * multiple};
}

ToolbarPicture toolbar_button_picture(const ToolbarPicture& picture,
                                      const ToolbarColours& colours,
                                      const ToolbarLayout& layout,
                                      int padding, bool disabled) {
    const int multiple = layout.multiple;
    // The free picture pixels left of the picture and above it, less what
    // lies outside the rectangle.
    const int left = (layout.button_width / multiple - kToolbarPictureWidth) /
                         2 * multiple -
                     kButtonEdge;
    const int top =
        (layout.button_height / multiple - kToolbarPictureHeight) / 2 *
            multiple -
        padding / 2;
    ToolbarPicture result;
    result.width =
        layout.button_width - 2 * kButtonEdge - (disabled ? 0 : 1);
    result.height = layout.button_height - padding;
    result.pixels.assign(static_cast<std::size_t>(result.width) *
                             static_cast<std::size_t>(result.height),
                         colours.face);

    const auto draw = [&](int x, int y, std::uint32_t colour) {
        for (int row = 0; row < multiple; ++row) {
            const auto first =
                result.pixels.begin() +
                static_cast<std::ptrdiff_t>(top + y * multiple + row) *
                    result.width +
                left + x * multiple;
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
