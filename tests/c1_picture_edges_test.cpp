// The edges that are drawn beside creatures' pictures that were cut off
// (original-bugs.md row 122): how a picture is drawn with one (display/image),
// where it comes from (creatures/part_pictures), how a creature gets it
// (creatures/skeleton) and what is drawn again when the creature moves.  And
// the pictures that get single pixels out of other ones: an upper arm with some
// of the sheet at its outline, heads with holes in the eyes, a thigh with gaps
// in its outline, a forearm with a patch in another colour, heads with what is
// left of the open eyes on the lids, one with the face of a younger norn and
// heads with another colour in the eyes (rows 120 and 123 to 128).
//
//   c1_picture_edges_test [<game folder>]
//
// Without an argument it needs no game files: the pictures are made up, some
// of them with the hash of a shipped one.  With a game folder it checks which
// of the shipped pictures get an edge and that it goes on with the drawing,
// and which get single pixels and that these belong there.
#include "common/compat.hpp"
#include "creatures/genome.hpp"
#include "creatures/part_pictures.hpp"
#include "creatures/skeleton.hpp"
#include "display/gallery.hpp"
#include "display/image.hpp"
#include "display/palette.hpp"
#include "display/rendering.hpp"
#include "display/sprite_cache.hpp"
#include "world/geometry.hpp"
#include "world/runtime.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace creatures1;
using namespace creatures1::creatures;
using display::ImageEdge;
using Side = display::ImageEdge::Side;
using Pixels = std::vector<std::uint8_t>;

namespace {

// A head's pictures with the eyes shut come after as many with them open.
constexpr std::size_t kEyesShut = 13;

// The rows of original-bugs.md that give a picture single pixels.
const std::vector<int> kPatchRows{120, 123, 124, 125, 126, 127, 128};

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what.c_str());
        std::exit(1);
    }
}

struct Drawing {
    int width = 0;
    int height = 0;
    Pixels pixels;
};

bool operator==(const ImageEdge& one, const ImageEdge& other) {
    return one.side == other.side && one.pixels == other.pixels;
}

std::string upper_case(std::string_view text) {
    std::string upper(text);
    for (char& c : upper) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return upper;
}

// A sprite file: the number of pictures, eight bytes for each, the pixels.
std::string sprite_file(const std::vector<Drawing>& drawings) {
    std::string head;
    std::string pixels;
    const auto add = [&head](std::size_t value, int bytes) {
        for (; bytes > 0; --bytes, value >>= 8) {
            head += static_cast<char>(value & 0xff);
        }
    };
    add(drawings.size(), 2);
    for (const Drawing& drawing : drawings) {
        add(2 + 8 * drawings.size() + pixels.size(), 4);
        add(static_cast<std::size_t>(drawing.width), 2);
        add(static_cast<std::size_t>(drawing.height), 2);
        pixels.append(drawing.pixels.begin(), drawing.pixels.end());
    }
    return head + pixels;
}

std::vector<Drawing> drawings_of(const std::string& file) {
    const auto number = [&file](std::size_t at, int bytes) {
        std::size_t value = 0;
        while (bytes-- > 0) {
            value = value << 8 |
                    static_cast<std::uint8_t>(
                        file.at(at + static_cast<std::size_t>(bytes)));
        }
        return value;
    };
    std::vector<Drawing> drawings(number(0, 2));
    for (std::size_t index = 0; index < drawings.size(); ++index) {
        const std::size_t record = 2 + index * 8;
        Drawing& drawing = drawings[index];
        drawing.width = static_cast<int>(number(record + 4, 2));
        drawing.height = static_cast<int>(number(record + 6, 2));
        const std::string pixels = file.substr(
            number(record, 4), static_cast<std::size_t>(drawing.width) *
                                   static_cast<std::size_t>(drawing.height));
        drawing.pixels.assign(pixels.begin(), pixels.end());
    }
    return drawings;
}

// The game's folders in memory: Own\ is the world's, Images\ and Body\ are the
// game's.
class Disk final : public display::BinaryResourceFileSystem,
                   public display::SpriteIndexOutputFileSystem,
                   public display::GalleryHost,
                   public BodyResourceHost {
public:
    std::map<std::string, std::string> files;

    std::unique_ptr<display::BinaryResourceFile> open_for_read(
        std::string_view path) override {
        class File final : public display::BinaryResourceFile {
        public:
            explicit File(const std::string& bytes) : bytes_(bytes) {}
            bool seek_from_beginning(std::uint32_t offset) override {
                at_ = offset;
                return at_ <= bytes_.size();
            }
            bool read_exact(std::uint8_t* out, std::size_t count) override {
                if (count > bytes_.size() - at_) {
                    return false;
                }
                std::copy_n(bytes_.begin() + static_cast<std::ptrdiff_t>(at_),
                            count, out);
                at_ += count;
                return true;
            }

        private:
            std::string bytes_;
            std::size_t at_ = 0;
        };
        const auto file = files.find(upper_case(path));
        return file == files.end() ? nullptr
                                   : std::make_unique<File>(file->second);
    }
    std::unique_ptr<display::SpriteIndexOutputFile> open_for_create(
        std::string_view path) override {
        class File final : public display::SpriteIndexOutputFile {
        public:
            explicit File(std::string& bytes) : bytes_(bytes) {
                bytes_.clear();
            }
            void write(const std::uint8_t* bytes, std::size_t count) override {
                bytes_.resize(std::max(bytes_.size(), at_ + count));
                std::copy_n(bytes, count,
                            bytes_.begin() + static_cast<std::ptrdiff_t>(at_));
                at_ += count;
            }
            bool seek_from_beginning() override {
                at_ = 0;
                return true;
            }
            void close() override {}

        private:
            std::string& bytes_;
            std::size_t at_ = 0;
        };
        return std::make_unique<File>(files[upper_case(path)]);
    }
    std::string sprite_metadata_path(
        std::string_view directory,
        display::SpriteFileId file_id) const override {
        return std::string(directory) + display::sprite_file_name(file_id);
    }
    bool regular_file_exists(std::string_view path) const override {
        return files.count(upper_case(path)) != 0;
    }
    std::vector<display::GalleryImageMetadata> read_image_metadata(
        std::string_view path, std::size_t offset,
        std::size_t count) override {
        std::vector<display::GalleryImageMetadata> records;
        const std::string& file = files.at(upper_case(path));
        const auto byte = [&file](std::size_t at) {
            return static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(file.at(at)));
        };
        for (; count > 0; --count, offset += 8) {
            records.push_back(
                {byte(offset) | byte(offset + 1) << 8 | byte(offset + 2) << 16,
                 static_cast<std::uint16_t>(byte(offset + 4) |
                                            byte(offset + 5) << 8),
                 static_cast<std::uint16_t>(byte(offset + 6) |
                                            byte(offset + 7) << 8)});
        }
        return records;
    }
    std::string resource_directory(int index) const override {
        return index == 13 ? "Own\\" : index == 4 ? "Images\\" : "Body\\";
    }
    std::string body_data_directory() const override { return "Body\\"; }
    bool read_text_file(std::string_view path,
                        std::string& text) const override {
        const auto file = files.find(upper_case(path));
        if (file == files.end()) {
            return false;
        }
        text = file->second;
        return true;
    }
};

// What an image writes into a saved world, or reads from it.
class Record final : public display::ImageArchive {
public:
    std::vector<std::int64_t> values;
    std::size_t next = 0;
    bool loading = false;

    bool is_loading() const override { return loading; }
    display::Gallery* read_gallery() override { return nullptr; }
    void write_gallery(display::Gallery*) override {}
    std::uint8_t read_byte() override {
        return static_cast<std::uint8_t>(values.at(next++));
    }
    std::int32_t read_int32() override {
        return static_cast<std::int32_t>(values.at(next++));
    }
    std::uint32_t read_uint32() override {
        return static_cast<std::uint32_t>(values.at(next++));
    }
    void write_byte(std::uint8_t value) override { values.push_back(value); }
    void write_int32(std::int32_t value) override { values.push_back(value); }
    void write_uint32(std::uint32_t value) override { values.push_back(value); }
};

struct PictureStore {
    Disk disk;
    display::PixelCacheState cache;
    display::SpriteFileCache open_files;
    display::SpriteFileSearchPaths paths{"Own\\", "Images\\"};
    world::WorldRuntime runtime;

    void draw(display::Image& image, std::uint8_t* out, int x, int y,
              const world::WorldRect& clip, const world::WorldRect& view,
              bool opaque = false) {
        image.blit_to_dib(out, x, y, clip, view, opaque, cache, open_files,
                          paths, disk);
    }
};

constexpr display::SpriteFileId kTestFile = 0x54534554;  // TEST.spr

void check_picture_with_edge() {
    PictureStore store;
    const Drawing drawing{3, 2, {1, 2, 3, 4, 0, 6}};
    store.disk.files["IMAGES\\TEST.SPR"] = sprite_file({drawing});
    display::Gallery* const gallery = display::acquire_gallery(
        kTestFile, 0, 1, false, "Own\\", "Images\\", store.disk,
        store.runtime);
    display::Image& image = gallery->images[0];

    // An edge has to fit the picture.
    std::uint64_t serial = image.content_serial();
    image.set_edge({Side::left, {1, 2, 3}});
    image.set_edge({Side::right, {1}});
    image.set_edge({Side::bottom, {1, 2}});
    image.set_edge({});
    check(image.edge() == nullptr && image.content_serial() == serial,
          "without an edge nothing changes");

    struct Case {
        ImageEdge edge;
        int left;
        Drawing with_edge;
    };
    const std::vector<Case> cases{
        {{}, 0, drawing},
        {{Side::left, {9, 0}}, -1, {4, 2, {9, 1, 2, 3, 0, 4, 0, 6}}},
        {{Side::right, {0, 9}}, 0, {4, 2, {1, 2, 3, 0, 4, 0, 6, 9}}},
        {{Side::bottom, {7, 0, 8}}, 0, {3, 3, {1, 2, 3, 4, 0, 6, 7, 0, 8}}},
    };
    Record saved;
    for (const auto& [edge, left, whole] : cases) {
        serial = image.content_serial();
        saved.values.clear();
        image.serialize(saved);
        image.set_edge(edge);
        check((image.edge() != nullptr) == !edge.pixels.empty() &&
                  (edge.pixels.empty() || *image.edge() == edge),
              "the picture has the edge");
        check((image.content_serial() != serial) == !edge.pixels.empty(),
              "a texture of the picture is made again");
        check(image.width() == 3 && image.height() == 2,
              "the picture's own size stays");
        check(image.drawn_left() == left &&
                  image.drawn_width() == whole.width &&
                  image.drawn_height() == whole.height,
              "the size with the edge");
        Pixels joined{99};
        image.copy_with_edge(drawing.pixels.data(), joined);
        check(joined == whole.pixels, "the picture and the edge in one piece");
        Record record;
        image.serialize(record);
        check(record.values == saved.values,
              "a saved world does not have the edge");

        // Each pixel by itself: the area that is drawn can hold a part of the
        // edge and nothing of the picture.  Also over the world's edge.
        for (const int x : {104, 0, world::kWorldWidth - 3}) {
            const int view_left = x == 104 ? 100 : world::kWorldWidth - 8;
            const world::WorldRect view{view_left, 50, view_left + 16, 58};
            const auto expected_at = [&](int column, int row) {
                int from = view.min_x + column - x - left;
                if (from >= world::kWorldWidth) {
                    from -= world::kWorldWidth;
                }
                const int y = view.min_y + row - 53;
                const bool inside = from >= 0 && from < whole.width && y >= 0 &&
                                    y < whole.height;
                const std::uint8_t pixel =
                    inside ? whole.pixels[static_cast<std::size_t>(
                                 y * whole.width + from)]
                           : std::uint8_t{0};
                return pixel != 0 ? pixel : std::uint8_t{50};
            };
            Pixels all(16 * 8, 50);
            store.draw(image, all.data(), x, 53, view, view);
            for (int row = 0; row < 8; ++row) {
                for (int column = 0; column < 16; ++column) {
                    Pixels one(16 * 8, 50);
                    world::WorldRect clip{view.min_x + column, view.min_y + row,
                                          view.min_x + column + 1,
                                          view.min_y + row + 1};
                    store.draw(image, one.data(), x, 53, clip, view);
                    if (clip.min_x >= world::kWorldWidth) {
                        clip.min_x -= world::kWorldWidth;
                        clip.max_x -= world::kWorldWidth;
                        store.draw(image, one.data(), x, 53, clip, view);
                    }
                    Pixels expected(16 * 8, 50);
                    const std::size_t at =
                        static_cast<std::size_t>(row * 16 + column);
                    expected[at] = expected_at(column, row);
                    check(one == expected, "one pixel is drawn by itself");
                    check(all[at] == expected[at],
                          "the picture is drawn with its edge");
                }
            }
        }
    }

    // It goes with the picture it was made for.
    image.set_edge(cases[1].edge);
    saved.loading = true;
    image.serialize(saved);
    check(image.edge() == nullptr, "a picture that is loaded has none");
    image.set_edge(cases[1].edge);
    image.configure(gallery, 3, 2, 10);
    check(image.edge() == nullptr, "nor has another picture");
    image.set_edge(cases[1].edge);
    image.set_edge({});
    check(image.edge() == nullptr, "it can be taken away");

    // A picture whose file is gone is not drawn, nor is its edge.
    image.set_edge(cases[1].edge);
    store.disk.files.clear();
    store.open_files.clear();
    Pixels nothing(16 * 8, 50);
    store.draw(image, nothing.data(), 104, 53, {100, 50, 116, 58},
               {100, 50, 116, 58});
    check(nothing == Pixels(16 * 8, 50), "no edge without its picture");
}

