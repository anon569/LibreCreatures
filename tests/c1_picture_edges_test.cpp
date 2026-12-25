// A column or row of pixels that is drawn beside a picture (display/image):
// how the two are drawn, and that nothing else knows of it.
#include "display/gallery.hpp"
#include "display/image.hpp"
#include "world/geometry.hpp"
#include "world/runtime.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using namespace creatures1;
using display::ImageEdge;
using Side = display::ImageEdge::Side;
using Pixels = std::vector<std::uint8_t>;

namespace {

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

// The game's folders in memory: Own\ is the world's, Images\ the game's.
class Disk final : public display::BinaryResourceFileSystem,
                   public display::GalleryHost {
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

} // namespace

int main() {
    check_picture_with_edge();
    check_kept_galleries();
    std::printf("picture edges: PASS\n");
}
