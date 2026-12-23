// display/spinning_top and the file layer that uses it
// (application/s32_sprite_files): row 107's repair of the spinning top.
//
//   c1_spinning_top_test [<game folder> [<repaired file to write>]]
//
// Without an argument it needs no game files.  With a game folder it checks
// the defect itself, that stop.spr is the only sprite file that has it, and
// the repaired pictures.
#include "application/s32_sprite_files.hpp"
#include "common/compat.hpp"
#include "display/spinning_top.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace display = creatures1::display;
namespace application = creatures1::application;
using Bytes = std::vector<std::uint8_t>;

namespace {

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what);
        std::exit(1);
    }
}

Bytes read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(in)), {});
}

void write_file(const std::filesystem::path& path, const Bytes& bytes) {
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
}

// Reads a file through the layer, both ways the game does.
Bytes read_through(application::S32SpriteFileBackend& layer,
                   const std::filesystem::path& file) {
    const std::string path = file.string();
    Bytes whole;
    check(layer.read_binary_file(path, whole), "the file reads");
    Bytes bytes(whole.size());
    auto open = layer.open_for_read(path);
    check(open != nullptr && open->read_exact(bytes.data(), bytes.size()) &&
              bytes == whole,
          "both ways of reading agree");
    return whole;
}

void other_files() {
    check(display::is_spinning_top_file("stop.spr") &&
              display::is_spinning_top_file("STOP.SPR"),
          "the name, in any case");
    check(!display::is_spinning_top_file("") &&
              !display::is_spinning_top_file("top.spr") &&
              !display::is_spinning_top_file("stop.s32") &&
              !display::is_spinning_top_file("stop.spr2"),
          "other names");
    for (const std::size_t size : {0u, 2u, 15633u, 15634u, 15635u}) {
        Bytes spr(size, 57);
        const Bytes before = spr;
        check(!display::repair_spinning_top(spr) && spr == before,
              "other content is left alone, also at the shipped size");
    }

    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "c1_spinning_top_test";
    std::filesystem::create_directories(folder);
    const Bytes redrawn(15634, 57);
    write_file(folder / "stop.spr", redrawn);
    application::StandardResourceFileBackend disk;
    application::S32SpriteFileBackend layer(disk);
    check(read_through(layer, folder / "stop.spr") == redrawn,
          "other art named stop.spr is read as it is");
    std::filesystem::remove_all(folder);
}

struct Picture {
    int width, height;
    const std::uint8_t* pixels;
    std::uint8_t at(int x, int y) const { return pixels[y * width + x]; }
};

std::uint32_t little_endian(const std::uint8_t* bytes, int count) {
    std::uint32_t value = 0;
    for (int i = 0; i < count; ++i) value |= std::uint32_t{bytes[i]} << (8 * i);
    return value;
}

// The pictures of a .spr that are not empty; none if the file is damaged.
std::vector<Picture> pictures(const Bytes& spr) {
    std::vector<Picture> all;
    if (spr.size() < 2) return all;
    const std::size_t count = little_endian(spr.data(), 2);
    if (2 + count * 8 > spr.size()) return all;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint8_t* record = spr.data() + 2 + i * 8;
        const std::size_t offset = little_endian(record, 4);
        const Picture picture{static_cast<int>(little_endian(record + 4, 2)),
                              static_cast<int>(little_endian(record + 6, 2)),
                              spr.data() + offset};
        const std::size_t size =
            static_cast<std::size_t>(picture.width) * picture.height;
        if (size == 0) continue;
        if (offset + size > spr.size()) return {};
        all.push_back(picture);
    }
    return all;
}

// Whether every third line (row or column), counted from the second or from
// the third, is an exact copy of the one before it.
template <typename Same>
bool every_third_repeats(int lines, Same same) {
    for (const int first : {1, 2}) {
        int line = first;
        while (line < lines && same(line, line - 1)) line += 3;
        if (line >= lines) return true;
    }
    return false;
}