// A gallery that nothing uses any more is kept for the next that wants the
// same file, unless one of its pictures has an edge.
void check_kept_galleries() {
    for (const bool with_edge : {false, true}) {
        PictureStore store;
        store.disk.files["IMAGES\\TEST.SPR"] =
            sprite_file({{1, 1, {5}}, {1, 1, {6}}});
        display::Gallery* const gallery = display::acquire_gallery(
            kTestFile, 0, 2, false, "Own\\", "Images\\", store.disk,
            store.runtime);
        if (with_edge) {
            gallery->images[1].set_edge({Side::left, {9}});
        }
        store.runtime.release_gallery(*gallery);
        check((store.runtime.revive_gallery(kTestFile, 0, 2) == nullptr) ==
                  with_edge,
              "a gallery with an edge is not kept");
    }
}

// The hash that the table of the cut pictures goes by.
std::uint32_t hash_of(const Drawing& drawing) {
    std::uint32_t hash = 0x811c9dc5;
    const auto add = [&hash](std::uint32_t value) {
        hash = (hash ^ value) * 0x01000193;
    };
    add(static_cast<std::uint32_t>(drawing.width));
    add(static_cast<std::uint32_t>(drawing.height));
    for (const std::uint8_t pixel : drawing.pixels) {
        add(pixel);
    }
    return hash;
}

void check_missing_edge() {
    // What a picture of 3 x 2 lacks if this is the whole one.
    const auto edge = [](const Drawing& whole, int x, int y,
                         bool mirrored = false) {
        const CutPicture cut{0,
                             hash_of(whole),
                             0,
                             mirrored,
                             static_cast<std::int8_t>(x),
                             static_cast<std::int8_t>(y)};
        return missing_edge(cut, 3, 2, whole.pixels.data(), whole.width,
                            whole.height);
    };
    const Drawing left{5, 3, {0, 8, 1, 1, 1, 0, 9, 1, 0, 1, 0, 0, 0, 0, 0}};
    check(edge(left, 2, 0) == ImageEdge{Side::left, {8, 9}}, "on the left");
    const Drawing equal{3, 2, {1, 1, 1, 1, 1, 1}};
    check(edge(equal, 0, 0).pixels.empty(), "nothing is missing");
    const Drawing turned{5, 3, {0, 1, 1, 1, 8, 0, 1, 0, 1, 9, 0, 0, 0, 0, 0}};
    check(edge(turned, 1, 0) == ImageEdge{Side::right, {8, 9}},
          "on the right");
    check(edge(turned, 1, 0, true) == ImageEdge{Side::left, {8, 9}},
          "on the left of a picture that faces the other way");
    const Drawing low{3, 4, {1, 1, 1, 1, 1, 1, 0, 7, 6, 0, 0, 0}};
    check(edge(low, 0, 0) == ImageEdge{Side::bottom, {0, 7, 6}}, "below");
    check(edge(low, 0, 0, true) == ImageEdge{Side::bottom, {6, 7, 0}},
          "below, facing the other way");

    // One column or row is all that a picture can lack.
    check(edge(left, 3, 0).pixels.empty(), "two columns on the left");
    check(edge(turned, 0, 0).pixels.empty(), "two columns on the right");
    check(edge(low, 0, -1).pixels.empty(), "two rows below");
    check(edge(low, 0, 1).pixels.empty(), "one row above");
    const Drawing corner{4, 3, {0, 1, 1, 1, 0, 1, 1, 1, 9, 0, 0, 0}};
    check(edge(corner, 1, 0).pixels.empty(), "a corner");
    const Drawing sides{5, 2, {8, 1, 1, 1, 0, 0, 1, 1, 1, 8}};
    check(edge(sides, 1, 0).pixels.empty(), "two sides");

    // Another picture than it should be.
    CutPicture cut{0, hash_of(left), 0, false, 2, 0};
    Drawing other = left;
    other.pixels[2] = 2;
    check(missing_edge(cut, 3, 2, other.pixels.data(), 5, 3).pixels.empty(),
          "a changed picture shows nothing");
    check(missing_edge(cut, 3, 2, left.pixels.data(), 3, 5).pixels.empty(),
          "nor does one of another size");
    check(missing_edge(cut, 3, 2, nullptr, 5, 3).pixels.empty() &&
              missing_edge(cut, 0, 0, left.pixels.data(), 5, 3).pixels.empty(),
          "nothing to look at");
    check(find_cut_picture(nullptr, 5, 3) == nullptr &&
              find_cut_picture(left.pixels.data(), 0, 0) == nullptr &&
              find_cut_picture(left.pixels.data(), 5, 3) == nullptr,
          "a picture that is not cut off");
}

void check_edge_pieces() {
    const auto add = [](ImageEdge& edge, const EdgePiece& piece, int height,
                        const Drawing& source) {
        return add_edge_piece(edge, piece, height, source.pixels.data(),
                              source.width, source.height);
    };
    // The column of a picture that is five pixels high, out of two others.
    const Drawing first{3, 4, {0, 1, 1, 8, 1, 1, 9, 1, 1, 1, 1, 1}};
    const Drawing second{2, 2, {1, 7, 1, 6}};
    const EdgePiece upper{0, hash_of(first), 0, 0, {{1, 0, 1, 2}}};
    const EdgePiece lower{
        0, hash_of(second), 0, 0, {{4, 1, 0, 1}, {0, 1, 1, 1}}};
    ImageEdge edge;
    check(add(edge, upper, 5, first) &&
              edge == ImageEdge{Side::left, {0, 8, 9, 0, 0}},
          "a piece of the column");
    check(add(edge, lower, 5, second) &&
              edge == ImageEdge{Side::left, {6, 8, 9, 0, 7}},
          "and the next one");

    // Another picture than it should be, or one of another size.
    ImageEdge none;
    Drawing other = first;
    other.pixels[1] = 2;
    check(!add(none, upper, 5, other) &&
              !add(none, upper, 5, {4, 3, first.pixels}) &&
              !add_edge_piece(none, upper, 5, nullptr, 3, 4) &&
              !add_edge_piece(none, upper, 5, first.pixels.data(), 0, 0) &&
              !add(none, upper, 0, first),
          "a changed picture has no piece");
    // A run that ends below the picture or beside the other one.
    check(add(none, upper, 3, first) && !add(none, upper, 2, first),
          "a piece reaches no further than the picture");
    for (const EdgeRun& run :
         {EdgeRun{0, 0, 3, 2}, EdgeRun{0, 3, 0, 1}, EdgeRun{0, 0, 4, 1}}) {
        check(!add(none, {0, hash_of(first), 0, 0, {run}}, 5, first),
              "nor than the other one");
    }
    check(find_edge_pieces(nullptr, 3, 4).empty() &&
              find_edge_pieces(first.pixels.data(), 0, 0).empty() &&
              find_edge_pieces(first.pixels.data(), 3, 4).empty(),
          "a picture that needs none");
}

// The number that stands for a sprite file of this name, without its ending.
display::SpriteFileId file_id(const std::string& name) {
    display::SpriteFileId id = 0;
    for (std::size_t index = 0; index < 4; ++index) {
        id |= static_cast<display::SpriteFileId>(name.at(index))
              << (8 * index);
    }
    return id;
}

// A drawing with the pixels that it gets.
Drawing with_patch(Drawing drawing, const std::vector<PatchPixel>& patch) {
    for (const PatchPixel& pixel : patch) {
        drawing.pixels.at(pixel.at) = pixel.colour;
    }
    return drawing;
}

void check_picture_patch() {
    // What a picture of 3 x 2 gets out of another one that lies there.
    const auto patch = [](const Pixels& pixels, const Drawing& source, int x,
                          int y) {
        return picture_patch({123, 0, hash_of(source), 0, 0,
                              static_cast<std::int8_t>(x),
                              static_cast<std::int8_t>(y)},
                             pixels.data(), 3, 2, source.pixels.data(),
                             source.width, source.height);
    };
    const Drawing holes{3, 2, {1, 0, 2, 3, 0, 4}};
    const Pixels& before = holes.pixels;
    const Drawing eyes{5, 3, {9, 9, 9, 9, 9, 9, 7, 81, 5, 9, 9, 7, 86, 5, 9}};
    check(with_patch(holes, patch(before, eyes, 1, 1)).pixels ==
              Pixels{1, 81, 2, 3, 86, 4},
          "the holes get the two greens and nothing else");

    check(patch(before, eyes, 0, 1).empty() &&
              patch(before, eyes, 2, 1).empty(),
          "a green where the picture is drawn");
    check(patch(before, eyes, 1, 2).empty() &&
              patch(before, eyes, 1, 0).empty(),
          "a green above or below the picture");
    // Where the row before or the next one goes on with a hole.
    const Pixels open{0, 1, 0, 0, 2, 0};
    const Drawing green{1, 1, {81}};
    check(patch(open, green, 1, -1).empty() &&
              patch(open, green, -3, 0).empty(),
          "a green beside the picture");
    check(patch(before, {3, 2, {7, 7, 7, 7, 7, 7}}, 0, 0).empty(),
          "no green at all");

    // The pixels that are listed, whatever is there.
    const auto listed = [&](int x, int y, const PixelRun& run,
                            bool mirrored = false) {
        return picture_patch({124, 0, hash_of(eyes), 0, 0,
                              static_cast<std::int8_t>(x),
                              static_cast<std::int8_t>(y),
                              {{0, 1, 1}, run}, 0, mirrored},
                             before.data(), 3, 2, eyes.pixels.data(), 5, 3);
    };
    check(with_patch(holes, listed(1, 1, {0, 0, 3})).pixels ==
              Pixels{7, 81, 5, 7, 0, 4},
          "the pixels that are listed and nothing else");
    check(with_patch(holes, listed(2, 0, {2, 1, 1})).pixels ==
              Pixels{1, 0, 2, 81, 0, 9},
          "out of the place where the picture lies");
    check(listed(0, 0, {2, 0, 2}).empty() && listed(0, 0, {1, 2, 1}).empty(),
          "a place beside the picture");
    check(listed(3, 0, {2, 0, 1}).empty() && listed(-1, 0, {1, 0, 1}).empty() &&
              listed(0, 2, {0, 0, 1}).empty() &&
              listed(0, -2, {0, 0, 1}).empty(),
          "a place beside the other one");
    check(with_patch(holes, listed(1, 1, {0, 0, 3}, true)).pixels ==
              Pixels{5, 81, 7, 5, 0, 4},
          "out of one that faces the other way");
    check(with_patch(holes, listed(2, 0, {2, 1, 1}, true)).pixels ==
              Pixels{1, 0, 2, 81, 0, 9},
          "where the picture lies on it once it is turned");
    check(listed(3, 0, {2, 0, 1}, true).empty() &&
              listed(-1, 0, {1, 0, 1}, true).empty(),
          "a place beside that one");

    // Another picture than it should be.
    const PatchedPicture patched{123, 0, hash_of(eyes), 0, 0, 1, 1};
    Drawing changed = eyes;
    changed.pixels[0] = 8;
    check(picture_patch(patched, before.data(), 3, 2, changed.pixels.data(), 5,
                        3)
                  .empty() &&
              picture_patch(patched, before.data(), 3, 2, eyes.pixels.data(), 3,
                            5)
                  .empty() &&
              picture_patch(patched, before.data(), 3, 2, nullptr, 0, 0)
                  .empty() &&
              picture_patch(patched, nullptr, 3, 2, eyes.pixels.data(), 5, 3)
                  .empty(),
          "another picture than it should be fills nothing");
    check(find_patched_pictures(kPatchRows, 0, nullptr, 5, 3).empty() &&
              find_patched_pictures(kPatchRows, 0, eyes.pixels.data(), 0, 0)
                  .empty() &&
              find_patched_pictures(kPatchRows, 0, eyes.pixels.data(), 5, 3)
                  .empty(),
          "a picture without holes");
}

// Pictures that are cut off and the ones that show what they lack, as they are
// in the files.  Five pixels of a row give each the hash of a shipped picture:
// A015.spr 17 and 0, B015.spr 4 and 0, C026.spr 6 and F026.spr 2, F006.spr 6
// and C006.spr 2.  All of them face the other way.
const Drawing kCutHead{6, 5, {
    0, 41, 41, 41, 41, 0,
    41, 41, 41, 41, 41, 41,
    41, 41, 41, 41, 41, 41,
    41, 41, 41, 41, 41, 41,
    41, 1, 147, 222, 52, 132}};
const Drawing kWholeHead{10, 5, {
    0, 0, 41, 41, 41, 41, 0, 0, 0, 0,
    0, 41, 41, 41, 41, 41, 41, 42, 0, 0,
    0, 41, 41, 41, 41, 41, 41, 43, 0, 0,
    0, 41, 41, 41, 41, 41, 41, 0, 0, 0,
    0, 3, 72, 142, 248, 208, 41, 44, 0, 0}};
const Drawing kCutBody{6, 4, {
    51, 51, 51, 51, 51, 51,
    51, 51, 51, 51, 51, 51,
    51, 51, 51, 51, 51, 51,
    51, 9, 2, 221, 247, 73}};
const Drawing kWholeBody{8, 4, {
    52, 51, 51, 51, 51, 51, 51, 0,
    53, 51, 51, 51, 51, 51, 51, 0,
    54, 51, 51, 51, 51, 51, 51, 0,
    0, 1, 30, 32, 36, 201, 51, 0}};
const Drawing kCutLeftThigh{6, 4, {
    61, 61, 61, 61, 61, 61,
    61, 61, 61, 61, 61, 61,
    61, 61, 61, 61, 61, 61,
    61, 1, 13, 142, 247, 202}};
const Drawing kWholeLeftThigh{9, 5, {
    0, 61, 61, 61, 61, 61, 61, 0, 0,
    0, 61, 61, 61, 61, 61, 61, 0, 0,
    0, 61, 61, 61, 61, 61, 61, 0, 0,
    0, 2, 60, 152, 243, 67, 61, 0, 0,
    0, 62, 63, 0, 64, 65, 66, 0, 0}};
const Drawing kCutRightThigh{6, 4, {
    71, 71, 71, 71, 71, 71,
    71, 71, 71, 71, 71, 71,
    71, 71, 71, 71, 71, 71,
    71, 4, 26, 121, 17, 138}};
const Drawing kWholeRightThigh{10, 4, {
    71, 71, 71, 71, 71, 71, 72, 0, 0, 0,
    71, 71, 71, 71, 71, 71, 73, 0, 0, 0,
    71, 71, 71, 71, 71, 71, 74, 0, 0, 0,
    1, 171, 25, 59, 63, 71, 75, 0, 0, 0}};

// A head with holes in its eye and the one that it was made from, with the
// hashes of A003.spr 0 and A022.spr 0.  The latter has a white pixel, which row
// 120 takes out when a norn with that head is built, but it is known with it.
const Drawing kHeadWithHoles{6, 5, {
    0, 91, 91, 91, 91, 0,
    91, 92, 0, 0, 93, 91,
    91, 94, 0, 0, 95, 91,
    91, 96, 0, 97, 98, 91,
    91, 1, 208, 239, 189, 188}};
const Drawing kFilledHead{6, 5, {
    0, 91, 91, 91, 91, 0,
    91, 92, 81, 86, 93, 91,
    91, 94, 86, 81, 95, 91,
    91, 96, 81, 97, 98, 91,
    91, 1, 208, 239, 189, 188}};
const Drawing kHeadWithoutHoles{12, 7, {
    0, 0, 0, 255, 99, 99, 99, 0, 0, 0, 0, 0,
    0, 0, 0, 99, 99, 99, 99, 99, 99, 99, 0, 0,
    0, 99, 99, 99, 99, 91, 91, 91, 91, 99, 99, 0,
    0, 99, 99, 99, 91, 92, 81, 86, 93, 91, 99, 0,
    0, 99, 99, 99, 91, 94, 86, 81, 95, 91, 99, 0,
    0, 99, 99, 99, 91, 96, 81, 97, 98, 91, 0, 0,
    0, 0, 1, 135, 141, 77, 243, 91, 91, 91, 0, 0}};

// A forearm with a patch in one colour and a longer one with other colours
// there, with the hashes of J415.spr 9 and J425.spr 9.
const Drawing kForearmWithPatch{6, 5, {
    120, 120, 120, 120, 120, 120,
    120, 120, 120, 121, 121, 120,
    120, 120, 120, 121, 121, 120,
    120, 120, 120, 121, 121, 120,
    120, 1, 14, 149, 219, 129}};
const Drawing kForearmWithoutPatch{6, 5, {
    120, 120, 120, 120, 120, 120,
    120, 120, 120, 122, 123, 120,
    120, 120, 120, 124, 125, 120,
    120, 120, 120, 126, 127, 120,
    120, 1, 14, 149, 219, 129}};
const Drawing kLongForearm{7, 12, {
    128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 122, 123, 128, 128,
    128, 128, 128, 128, 124, 125, 128,
    128, 128, 128, 128, 126, 127, 128,
    128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128,
    128, 128, 1, 168, 158, 218, 107}};

// The edges of a creature's pictures by part and number.
using Edges = std::map<std::pair<std::size_t, std::size_t>,
                       std::pair<Side, Pixels>>;

constexpr std::uint32_t kMoniker = 0x41414131;  // 1AAA
constexpr std::size_t kPartCount = 12;          // no tail
constexpr std::size_t kLeftThigh = 2;
constexpr std::size_t kRightThigh = 5;
constexpr std::size_t kRightFoot = 7;
constexpr std::size_t kLeftForearm = 9;
constexpr std::size_t kRightUpperArm = 10;

std::string part_file(std::size_t part) {
    return "IMAGES\\" + std::string(1, static_cast<char>('A' + part)) +
           "000.SPR";
}

// What a norn is.  Its head has a file of its own, the other parts have the
// same ones for all.
struct Kind {
    GenomeSex sex = GenomeSex::male;
    GenomeLifeStage stage = GenomeLifeStage::stage_zero;
    std::uint8_t breed = 0;

    std::string head_file() const {
        return {'A', sex == GenomeSex::male ? '0' : '4',
                static_cast<char>('0' + static_cast<int>(stage)),
                static_cast<char>('0' + breed), '.', 'S', 'P', 'R'};
    }
};