bool enlarged_by_repeating(const Picture& p) {
    return p.width % 3 == 0 && p.height % 3 == 0 &&
           every_third_repeats(p.height,
                               [&](int one, int other) {
                                   for (int x = 0; x < p.width; ++x)
                                       if (p.at(x, one) != p.at(x, other))
                                           return false;
                                   return true;
                               }) &&
           every_third_repeats(p.width, [&](int one, int other) {
               for (int y = 0; y < p.height; ++y)
                   if (p.at(one, y) != p.at(other, y)) return false;
               return true;
           });
}

// The top at rest is symmetrical in the shipped picture; the repaired one
// keeps its middle, its width and the row it stands on.
void picture_at_rest(const Picture& before, const Picture& after) {
    struct Extent {
        int middle, width, lowest;  // middle: left edge + right edge
        bool operator==(const Extent& other) const {
            return middle == other.middle && width == other.width &&
                   lowest == other.lowest;
        }
    };
    const auto extent = [](const Picture& p) {
        Extent found{-1, 0, 0};
        for (int y = 0; y < p.height; ++y) {
            int left = 0, right = p.width - 1;
            while (left < p.width && p.at(left, y) == 0) ++left;
            while (right >= left && p.at(right, y) == 0) --right;
            if (right < left) continue;
            check(found.middle < 0 || left + right == found.middle,
                  "the top at rest is symmetrical");
            found = {left + right, std::max(found.width, right - left + 1), y};
        }
        return found;
    };
    check(extent(before) == extent(after),
          "same middle, same width, same floor");
}

void game_folder(const std::filesystem::path& root, const char* output) {
    int files = 0;
    std::filesystem::path top;
    for (const auto& entry :
         std::filesystem::directory_iterator(root / "Images")) {
        Bytes spr = read_file(entry.path());
        ++files;
        const std::vector<Picture> all = pictures(spr);
        if (!all.empty() &&
            std::all_of(all.begin(), all.end(), enlarged_by_repeating)) {
            check(display::is_spinning_top_file(
                      entry.path().filename().string()),
                  "only the spinning top is enlarged by repeating lines");
            check(all.size() == 9, "in all of its nine pictures");
            top = entry.path();
        } else {
            const Bytes before = spr;
            check(!display::repair_spinning_top(spr) && spr == before,
                  "no other file is repaired");
        }
    }
    check(!top.empty(), "the shipped stop.spr is there");

    const Bytes shipped = read_file(top);
    Bytes repaired = shipped;
    check(display::repair_spinning_top(repaired), "it is repaired");
    check(std::equal(shipped.begin(), shipped.begin() + 82, repaired.begin()),
          "the frame table is unchanged");
    const std::vector<Picture> before = pictures(shipped);
    const std::vector<Picture> after = pictures(repaired);
    for (std::size_t i = 0; i < before.size(); ++i) {
        const bool same = std::equal(before[i].pixels,
                                     before[i].pixels + 36 * 48,
                                     after[i].pixels);
        check(same == (i == 8), "the eight pictures the scripts show change");
        check(i == 8 || !enlarged_by_repeating(after[i]),
              "and no longer repeat lines");
    }
    picture_at_rest(before[0], after[0]);

    application::StandardResourceFileBackend disk;
    application::S32SpriteFileBackend layer(disk);
    check(read_through(layer, top) == (LC_FIX(107) ? repaired : shipped),
          "row 107 decides");
#if defined(LC_COMPAT_RUNTIME)
    creatures1::common::set_compat_fixed(107, false);
    check(read_through(layer, top) == shipped, "switched off while running");
    creatures1::common::set_compat_fixed(107, true);
    check(read_through(layer, top) == repaired, "and on again");
#endif
    check(read_file(top) == shipped, "the file on disk is not changed");
    if (output != nullptr) write_file(output, repaired);
    std::printf("game folder: %d files, PASS\n", files);
}

} // namespace

int main(int argc, char** argv) {
    other_files();
    if (argc > 1) game_folder(argv[1], argc > 2 ? argv[2] : nullptr);
    std::puts("spinning top: PASS");
    return 0;
}