// A norn whose body is built from files in memory.  When it stands to the left,
// its head with the eyes shut, its body and both its thighs are cut off.  The
// head reaches farthest to the left, the body to the right and the left thigh
// down.
struct Norn final : SkeletonLifetimeHost,
                    SkeletonRenderPlaneHost,
                    SkeletonWorldHost,
                    objects::ObjectSoundPlaybackHost {
    PictureStore store;
    display::PaletteDtaBuffer palette{};
    std::uint32_t palette_builds = 0;
    Kind kind;
    std::vector<std::vector<Drawing>> parts;
    std::vector<world::WorldRect> redrawn;
    Skeleton skeleton;

    Norn() {
        const std::map<std::size_t, std::string> joints{
            {0, "9 4 0 0 "},
            {1, "1 1 2 3 2 3 1 1 3 1 0 2 "},
            {kLeftThigh, "2 0 3 1 "},
            {kRightThigh, "2 2 3 2 "}};
        for (std::size_t part = 0; part < kPartCount; ++part) {
            const int colour = static_cast<int>(100 + 10 * part);
            const int size = part < 2 ? 7 : 3;
            std::vector<Drawing>& pictures = parts.emplace_back();
            for (int number = 0; number < kBodyPartSpriteFrameCounts[part];
                 ++number) {
                Drawing drawing{size + number % 3, size + number % 2, {}};
                drawing.pixels.assign(
                    static_cast<std::size_t>(drawing.width * drawing.height),
                    static_cast<std::uint8_t>(colour + number % 10));
                drawing.pixels.front() = 0;
                drawing.pixels.back() = 0;
                pictures.push_back(drawing);
            }
            std::string& table =
                store.disk.files["BODY\\" +
                                 std::string(1, static_cast<char>('A' + part)) +
                                 "000.ATT"];
            for (std::size_t view = 0; view < kAttachmentViewCount; ++view) {
                table += joints.count(part) != 0 ? joints.at(part) : "1 1 1 1 ";
            }
        }
        parts[0][17] = kCutHead;
        parts[0][0] = kWholeHead;
        parts[1][4] = kCutBody;
        parts[1][0] = kWholeBody;
        parts[kLeftThigh][4] = kCutLeftThigh;
        parts[kRightThigh][2] = kWholeLeftThigh;
        parts[kRightThigh][4] = kCutRightThigh;
        parts[kLeftThigh][2] = kWholeRightThigh;
        for (std::size_t colour = 0; colour < palette.colours.size();
             ++colour) {
            const std::uint8_t shade = static_cast<std::uint8_t>(colour);
            palette.colours[colour] = {shade, shade,
                                       static_cast<std::uint8_t>(200 - shade)};
        }
        skeleton.set_movement_bounds({-1000, 0, 9000, 1200});
        skeleton.down_foot_x = 400;
        skeleton.down_foot_y = 300;
    }
    ~Norn() override { skeleton.clear_body_parts_and_gallery(*this); }

    SkeletonSpriteBuildServices services() {
        return {store.disk,   *this,        store.disk,       store.runtime,
                store.disk,   store.disk,   store.cache,      store.open_files,
                palette,      palette_builds, "Own\\",        "Images\\",
                &store.runtime};
    }
    // Its body is built, as at a birth, a new life stage or a world's load.
    void grow() {
        for (std::size_t part = 0; part < kPartCount; ++part) {
            store.disk.files[part == 0 ? "IMAGES\\" + kind.head_file()
                                       : part_file(part)] =
                sprite_file(parts[part]);
        }
        Genome genome(kMoniker, kind.sex, kind.stage);
        // Two genes, for the breed of the head and for the pigment: all the red
        // there can be.
        genome.payload() = {'g', 'e', 'n', 'e', 2, 2, 1, 0, 0, 0, 0, kind.breed,
                            'g', 'e', 'n', 'e', 2, 6, 1, 0, 0, 0, 0, 255,
                            'g', 'e', 'n', 'd'};
        check(skeleton.load_genome(genome, services(), *this, *this),
              "the body is built");
    }
    // Stands in its first pose.
    void stand(FacingDirection facing, bool eyes_open) {
        std::string pose(kPoseStringLength, '0');
        pose[0] = static_cast<char>('0' + static_cast<int>(facing));
        skeleton.eyes_open = eyes_open;
        skeleton.apply_pose_string(pose, *this);
    }
    // The colours of its body for those of the files.
    display::PaletteRemapTable colours() {
        display::PaletteRemapTable table{};
        std::uint32_t builds = 0;
        display::build_creature_palette_remap(table, palette, 255, 128, 128,
                                              128, 128, builds);
        return table;
    }
    Pixels coloured(Pixels pixels) {
        const display::PaletteRemapTable table = colours();
        for (std::uint8_t& pixel : pixels) {
            pixel = table.remapped_palette_index[pixel];
        }
        return pixels;
    }
    // Its own sprite file has these pictures, in its colours.
    bool wrote(const std::vector<std::vector<Drawing>>& all) {
        std::vector<Drawing> own;
        for (const std::vector<Drawing>& pictures : all) {
            for (const Drawing& drawing : pictures) {
                own.push_back({drawing.width, drawing.height,
                               coloured(drawing.pixels)});
            }
        }
        std::string file = sprite_file(own);
        if (!LC_FIX(83)) {
            file.insert(2 + 8 * own.size(), 2, '\0');
        }
        return store.disk.files.at("OWN\\1AAA.SPR") == file;
    }
    display::Image& picture(std::size_t part, std::size_t number) {
        return skeleton.gallery()
            ->images[skeleton.body_part_image_index_base[part] + number];
    }
    Edges edges() {
        Edges found;
        for (std::size_t part = 0; part < kPartCount; ++part) {
            for (std::size_t number = 0; number < parts[part].size();
                 ++number) {
                if (const ImageEdge* edge = picture(part, number).edge()) {
                    found[{part, number}] = {edge->side, edge->pixels};
                }
            }
        }
        return found;
    }

    void destroy_limb(LimbPart& limb) override { delete &limb; }
    void stop_continuous_sound(int) override {}
    void remove_from_renderable_set(Skeleton&) override {}
    void unregister_from_object_registry(Skeleton&) override {}
    void release_gallery(display::Gallery& gallery) override {
        store.runtime.release_gallery(gallery);
    }
    std::uint32_t next_random_value() override { return 0; }
    std::size_t creature_count() const override { return 0; }
    objects::Object* creature_at(std::size_t) const override {
        return nullptr;
    }
    void move_by(Skeleton& moved, int delta_x, int delta_y) override {
        moved.translate_by(delta_x, delta_y);
    }
    void queue_dirty_world_rect(const world::WorldRect& area) override {
        redrawn.push_back(area);
    }
    world::ViewportBounds sound_viewport() const override { return {}; }
    bool sounds_muted() const override { return true; }
    sound::SoundManager& sound_manager() override { std::abort(); }
    bool debug_console_available() const override { return false; }
    void log_sound_event(LogEvent, sound::SoundId, int) override {}
};

void check_built_body() {
    const bool fixed = LC_FIX(122);
    Norn norn;
    norn.grow();
    const auto coloured = [&norn](const Pixels& pixels) {
        return norn.coloured(pixels);
    };
    check(coloured({0}) == Pixels{0} && coloured({42}) != Pixels{42},
          "the norn has its own colours");

    Edges expected;
    if (fixed) {
        expected[{0, 17}] = {Side::left, coloured({0, 42, 43, 0, 44})};
        expected[{1, 4}] = {Side::right, coloured({52, 53, 54, 0})};
        expected[{kLeftThigh, 4}] = {Side::bottom,
                                     coloured({66, 65, 64, 0, 63, 62})};
        expected[{kRightThigh, 4}] = {Side::left, coloured({72, 73, 74, 75})};
    }
    check(norn.edges() == expected, "the four pictures get their edges");
    check(norn.store.runtime.gallery_count() == 1,
          "the galleries of the files are let go");

    check(norn.wrote(norn.parts), "its file has nothing of the edges");

    // A gallery that another creature or object still holds is used again,
    // and what it had before goes.
    display::Gallery& held = *norn.skeleton.gallery();
    ++held.reference_count;
    norn.parts[kRightThigh][2].pixels[1] = 60;
    norn.grow();
    check(norn.skeleton.gallery() == &held, "the same gallery");
    expected.erase({kLeftThigh, 4});
    check(norn.edges() == expected, "a changed picture shows no edge");
    norn.store.runtime.release_gallery(held);

    norn.parts[kLeftThigh][4].pixels[0] = 60;
    norn.parts[kRightThigh][2] = kWholeLeftThigh;
    norn.parts[1][4].pixels[0] = 50;
    norn.parts[0][0] = norn.parts[0][1];
    norn.grow();
    expected.erase({1, 4});
    expected.erase({0, 17});
    check(norn.edges() == expected, "nor does a changed one get any");

    // Something else can hold a part's file with more pictures than the part
    // has, or with fewer.  The body is not built then.
    norn.skeleton.clear_body_parts_and_gallery(norn);
    norn.parts[kLeftThigh][4] = kCutLeftThigh;
    norn.store.disk.files[part_file(kLeftThigh)] =
        sprite_file(norn.parts[kLeftThigh]);
    norn.parts[kPartCount - 1].resize(40, kCutLeftThigh);
    norn.store.disk.files[part_file(kPartCount - 1)] =
        sprite_file(norn.parts[kPartCount - 1]);
    norn.parts[kPartCount - 1].resize(10);
    Genome genome(kMoniker, GenomeSex::male, GenomeLifeStage::stage_zero);
    for (const auto& [part, count] :
         {std::pair{kPartCount - 1, 40}, std::pair{kRightThigh, 1}}) {
        display::Gallery* const other = display::acquire_gallery(
            static_cast<display::SpriteFileId>('A' + part) | 0x30303000, 0,
            static_cast<std::uint32_t>(count), false, "Images\\", "Images\\",
            norn.store.disk, norn.store.runtime);
        check(!norn.skeleton.load_genome(genome, norn.services(), norn, norn),
              "a part with another number of pictures ends the build");
        norn.store.runtime.release_gallery(*other);
    }

    // A body part that has no file ends the build, as in row 84, whether or
    // not the other limb needs it.
    for (const std::size_t missing : {kRightThigh, kLeftThigh}) {
        for (std::size_t part = 0; part < kPartCount; ++part) {
            norn.store.disk.files[part_file(part)] =
                sprite_file(norn.parts[part]);
        }
        norn.store.disk.files.erase(part_file(missing));
        check(!norn.skeleton.load_genome(genome, norn.services(), norn, norn) &&
                  norn.store.runtime.gallery_count() == 0,
              "a body without one of its parts is not built");
    }
}

// A limb has its edge from the same limb on the other side.
void check_other_limbs() {
    constexpr std::array<std::pair<std::size_t, std::size_t>, 5> kPairs{
        {{2, 5}, {3, 6}, {4, 7}, {8, 10}, {9, 11}}};
    for (const auto& [left, right] : kPairs) {
        for (const auto& [limb, other] :
             {std::pair{left, right}, std::pair{right, left}}) {
            Norn norn;
            for (const std::size_t part : {kLeftThigh, kRightThigh}) {
                for (const std::size_t number : {2, 4}) {
                    norn.parts[part][number] = norn.parts[part][0];
                }
            }
            norn.parts[0][0] = norn.parts[0][1];
            norn.parts[1][0] = norn.parts[1][1];
            norn.parts[limb][4] = kCutLeftThigh;
            norn.parts[limb][2] = kWholeLeftThigh;
            norn.grow();
            check(norn.edges().empty(), "its own file does not count");
            const auto has_edge = [&norn, limb = limb] {
                norn.grow();
                const Edges edges = norn.edges();
                return edges.size() == (LC_FIX(122) ? 1 : 0) &&
                       edges.count({limb, 4}) == edges.size();
            };
            std::vector<Drawing> pictures = norn.parts[other];
            pictures[2] = kWholeLeftThigh;
            norn.store.disk.files["OWN" + part_file(other).substr(6)] =
                sprite_file(pictures);
            check(has_edge(), "the other limb's file does, here the world's");
            norn.store.disk.files.erase("OWN" + part_file(other).substr(6));
            norn.parts[other] = pictures;
            check(has_edge(), "or else the game's");
        }
    }
}

// A picture in one colour but for the last five pixels, which give it the hash
// of a shipped one.
Drawing made_up(int width, int height, std::uint8_t colour,
                const std::array<std::uint8_t, 5>& last) {
    Pixels pixels(static_cast<std::size_t>(width * height), colour);
    std::copy(last.begin(), last.end(), pixels.end() - 5);
    return {width, height, pixels};
}

// A run of pixels in a line of a picture, in these colours.
Drawing with_run(Drawing drawing, int x, int y, const Pixels& colours) {
    std::copy(colours.begin(), colours.end(),
              drawing.pixels.begin() + y * drawing.width + x);
    return drawing;
}

// The column that a foot lacks is put together from those of two other norns,
// in the world's folder or else in the game's.  They have the hashes of
// H425.spr 9, H405.spr 9 and H415.spr 9.
void check_joined_edge() {
    const Drawing foot = made_up(6, 7, 85, {163, 45, 1, 75, 144});
    const Drawing upper =
        with_run(made_up(7, 8, 83, {4, 106, 2, 193, 146}), 0, 2, {21});
    const Drawing lower = with_run(
        with_run(made_up(8, 7, 84, {213, 58, 2, 101, 55}), 0, 4, {22}), 0, 5,
        {23});
    const auto file = [](const Drawing& drawing) {
        std::vector<Drawing> pictures(kAttachmentViewCount, Drawing{1, 1, {5}});
        pictures[9] = drawing;
        return sprite_file(pictures);
    };
    const auto is_joined = [&foot](
                               const std::map<std::string, std::string>& files,
                               const Drawing& cut) {
        Norn norn;
        const Edges others = [&norn] {
            norn.grow();
            return norn.edges();
        }();
        norn.store.disk.files.insert(files.begin(), files.end());
        norn.parts[kRightFoot][9] = cut;
        norn.grow();
        check(norn.wrote(norn.parts) && norn.store.runtime.gallery_count() == 1,
              "the norn is built as ever");
        Edges with_foot = others;
        with_foot[{kRightFoot, 9}] = {
            Side::left, norn.coloured({0, 0, 0, 21, 22, 23, 0})};
        const Edges edges = norn.edges();
        check(edges == others || edges == with_foot, "all of it or nothing");
        return edges == with_foot;
    };
    const bool fixed = LC_FIX(122);
    Drawing changed = upper;
    changed.pixels[0] = 1;
    const std::string upper_file = "IMAGES\\H405.SPR";
    const std::string lower_file = "IMAGES\\H415.SPR";
    const std::map<std::string, std::string> both{{upper_file, file(upper)},
                                                  {lower_file, file(lower)}};
    check(is_joined(both, foot) == fixed, "the foot gets its column");
    check(is_joined({{upper_file, file(changed)},
                     {"OWN\\H405.SPR", file(upper)},
                     {lower_file, file(lower)}},
                    foot) == fixed,
          "the world's file counts");
    check(!is_joined({{upper_file, file(changed)}, {lower_file, file(lower)}},
                     foot),
          "a changed picture gives nothing");
    check(!is_joined({{upper_file, file(upper)}}, foot) &&
              !is_joined({{upper_file, file(upper)},
                          {lower_file, sprite_file({lower})}},
                         foot),
          "nor does a file that is not there or has too few");
    Drawing other_foot = foot;
    other_foot.pixels[0] = 1;
    check(!is_joined(both, other_foot), "a changed foot is left alone");
}

// A picture that gets pixels out of one in another file.
struct Patched {
    bool fixed;  // its row is on
    std::size_t part;
    std::string file;  // where the other one is
    std::size_t number;
    Drawing before;
    Drawing after;
    Drawing source;
};

// The right thigh of a norn from behind with nine gaps in its outline.  The one
// that they are closed from lies a pixel further up and to the left.  They have
// the hashes of F424.spr 9 and F024.spr 9.
Patched thigh_with_gaps() {
    const Drawing thigh = made_up(14, 24, 71, {3, 81, 239, 79, 109});
    Patched patched{LC_FIX(124), kRightThigh, "F024.SPR", 9, thigh, thigh,
                    made_up(13, 23, 72, {3, 169, 145, 186, 14})};
    std::uint8_t colour = 101;
    for (const auto& [x, y] :
         {std::pair{13, 8}, {13, 9}, {13, 15}, {13, 16}, {13, 17}, {12, 19},
          {12, 20}, {12, 21}, {12, 22}}) {
        const std::size_t at = static_cast<std::size_t>(y * 14 + x);
        patched.before.pixels[at] = 0;
        patched.after.pixels[at] = colour;
        patched.source.pixels[static_cast<std::size_t>((y - 1) * 13 + x - 1)] =
            colour++;
    }
    return patched;
}

// The right upper arm of a norn with some of the sheet at its outline.  The
// left one, which faces the other way, has nothing at three of these places.
// They have the hashes of K411.spr 7 and I411.spr 3.
Patched arm_with_sheet() {
    const Drawing arm = made_up(18, 14, 71, {88, 191, 5, 196, 160});
    Patched patched{LC_FIX(120), kRightUpperArm, "I411.SPR", 3, arm, arm,
                    made_up(19, 14, 72, {124, 214, 1, 108, 19})};
    struct Cell {
        int x;
        int y;
        std::uint8_t before;
        std::uint8_t after;
    };
    for (const Cell& cell :
         {Cell{11, 5, 0, 101}, {12, 6, 151, 102}, {13, 7, 151, 103},
          {7, 8, 110, 104}, {14, 8, 151, 105}, {7, 9, 151, 106},
          {15, 9, 151, 107}, {7, 10, 151, 0}, {16, 10, 151, 108},
          {8, 11, 151, 0}, {16, 11, 115, 109}, {9, 12, 151, 0},
          {17, 12, 0, 110}}) {
        const std::size_t at = static_cast<std::size_t>(cell.y * 18 + cell.x);
        patched.before.pixels[at] = cell.before;
        patched.after.pixels[at] = cell.after;
        patched.source.pixels[static_cast<std::size_t>(cell.y * 19 + 17 -
                                                       cell.x)] = cell.after;
    }
    return patched;
}

// Some pictures get their pixels in the norn's own file, out of a file in the
// world's folder or else in the game's.
void check_patched_pictures() {
    for (const Patched& patched :
         {Patched{LC_FIX(123), 0, "A022.SPR", 0, kHeadWithHoles, kFilledHead,
                  kHeadWithoutHoles},
          thigh_with_gaps(), arm_with_sheet(),
          Patched{LC_FIX(125), kLeftForearm, "J425.SPR", 9, kForearmWithPatch,
                  kForearmWithoutPatch, kLongForearm}}) {
        const auto is_patched = [&patched](
                                    const std::vector<Drawing>& game_file,
                                    const std::vector<Drawing>& world_file,
                                    const Drawing& before,
                                    std::size_t in_cache = 0) {
            Norn norn;
            norn.store.cache.bytes_used = static_cast<std::uint32_t>(in_cache);
            if (!game_file.empty()) {
                norn.store.disk.files["IMAGES\\" + patched.file] =
                    sprite_file(game_file);
            }
            if (!world_file.empty()) {
                norn.store.disk.files["OWN\\" + patched.file] =
                    sprite_file(world_file);
            }
            norn.parts[patched.part][5] = before;
            norn.grow();
            check(norn.edges().size() == (LC_FIX(122) ? 4 : 0) &&
                      norn.store.runtime.gallery_count() == 1,
                  "the norn is built as ever");
            std::vector<std::vector<Drawing>> with_pixels = norn.parts;
            with_pixels[patched.part][5].pixels = patched.after.pixels;
            const bool is = norn.wrote(with_pixels);
            check(is || norn.wrote(norn.parts), "nothing else changes");
            return is;
        };
        const Drawing& before = patched.before;
        std::vector<Drawing> file(kBodyPartSpriteFrameCounts[patched.part],
                                  Drawing{1, 1, {5}});
        file[patched.number] = patched.source;
        std::vector<Drawing> changed = file;
        changed[patched.number].pixels[0] = 1;
        check(is_patched(file, {}, before) == patched.fixed,
              "the picture gets its pixels");
        check(is_patched(changed, file, before) == patched.fixed,
              "the world's file counts");
        check(!is_patched(file, changed, before), "and before the game's");
        // The cache holds 200 MB.  With room for one of the two pictures it
        // lets go of the first when the other is read.
        check(is_patched(file, {}, before,
                         0x0c800000 - std::max(before.pixels.size(),
                                               patched.source.pixels.size())) ==
                  patched.fixed,
              "a full cache makes no difference");
        check(!is_patched({}, {}, before),
              "without the other file the picture stays as it is");
        check(!is_patched({patched.source}, {}, before),
              "or if that has too few pictures");
        Drawing other = before;
        other.pixels[1] = 90;
        check(!is_patched(file, {}, other), "a changed picture is left alone");
    }
}

// Some of a head's 26 pictures by their numbers.
using Pictures = std::map<std::size_t, Drawing>;

// A norn of this kind gets these pictures of its head when its file has these
// and the files of other heads have those.
void check_head(const Kind& kind, const Pictures& before, const Pictures& after,
                const std::map<std::string, Pictures>& others,
                const std::string& what) {
    Norn norn;
    norn.kind = kind;
    for (const auto& [number, picture] : before) {
        norn.parts[0][number] = picture;
    }
    for (const auto& [name, pictures] : others) {
        std::vector<Drawing> file(kBodyPartSpriteFrameCounts[0],
                                  Drawing{1, 1, {5}});
        for (const auto& [number, picture] : pictures) {
            file[number] = picture;
        }
        norn.store.disk.files["IMAGES\\" + name] = sprite_file(file);
    }
    norn.grow();
    std::vector<std::vector<Drawing>> parts = norn.parts;
    for (const auto& [number, picture] : after) {
        parts[0][number] = picture;
    }
    check(norn.wrote(parts), what);
}

// Row 126: pixels of the open eye on a shut eyelid.  The pictures have the hash
// of the shipped ones that are named.
void check_shut_eyes() {
    // A baby Ron Norn looks up, A006.spr 16.  Three pixels come from the line
    // below and two from the picture of the grown one, A026.spr 16.
    const Kind baby{GenomeSex::male, GenomeLifeStage::stage_zero, 6};
    const Drawing before = with_run(
        with_run(made_up(30, 8, 71, {1, 42, 96, 213, 21}), 25, 5,
                 {101, 102, 103}),
        25, 6, {111, 112, 113, 104, 105});
    const Drawing grown = with_run(made_up(42, 10, 72, {1, 7, 21, 129, 254}),
                                   40, 8, {114, 115});
    const Drawing half =
        LC_FIX(126) ? with_run(before, 25, 5, {111, 112, 113}) : before;
    const Drawing whole =
        LC_FIX(126) ? with_run(half, 28, 6, {114, 115}) : before;
    check_head(baby, {{16, before}}, {{16, whole}},
               {{"A026.SPR", {{16, grown}}}},
               "the lid of a norn that looks up");
    check_head(baby, {{16, before}}, {{16, half}}, {},
               "without the grown one's file");
    check_head(baby, {{16, before}}, {{16, half}},
               {{"A026.SPR", {{16, with_run(grown, 0, 0, {1})}}}},
               "with another grown one's");

    // The Santa Norn's, A003.spr 16, has a hole there, which row 123 fills with
    // a green out of the Horse Norn's, A022.spr 16.  The lid goes over that.
    const Drawing santa = with_run(made_up(39, 28, 73, {4, 32, 22, 20, 90}),
                                   37, 26, {116, 0});
    const Drawing horse = with_run(
        with_run(made_up(43, 30, 74, {3, 137, 217, 184, 135}), 0, 0, {255}),
        42, 28, {81});
    check_head({GenomeSex::male, GenomeLifeStage::stage_zero, 3}, {{16, santa}},
               {{16, LC_FIX(126)   ? with_run(santa, 38, 26, {116})
                     : LC_FIX(123) ? with_run(santa, 38, 26, {81})
                                   : santa}},
               {{"A022.SPR", {{16, horse}}}}, "a Santa Norn's lid");
    const auto entries = [&santa](const std::vector<int>& rows) {
        return find_patched_pictures(rows, 0, santa.pixels.data(), santa.width,
                                     santa.height)
            .size();
    };
    check(entries({123, 126}) == 2 && entries({123}) == 1 &&
              entries({126}) == 1 && entries({124}) == 0 && entries({}) == 0,
          "each row on its own");
    // The green goes from the Horse Norn's own lid, and with row 120 a white
    // pixel of the sheet from the edge of the picture.
    Drawing lid = LC_FIX(126) ? with_run(horse, 42, 28, {74}) : horse;
    if (LC_FIX(120)) {
        lid.pixels[0] = 0;
    }
    check_head({GenomeSex::male, GenomeLifeStage::stage_two, 2}, {{16, horse}},
               {{16, lid}}, {}, "a Horse Norn's lid");
}

// Row 127: the senile female Ron Norn's angry face with the eyes shut is the
// child's, A466.spr 25 and A416.spr 25.  Only hers changes.
void check_angry_face() {
    const Drawing shut = made_up(36, 21, 75, {3, 19, 240, 192, 130});
    const Drawing open = made_up(36, 21, 76, {1, 56, 50, 151, 245});
    const Pictures both{{12, open}, {25, shut}};
    // It gets 159 pixels, the first and the last run of them in these places.
    Drawing aged = shut;
    if (LC_FIX(127)) {
        for (const PatchedPicture* const patched :
             find_patched_pictures({127}, file_id("A466"), shut.pixels.data(),
                                   shut.width, shut.height)) {
            aged = with_patch(
                aged, picture_patch(*patched, shut.pixels.data(), shut.width,
                                    shut.height, open.pixels.data(),
                                    open.width, open.height));
        }
        check(std::count(aged.pixels.begin(), aged.pixels.end(), 76) == 159 &&
                  aged.pixels.at(36) == 76 && aged.pixels.at(19 * 36 + 8) == 76,
              "159 pixels of her own face");
    }
    const Kind child{GenomeSex::female, GenomeLifeStage::stage_one, 6};
    const Kind senile{GenomeSex::female, GenomeLifeStage::stage_six, 6};
    check_head(senile, both, {{25, aged}}, {{child.head_file(), both}},
               "the senile norn's angry face");
    check_head(child, both, {}, {{senile.head_file(), both}},
               "the child's angry face");
    check_head(senile, {{25, shut}}, {}, {{child.head_file(), both}},
               "without her own face with the eyes open");
}

// Row 128: two pixels in the eyes of the happy grown female Ron Norn, A426.spr
// 10, take the colours of those on their left and their right.
void check_eye_colours() {
    const Drawing before = with_run(
        with_run(made_up(29, 23, 77, {7, 52, 225, 130, 184}), 21, 17,
                 {117, 106}),
        27, 21, {107, 118});
    const Drawing after =
        with_run(with_run(before, 21, 17, {117, 117}), 27, 21, {118, 118});
    const Kind grown{GenomeSex::female, GenomeLifeStage::stage_two, 6};
    check_head(grown, {{10, before}}, {{10, LC_FIX(128) ? after : before}}, {},
               "the eyes of a female Ron Norn");

    // One at the edge of her eye, A426.spr 1, goes.  The child's picture,
    // A416.spr 1, has nothing there.
    const Drawing side =
        with_run(made_up(38, 21, 78, {65, 121, 1, 212, 94}), 36, 19, {107});
    const Drawing child =
        with_run(made_up(33, 18, 79, {200, 163, 4, 225, 134}), 31, 16, {0});
    check_head(grown, {{1, side}},
               {{1, LC_FIX(128) ? with_run(side, 36, 19, {0}) : side}},
               {{"A416.SPR", {{1, child}}}}, "the edge of her eye");
    check_head(grown, {{1, side}}, {{1, side}}, {},
               "without the child's file it stays");
}

world::WorldRect area_of(const BodyPart& part, bool with_edge) {
    const display::Image& image =
        part.gallery()->images[part.current_image_index()];
    const int left = part.world_x() + (with_edge ? image.drawn_left() : 0);
    return {left, part.world_y(),
            left + (with_edge ? image.drawn_width() : image.width()),
            part.world_y() +
                (with_edge ? image.drawn_height() : image.height())};
}

bool same(const world::WorldRect& one, const world::WorldRect& other) {
    return one.min_x == other.min_x && one.min_y == other.min_y &&
           one.max_x == other.max_x && one.max_y == other.max_y;
}

// The game goes by the pictures as they are.  Only the area that is drawn has
// the edges in it.
void check_drawn_area() {
    // At 11 the head begins at 0, and its edge is over the world's edge.
    for (const int place : {400, 11, 4}) {
        Norn norn;
        norn.grow();
        norn.skeleton.down_foot_x = place;
        norn.stand(FacingDirection::west, false);
        world::WorldRect drawn = norn.skeleton.sprite_bounds;
        const auto take_in = [&drawn](world::WorldRect area) {
            // Parts on either side of the world's edge belong together.
            const int apart = area.min_x - drawn.min_x;
            const int round = apart > world::kWorldWidth / 2
                                  ? -world::kWorldWidth
                              : apart < -world::kWorldWidth / 2
                                  ? world::kWorldWidth
                                  : 0;
            area.min_x += round;
            area.max_x += round;
            drawn = {std::min(drawn.min_x, area.min_x),
                     std::min(drawn.min_y, area.min_y),
                     std::max(drawn.max_x, area.max_x),
                     std::max(drawn.max_y, area.max_y)};
        };
        take_in(area_of(*norn.skeleton.body, true));
        std::size_t parts = 1;
        for (const LimbPart* limb : norn.skeleton.limb_chain_heads) {
            for (; limb != nullptr; limb = limb->next_in_chain, ++parts) {
                take_in(area_of(*limb, true));
            }
        }
        check(parts == kPartCount, "all parts are there");
        if (drawn.min_x < 0) {
            drawn.min_x += world::kWorldWidth;
            drawn.max_x += world::kWorldWidth;
        }
        check(same(norn.skeleton.drawn_bounds(), drawn),
              "the edges are in the area that is drawn");

        const auto state = [&norn] {
            const Skeleton& skeleton = norn.skeleton;
            const world::WorldRect& bounds = skeleton.sprite_bounds;
            std::vector<int> values{
                bounds.min_x,           bounds.min_y,
                bounds.max_x,           bounds.max_y,
                skeleton.down_foot_x,   skeleton.down_foot_y,
                skeleton.sound_source_x(), skeleton.sound_source_y(),
                skeleton.current_visual_width()};
            values.insert(values.end(), skeleton.limb_chain_end_x.begin(),
                          skeleton.limb_chain_end_x.end());
            for (const int part : {0, 1}) {
                int x = 0;
                int y = 0;
                skeleton.get_part_center(&x, &y, part);
                values.insert(values.end(), {x, y});
            }
            return values;
        };
        const std::vector<int> with_edges = state();
        for (std::uint32_t image = 0;
             image < norn.skeleton.gallery()->image_count; ++image) {
            norn.skeleton.gallery()->images[image].set_edge({});
        }
        check(same(norn.skeleton.drawn_bounds(), drawn) != LC_FIX(122),
              "without the edges it is smaller");
        norn.stand(FacingDirection::west, false);
        check(state() == with_edges, "nothing the game goes by has changed");
    }
}

// The world's view with a background of tiles.
class Screen final : public display::WorldRendererHost {
public:
    static constexpr int kWidth = 240;
    static constexpr int kHeight = 160;

    Screen(Norn& norn, int left, int top)
        : norn_(norn), renderer(*this, nullptr, left, top, kWidth, kHeight,
                                nullptr, false, 0, false) {
        Drawing tile{144, 150, Pixels(144 * 150)};
        for (std::size_t at = 0; at < tile.pixels.size(); ++at) {
            tile.pixels[at] = static_cast<std::uint8_t>(1 + at % 7);
        }
        norn.store.disk.files["IMAGES\\BACK.SPR"] = sprite_file({tile});
        tiles_.sprite_file_id = 0x4b434142;
        tiles_.image_count = 58 * 8;
        tiles_.images = std::make_unique<display::Image[]>(tiles_.image_count);
        for (std::uint32_t index = 0; index < tiles_.image_count; ++index) {
            tiles_.images[index].configure(&tiles_, 144, 150, 10);
        }
        renderer.resize_back_buffer_for_viewport(nullptr, kWidth, kHeight);
        renderer.redraw_full_view(nullptr);
    }
    void draw_again(const world::WorldRect& area) {
        renderer.queue_dirty_world_rect(area.min_x, area.min_y, area.max_x,
                                        area.max_y);
    }

    display::Gallery* background_gallery() const override {
        return const_cast<display::Gallery*>(&tiles_);
    }
    std::size_t entity_count() const override {
        return norn_.store.runtime.entity_count();
    }
    const objects::Entity* entity_at(std::size_t index) const override {
        return norn_.store.runtime.entity_at(index);
    }
    void blit_image_to_dib(display::Image& image, std::uint8_t* out, int x,
                           int y, const world::WorldRect& clip,
                           const world::WorldRect& view, bool opaque) override {
        norn_.store.draw(image, out, x, y, clip, view, opaque);
    }
    void* create_memory_dc() override { return this; }
    void* create_indexed_dib(void*, int width, int height,
                             std::uint8_t*& out) override {
        pixels.assign(static_cast<std::size_t>(width * height), 0);
        out = pixels.data();
        return this;
    }
    void* select_bitmap(void*, void*) override { return this; }
    void present_dirty_world_rect(void*, const world::WorldRect& area,
                                  const world::WorldRect&) override {
        renderer.present_world_rect(nullptr, area);
    }
    void report_invalid_render_registry_index() const override {
        check(false, "an entity is missing");
    }
    void report_invalid_sprite_image(const objects::Entity&) const override {
        check(false, "a picture is missing");
    }

    void* game_palette() const override { return nullptr; }
    std::uint32_t realize_palette(void*, void*) override { return 0; }
    void invalidate_window(void*) override {}
    bool owner_is_minimized(void*) const override { return false; }
    display::Gallery* acquire_overlay_gallery(std::uint32_t) override {
        return nullptr;
    }
    void delete_object(void*) override {}
    void delete_dc(void*) override {}
    void bit_blt(void*, int, int, int, int, void*, int, int,
                 std::uint32_t) override {}
    void draw_dirty_world_outline(void*, const world::WorldRect&,
                                  const world::WorldRect&) override {}
    std::array<display::RendererPaletteEntry, 0x100> read_palette_entries(
        void*) const override {
        return {};
    }
    void set_dib_colour_table(
        void*,
        const std::array<display::RendererDibColour, 0x100>&) override {}
    void fill_client_background_black(void*) override {}
    void present_current_view(void*, const world::WorldRect&) override {}
    void move_renderable_objects(int, int) override {}
    void update_view_anchored_objects() override {}
    Creature* selected_creature() const override { return nullptr; }
    bool selected_creature_is_edit_object() const override { return false; }
    bool selected_creature_is_bounded() const override { return false; }
    bool selected_creature_down_foot(int&, int&) const override {
        return false;
    }
    world::WorldRect navigation_bounds() const override { return {}; }
    bool contains_point(const world::WorldRect&, int, int) const override {
        return false;
    }

private:
    Norn& norn_;
    display::Gallery tiles_;

public:
    Pixels pixels;
    display::WorldRenderer renderer;  // last: it makes its pixels at once
};

// Only the pixels of the edges change in the picture of the whole creature,
// and an area that has nothing but an edge in it is drawn, too.
void check_whole_creature() {
    for (const int place : {400, 4, world::kWorldWidth - 4}) {
        Norn norn;
        norn.grow();
        Skeleton& skeleton = norn.skeleton;
        skeleton.down_foot_x = place;
        norn.stand(FacingDirection::west, false);
        const int view_left =
            place == 400 ? 300 : world::kWorldWidth - Screen::kWidth / 2;
        constexpr int kViewTop = 200;
        Screen screen(norn, view_left, kViewTop);
        const Pixels with_edges = screen.pixels;
        std::set<std::size_t> edge_pixels;
        const std::array<const BodyPart*, 4> cut{
            skeleton.limb_chain_heads[0], skeleton.body.get(),
            skeleton.limb_chain_heads[1], skeleton.limb_chain_heads[2]};
        for (const BodyPart* part : cut) {
            const ImageEdge* const edge =
                part->gallery()->images[part->current_image_index()].edge();
            check((edge != nullptr) == LC_FIX(122),
                  "the four pictures with edges are shown");
            if (edge == nullptr) {
                continue;
            }
            const world::WorldRect picture = area_of(*part, false);
            world::WorldRect area = area_of(*part, true);
            if (edge->side == Side::left) {
                area.max_x = picture.min_x;
            } else if (edge->side == Side::right) {
                area.min_x = picture.max_x;
            } else {
                area.min_y = picture.max_y;
            }
            for (int y = area.min_y; y < area.max_y; ++y) {
                for (int x = area.min_x; x < area.max_x; ++x) {
                    const int column = (x - view_left + world::kWorldWidth) %
                                       world::kWorldWidth;
                    const std::size_t at = static_cast<std::size_t>(
                        (y - kViewTop) * Screen::kWidth + column);
                    edge_pixels.insert(at);
                    screen.pixels[at] = 255;
                }
            }
            screen.draw_again(area);
            check(screen.pixels == with_edges,
                  "an area with only an edge in it is drawn");
        }
        for (std::uint32_t image = 0; image < skeleton.gallery()->image_count;
             ++image) {
            skeleton.gallery()->images[image].set_edge({});
        }
        const Pixels without = Screen(norn, view_left, kViewTop).pixels;
        int changed = 0;
        for (std::size_t at = 0; at < without.size(); ++at) {
            if (without[at] != with_edges[at]) {
                ++changed;
                check(edge_pixels.count(at) != 0,
                      "only pixels of the edges change");
            }
        }
        check((changed > 0) == LC_FIX(122), "the edges can be seen");
    }
}

// A walk over the world's edge, with blinks and turns.  Only the area that the
// creature gives is drawn again, and the view is as if all of it were.
void check_walk() {
    Norn norn;
    norn.grow();
    Skeleton& skeleton = norn.skeleton;
    constexpr int kViewLeft = world::kWorldWidth - Screen::kWidth / 2;
    constexpr int kViewTop = 200;
    skeleton.down_foot_x = 90;
    norn.stand(FacingDirection::west, false);
    Screen screen(norn, kViewLeft, kViewTop);
    const auto is_whole = [&] {
        for (const world::WorldRect& area : norn.redrawn) {
            screen.draw_again(area);
        }
        norn.redrawn.clear();
        return screen.pixels == Screen(norn, kViewLeft, kViewTop).pixels;
    };
    int over_the_edge = 0;
    for (int step = 0; step < 60; ++step) {
        const int before = skeleton.down_foot_x;
        skeleton.update_and_invalidate_bounds(step % 3 == 0 ? -1 : -4, 0, norn);
        check(is_whole(), "nothing stays behind after a step");
        over_the_edge += skeleton.down_foot_x > before;
        if (step % 5 == 0) {
            skeleton.eyes_open = !skeleton.eyes_open;
        }
        if (step % 7 == 0) {
            skeleton.facing_direction =
                skeleton.facing_direction == FacingDirection::west
                    ? FacingDirection::south
                    : FacingDirection::west;
        }
        skeleton.set_down_foot_position_and_invalidate_bounds(
            skeleton.down_foot_x, skeleton.down_foot_y, norn, norn);
        check(is_whole(), "nothing stays behind when the pictures change");
    }
    check(over_the_edge == 1, "the walk goes over the world's edge");
}

// The pixel of a drawing, or none beside it.
std::uint8_t pixel_at(const Drawing& drawing, int x, int y) {
    return x < 0 || y < 0 || x >= drawing.width || y >= drawing.height
               ? std::uint8_t{0}
               : drawing.pixels[static_cast<std::size_t>(y * drawing.width +
                                                         x)];
}

// Where the upper left corner of a drawing lies on another one when the two
// have the most pixels in common.  Fails if there are two such places.
std::pair<int, int> best_place(const Drawing& drawing, const Drawing& other) {
    std::pair<int, int> place;
    int most = -1;
    int places = 0;
    for (int top = -8; top <= 8; ++top) {
        for (int left = -8; left <= 8; ++left) {
            int count = 0;
            for (int y = 0; y < drawing.height; ++y) {
                for (int x = 0; x < drawing.width; ++x) {
                    const std::uint8_t pixel = pixel_at(drawing, x, y);
                    count += pixel != 0 &&
                             pixel == pixel_at(other, x + left, y + top);
                }
            }
            places = count > most ? 1 : places + (count == most);
            if (count > most) {
                most = count;
                place = {left, top};
            }
        }
    }
    check(places == 1, "one place is the best");
    return place;
}

// The norns' and grendels' files by the names without the extension.
using Files = std::map<std::string, std::vector<Drawing>>;

Files read_files(const std::filesystem::path& folder) {
    Files files;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        const std::string name = upper_case(entry.path().filename().string());
        if (name.size() == 8 && name[0] >= 'A' && name[0] <= 'L' &&
            std::isdigit(static_cast<unsigned char>(name[1])) &&
            name.substr(4) == ".SPR") {
            std::ifstream in(entry.path(), std::ios::binary);
            files[name.substr(0, 4)] = drawings_of(
                std::string(std::istreambuf_iterator<char>(in), {}));
        }
    }
    return files;
}

// A picture by its file and its place there.
const Drawing& picture_of(const Files& files, display::SpriteFileId file,
                          std::size_t number) {
    return files.at(upper_case(display::sprite_file_name(file)).substr(0, 4))
        .at(number);
}

// A drawing and the edge beside it in one.
Drawing with_edge(const Drawing& drawing, const ImageEdge& edge) {
    const bool below = edge.side == Side::bottom;
    const int left = edge.side == Side::left ? 1 : 0;
    Drawing both{drawing.width + (below ? 0 : 1),
                 drawing.height + (below ? 1 : 0), {}};
    for (int y = 0; y < both.height; ++y) {
        for (int x = 0; x < both.width; ++x) {
            const bool beside = below ? y == drawing.height
                                      : x == (left == 1 ? 0 : drawing.width);
            both.pixels.push_back(
                beside ? edge.pixels.at(static_cast<std::size_t>(below ? x : y))
                       : pixel_at(drawing, x - left, y));
        }
    }
    return both;
}

// The mirror image of a drawing.
Drawing turned(Drawing drawing) {
    for (int y = 0; y < drawing.height; ++y) {
        const auto row = drawing.pixels.begin() + y * drawing.width;
        std::reverse(row, row + drawing.width);
    }
    return drawing;
}

// How many pixels an edge has.  Each of them goes on with the drawing.
int edge_pixels(const Drawing& drawing, const ImageEdge& edge,
                const std::string& what) {
    int pixels = 0;
    for (int along = 0; along < static_cast<int>(edge.pixels.size()); ++along) {
        if (edge.pixels[static_cast<std::size_t>(along)] == 0) {
            continue;
        }
        ++pixels;
        bool goes_on = false;
        for (int by = along - 1; by <= along + 1; ++by) {
            goes_on = goes_on ||
                      (edge.side == Side::left ? pixel_at(drawing, 0, by)
                       : edge.side == Side::right
                           ? pixel_at(drawing, drawing.width - 1, by)
                           : pixel_at(drawing, by, drawing.height - 1)) != 0;
        }
        check(goes_on, what + "'s edge goes on with its drawing");
    }
    return pixels;
}

// Which of the shipped pictures get an edge.  Most have it from a picture that
// shows all of it and that lies over the cut one where the two have the most
// pixels in common.
void check_shipped_pictures(const Files& files) {
    int pictures = 0;
    int pixels = 0;
    std::map<Side, int> sides;
    std::set<const CutPicture*> cuts;
    std::set<const EdgePiece*> pieces;
    // The pictures with their edges, as the hash of their hashes.
    std::uint32_t hash = 0;
    for (const auto& [name, drawings] : files) {
        std::string other = name;
        if (name[0] >= 'C') {
            other[0] = "FGHCDEKLIJ"[name[0] - 'C'];
        }
        for (std::size_t number = 0; number < drawings.size(); ++number) {
            const Drawing& drawing = drawings[number];
            const std::string what = name + " picture " +
                                     std::to_string(number);
            ImageEdge edge;
            for (const EdgePiece* const piece : find_edge_pieces(
                     drawing.pixels.data(), drawing.width, drawing.height)) {
                const Drawing& source =
                    picture_of(files, piece->file, piece->number);
                check(add_edge_piece(edge, *piece, drawing.height,
                                     source.pixels.data(), source.width,
                                     source.height),
                      what + " gets a piece of its edge");
                pieces.insert(piece);
            }
            const CutPicture* const cut = find_cut_picture(
                drawing.pixels.data(), drawing.width, drawing.height);
            if (cut != nullptr) {
                check(edge.pixels.empty(), what + " has one source only");
                const Drawing& whole = files.at(other).at(cut->number);
                check(find_cut_picture(whole.pixels.data(), whole.width,
                                       whole.height) == nullptr,
                      what + " has its edge from a whole one");
                edge = missing_edge(*cut, drawing.width, drawing.height,
                                    whole.pixels.data(), whole.width,
                                    whole.height);
                check(!edge.pixels.empty(), what + " gets an edge");
                cuts.insert(cut);
                check(best_place(drawing, cut->mirrored ? turned(whole)
                                                        : whole) ==
                          std::pair<int, int>(cut->x, cut->y),
                      what + " fits the whole one best where it lies");
            }
            if (edge.pixels.empty()) {
                continue;
            }
            ++pictures;
            ++sides[edge.side];
            pixels += edge_pixels(drawing, edge, what);
            hash = (hash ^ hash_of(with_edge(drawing, edge))) * 0x01000193;
        }
    }
    check(pictures == 113 && cuts.size() == 69 && pieces.size() == 49 &&
              pixels == 723 && sides[Side::left] == 106 &&
              sides[Side::right] == 2 && sides[Side::bottom] == 5,
          "113 pictures get 723 pixels");
    check(hash == 0xe44b9bf0, "each gets just those that it should");
    std::printf("shipped pictures: %d get an edge, %d pixels\n", pictures,
                pixels);
}

// The right upper arm of the child female Pixie Norn is the mirror image of the
// left one, pixel for pixel.
void check_shipped_arm(const Drawing& right, const Drawing& left) {
    const Drawing other = turned(left);
    const auto [left_on, top_on] = best_place(right, other);
    for (int y = -8; y < right.height + 8; ++y) {
        for (int x = -8; x < right.width + 8; ++x) {
            check(pixel_at(right, x, y) ==
                      pixel_at(other, x + left_on, y + top_on),
                  "the arm looks the same to both sides");
        }
    }
}

// The holes in the eyes and the gap at the thigh get what lies there where the
// two pictures have the most pixels in common.
void check_shipped_filling(const Files& files, const std::string& name,
                           std::size_t number, const Drawing& source,
                           const std::vector<PatchPixel>& patch) {
    const std::string what = name + " picture " + std::to_string(number);
    const Drawing& before = files.at(name).at(number);
    const Drawing after = with_patch(before, patch);
    const auto [left, top] = best_place(before, source);
    // The head of the other Santa Norn has the same pixels in its eyes.
    const bool eyes = name == "A003";
    const Drawing& other = eyes ? files.at("A007").at(number) : source;
    const auto [other_left, other_top] = best_place(before, other);
    for (const PatchPixel& pixel : patch) {
        const int x = static_cast<int>(pixel.at) % before.width;
        const int y = static_cast<int>(pixel.at) / before.width;
        check(pixel_at(before, x, y) == 0 &&
                  pixel.colour == pixel_at(source, x + left, y + top) &&
                  pixel.colour ==
                      pixel_at(other, x + other_left, y + other_top),
              what + " gets what lies there");
        // A hole is inside of the drawing, a gap at its right edge.
        check(pixel_at(after, x - 1, y) != 0 &&
                  (pixel_at(after, x + 1, y) != 0) == eyes &&
                  (!eyes || (pixel_at(after, x, y - 1) != 0 &&
                             pixel_at(after, x, y + 1) != 0)),
              what + " goes on with it");
    }
}

// The patch on the forearm of the child and the senile Forest female: six
// pixels in one colour, which no other picture of the breed has.
void check_shipped_forearm(const Files& files, const Drawing& forearm,
                           const std::vector<PatchPixel>& patch) {
    const std::uint8_t blue = forearm.pixels.at(patch.at(0).at);
    for (const PatchPixel& pixel : patch) {
        check(forearm.pixels.at(pixel.at) == blue && pixel.colour != blue,
              "the patch has one colour and loses it");
    }
    std::size_t in_breed = 0;
    for (const auto& [name, drawings] : files) {
        for (const Drawing& drawing : drawings) {
            if (name[3] == '5') {
                in_breed += static_cast<std::size_t>(
                    std::count(drawing.pixels.begin(), drawing.pixels.end(),
                               blue));
            }
        }
    }
    check(in_breed == 2 * 6, "the breed has this colour there only");
}

// How many pixels on a shut eyelid the same head with the eyes open has, too.
std::size_t shipped_open_eye_pixels(const Drawing& shut, const Drawing& open,
                                    const std::vector<PatchPixel>& patch) {
    const auto [left, top] = best_place(shut, open);
    std::size_t in_both = 0;
    for (const PatchPixel& pixel : patch) {
        const int x = static_cast<int>(pixel.at) % shut.width;
        const int y = static_cast<int>(pixel.at) / shut.width;
        const std::uint8_t before = shut.pixels.at(pixel.at);
        check(pixel.colour != before, "the lid has another colour there");
        in_both += pixel_at(open, x + left, y + top) == before;
    }
    return in_both;
}

// The senile female Ron Norn's angry face with the eyes shut: the child's
// eyelids, where the child's two pictures differ, and all the rest her own.
void check_shipped_angry_face(const Files& files, const Drawing& aged) {
    const Drawing& child_open = files.at("A416").at(12);
    const Drawing& child_shut = files.at("A416").at(25);
    const Drawing& own_open = files.at("A466").at(12);
    check(files.at("A466").at(25).pixels == child_shut.pixels,
          "her picture is the child's");
    for (std::size_t at = 0; at < aged.pixels.size(); ++at) {
        const bool lid = child_shut.pixels.at(at) != child_open.pixels.at(at);
        check(aged.pixels.at(at) == (lid ? child_shut : own_open).pixels.at(at),
              "the child's eyelids on her own face");
    }
}

// A pixel in a female Ron Norn's eye is the only one of its colour in the
// picture.  The male of the same age has it in his.  It gets another colour of
// the picture, or goes where it is at the edge.
void check_shipped_eye_colour(const Drawing& female, const Drawing& male,
                              const std::vector<PatchPixel>& patch) {
    const std::uint8_t green = female.pixels.at(patch.at(0).at);
    const int x = static_cast<int>(patch.at(0).at) % female.width;
    const int y = static_cast<int>(patch.at(0).at) / female.width;
    const bool at_edge =
        pixel_at(female, x - 1, y) == 0 || pixel_at(female, x + 1, y) == 0;
    const std::uint8_t colour = patch.at(0).colour;
    check(at_edge ? colour == 0
                  : colour != green &&
                        std::count(female.pixels.begin(), female.pixels.end(),
                                   colour) != 0,
          "a colour of the picture, or nothing at its edge");
    check(patch.size() == 1 &&
              std::count(female.pixels.begin(), female.pixels.end(), green) ==
                  1 &&
              std::count(male.pixels.begin(), male.pixels.end(), green) != 0,
          "the male's green");
}

// Which of them get single pixels out of another one.
void check_shipped_patches(const Files& files) {
    // The pixels by row, file and picture.
    std::map<int, std::map<std::string, std::map<std::size_t, std::size_t>>>
        counts;
    // By row the pictures with its pixels, as the hash of their hashes.
    std::map<int, std::uint32_t> hashes;
    std::size_t open_eye = 0;
    for (const auto& [name, drawings] : files) {
        for (std::size_t number = 0; number < drawings.size(); ++number) {
            const Drawing& before = drawings[number];
            std::map<int, Drawing> by_row;
            for (const PatchedPicture* const patched : find_patched_pictures(
                     kPatchRows, file_id(name), before.pixels.data(),
                     before.width, before.height)) {
                const Drawing& source =
                    picture_of(files, patched->file, patched->number);
                const std::vector<PatchPixel> patch = picture_patch(
                    *patched, before.pixels.data(), before.width,
                    before.height, source.pixels.data(), source.width,
                    source.height);
                counts[patched->row][name][number] += patch.size();
                Drawing& with_row =
                    by_row.try_emplace(patched->row, before).first->second;
                with_row = with_patch(with_row, patch);
                if (patched->row == 125) {
                    check_shipped_forearm(files, before, patch);
                } else if (patched->row == 126) {
                    open_eye += shipped_open_eye_pixels(
                        before, drawings.at(number - kEyesShut), patch);
                } else if (patched->row == 128) {
                    check_shipped_eye_colour(
                        before, files.at("A0" + name.substr(2)).at(number),
                        patch);
                } else if (patched->row == 123 || patched->row == 124) {
                    check_shipped_filling(files, name, number, source, patch);
                }
            }
            if (by_row.count(120) != 0) {
                check_shipped_arm(
                    by_row.at(120),
                    files.at("I" + name.substr(1)).at(number - 4));
            }
            for (const auto& [row, drawing] : by_row) {
                std::uint32_t& hash = hashes[row];
                hash = (hash ^ hash_of(drawing)) * 0x01000193;
            }
            if (name == "A466" && number == 25) {
                check_shipped_angry_face(files, by_row.at(127));
            }
        }
    }
    check(counts == decltype(counts){
                        {120, {{"K411", {{5, 13}, {6, 18}, {7, 13}}}}},
                        {123,
                         {{"A003",
                           {{0, 13}, {1, 18}, {2, 16}, {3, 17}, {4, 13},
                            {5, 18}, {6, 16}, {7, 17}, {16, 1}, {20, 1}}}}},
                        {124, {{"F424", {{9, 9}}}}},
                        {125, {{"J415", {{9, 6}}}, {"J465", {{9, 6}}}}},
                        {126,
                         {{"A002", {{16, 1}, {20, 1}}},
                          {"A003", {{16, 1}, {20, 1}}},
                          {"A006", {{16, 5}, {20, 5}, {24, 1}}},
                          {"A007", {{16, 1}, {20, 1}, {25, 1}}},
                          {"A016", {{16, 10}, {20, 10}, {25, 16}}},
                          {"A022", {{16, 1}, {20, 1}}},
                          {"A026", {{16, 3}, {20, 3}}},
                          {"A062", {{16, 1}, {20, 1}}},
                          {"A065", {{24, 1}}},
                          {"A066", {{16, 10}, {20, 10}}},
                          {"A402", {{16, 1}, {20, 1}}},
                          {"A406", {{16, 2}, {20, 2}}},
                          {"A426", {{16, 3}, {20, 3}}},
                          {"A466",
                           {{14, 20}, {15, 17}, {16, 12}, {18, 20}, {19, 17},
                            {20, 12}}}}},
                        {127, {{"A466", {{25, 159}}}}},
                        {128,
                         {{"A406", {{10, 1}}},
                          {"A416", {{10, 2}}},
                          {"A426", {{1, 1}, {3, 1}, {5, 1}, {7, 1}, {10, 2}}},
                          {"A466", {{10, 1}}}}}},
          "an upper arm gets 44 pixels in three views, ten heads 130, a thigh "
          "nine, a forearm six, 34 lids 195, a face 159 and eight heads ten");
    // The others are at the upper edge of six lids of Ron Norns that look up.
    check(open_eye == 183, "183 pixels on the lids are the open eye's");
    check(hashes == decltype(hashes){{120, 0xb3085170},
                                     {123, 0xb427fbdf},
                                     {124, 0x39cd1474},
                                     {125, 0x6a982358},
                                     {126, 0xe6ef247c},
                                     {127, 0xc5eab519},
                                     {128, 0xc861753e}},
          "each picture gets just the pixels that it should");
    for (const auto& [row, of_row] : counts) {
        std::size_t pictures = 0;
        std::size_t pixels = 0;
        for (const auto& [name, of_file] : of_row) {
            pictures += of_file.size();
            for (const auto& [number, count] : of_file) {
                pixels += count;
            }
        }
        std::printf("shipped pictures: %d get %d pixels by row %d\n",
                    static_cast<int>(pictures), static_cast<int>(pixels), row);
    }
}

} // namespace

int main(int argc, char** argv) {
    check_picture_with_edge();
    check_kept_galleries();
    check_missing_edge();
    check_edge_pieces();
    check_picture_patch();
    check_built_body();
    check_other_limbs();
    check_joined_edge();
    check_patched_pictures();
    check_shut_eyes();
    check_angry_face();
    check_eye_colours();
    check_drawn_area();
    check_whole_creature();
    check_walk();
    if (argc > 1) {
        const Files files =
            read_files(std::filesystem::path(argv[1]) / "Images");
        check_shipped_pictures(files);
        check_shipped_patches(files);
    }
    std::printf("picture edges: PASS\n");
}
