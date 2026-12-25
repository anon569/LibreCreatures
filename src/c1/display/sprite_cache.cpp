#include "sprite_cache.hpp"

#include "../common/compat.hpp"

#include "image.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <string>

namespace creatures1::display {

namespace {

std::string path_with_sprite_file(std::string_view directory,
                                  SpriteFileId file_id) {
    std::string path(directory);
    path.append(sprite_file_name(file_id));
    return path;
}

void write_little_endian_u16(std::uint8_t* destination,
                             std::uint16_t value) {
    destination[0] = static_cast<std::uint8_t>(value);
    destination[1] = static_cast<std::uint8_t>(value >> 8U);
}

void write_little_endian_u32(std::uint8_t* destination,
                             std::uint32_t value) {
    destination[0] = static_cast<std::uint8_t>(value);
    destination[1] = static_cast<std::uint8_t>(value >> 8U);
    destination[2] = static_cast<std::uint8_t>(value >> 16U);
    destination[3] = static_cast<std::uint8_t>(value >> 24U);
}

} // namespace

std::string sprite_file_name(SpriteFileId file_id) {
    std::string filename;
    filename.reserve(8);
    filename.push_back(static_cast<char>(file_id & 0xffU));
    filename.push_back(static_cast<char>((file_id >> 8U) & 0xffU));
    filename.push_back(static_cast<char>((file_id >> 16U) & 0xffU));
    filename.push_back(static_cast<char>((file_id >> 24U) & 0xffU));
    filename.append(".spr");
    return filename;
}

std::string sprite_index_path(std::string_view directory,
                              SpriteFileId file_id) {
    return path_with_sprite_file(directory, file_id);
}

SpriteIndexWriter::SpriteIndexWriter(SpriteIndexOutputFile& output,
                                     std::uint32_t expected_frame_count)
    : output_(output), expected_frame_count_(expected_frame_count) {}

bool SpriteIndexWriter::begin() {
    if (started_ || expected_frame_count_ >
                         (std::numeric_limits<std::size_t>::max() - 2U) /
                             kRecordSize ||
        expected_frame_count_ > 0xffffU) {
        return false;
    }

    // LibreCreatures deviation: Skeleton::LoadGenome @0043c800 writes the
    // frame table with two bytes more than it has (frame count * 8 + 2),
    // and those two bytes are unset heap memory.  Its records give the
    // image offsets without them, so the original reads every body image
    // two bytes early (row 83).  Native mode writes the two bytes as zeros.
    const std::size_t table_size =
        static_cast<std::size_t>(expected_frame_count_) * kRecordSize +
        (LC_FIX(83) ? 0U : 2U);
    table_bytes_.assign(table_size, 0);

    std::array<std::uint8_t, 2> initial_frame_count{};
    output_.write(initial_frame_count.data(), initial_frame_count.size());
    if (!table_bytes_.empty()) {
        output_.write(table_bytes_.data(), table_bytes_.size());
    }
    started_ = true;
    return true;
}

bool SpriteIndexWriter::append_frame(std::uint16_t width,
                                     std::uint16_t height,
                                     const std::uint8_t* pixels,
                                     std::size_t pixel_byte_count) {
    if (!started_ || frame_count_ >= expected_frame_count_ ||
        (pixel_byte_count != 0 && pixels == nullptr) ||
        pixel_byte_count > std::numeric_limits<std::uint32_t>::max() -
                                pixel_byte_count_ ||
        pixel_byte_count_ >
            std::numeric_limits<std::uint32_t>::max() -
                (2U + expected_frame_count_ * static_cast<std::uint32_t>(kRecordSize))) {
        return false;
    }

    const std::uint32_t record_offset =
        2U + expected_frame_count_ * static_cast<std::uint32_t>(kRecordSize) +
        pixel_byte_count_;
    std::uint8_t* record = table_bytes_.data() +
                           static_cast<std::size_t>(frame_count_) * kRecordSize;
    write_little_endian_u32(record, record_offset);
    write_little_endian_u16(record + 4, width);
    write_little_endian_u16(record + 6, height);

    if (pixel_byte_count != 0) {
        output_.write(pixels, pixel_byte_count);
    }
    pixel_byte_count_ += static_cast<std::uint32_t>(pixel_byte_count);
    ++frame_count_;
    return true;
}

bool SpriteIndexWriter::append_gallery_frames(
    Gallery& gallery,
    const PaletteRemapTable& palette,
    PixelCacheState& cache,
    SpriteFileCache& sprite_files,
    const SpriteFileSearchPaths& paths,
    BinaryResourceFileSystem& files,
    const std::vector<std::uint32_t>* background_repair_frames,
    void (*clean_picture)(std::uint8_t* pixels, int width, int height)) {
    if (!started_ || gallery.image_count > expected_frame_count_ - frame_count_ ||
        (gallery.image_count != 0 && gallery.images == nullptr)) {
        return false;
    }

    for (std::uint32_t image_index = 0; image_index < gallery.image_count;
         ++image_index) {
        Image& image = gallery.images[image_index];
        if (background_repair_frames != nullptr &&
            std::find(background_repair_frames->begin(),
                      background_repair_frames->end(),
                      image_index) != background_repair_frames->end()) {
            std::uint8_t* raw =
                image.get_pixel_data(cache, sprite_files, paths, files);
            // The remap below marks the pixels changed.
            clear_opaque_black_background(raw, image.width(), image.height());
        }
        if (clean_picture != nullptr) {
            clean_picture(image.get_pixel_data(cache, sprite_files, paths, files),
                          image.width(), image.height());
        }
        if (!image.remap_palette_indices(palette, cache, sprite_files, paths,
                                         files)) {
            return false;
        }

        const int width = image.width();
        const int height = image.height();
        if (width < 0 || height < 0 ||
            width > std::numeric_limits<std::uint16_t>::max() ||
            height > std::numeric_limits<std::uint16_t>::max()) {
            return false;
        }

        if (width != 0 &&
            static_cast<std::size_t>(height) >
                std::numeric_limits<std::size_t>::max() /
                    static_cast<std::size_t>(width)) {
            return false;
        }
        const std::size_t pixel_count =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        const std::uint8_t* pixels =
            image.get_pixel_data(cache, sprite_files, paths, files);
        if (pixels == nullptr && pixel_count != 0) {
            return false;
        }
        if (!append_frame(static_cast<std::uint16_t>(width),
                          static_cast<std::uint16_t>(height), pixels,
                          pixel_count)) {
            return false;
        }
    }
    return true;
}

namespace {

// Marks in `region` the pixels of `colour` joined (side by side) to a
// transparent pixel or to the frame edge; returns how many.
std::size_t mark_background(const std::uint8_t* pixels, std::size_t w,
                            std::size_t h, std::uint8_t colour,
                            std::vector<std::uint8_t>& region) {
    region.assign(w * h, 0);
    std::vector<std::size_t> pending;
    for (std::size_t y = 0; y < h; ++y) {
        for (std::size_t x = 0; x < w; ++x) {
            const std::size_t at = y * w + x;
            if (pixels[at] != colour) {
                continue;
            }
            const bool edge = x == 0 || y == 0 || x + 1 == w || y + 1 == h;
            const bool beside_clear =
                (x > 0 && pixels[at - 1] == 0) ||
                (x + 1 < w && pixels[at + 1] == 0) ||
                (y > 0 && pixels[at - w] == 0) ||
                (y + 1 < h && pixels[at + w] == 0);
            if (edge || beside_clear) {
                region[at] = 1;
                pending.push_back(at);
            }
        }
    }
    std::size_t count = pending.size();
    while (!pending.empty()) {
        const std::size_t at = pending.back();
        pending.pop_back();
        const std::size_t x = at % w;
        const std::size_t y = at / w;
        const std::size_t next[4] = {x > 0 ? at - 1 : at, x + 1 < w ? at + 1 : at,
                                     y > 0 ? at - w : at, y + 1 < h ? at + w : at};
        for (const std::size_t n : next) {
            if (n != at && region[n] == 0 && pixels[n] == colour) {
                region[n] = 1;
                pending.push_back(n);
                ++count;
            }
        }
    }
    return count;
}

} // namespace

bool clear_opaque_black_background(std::uint8_t* pixels, int width,
                                   int height) {
    if (pixels == nullptr || width <= 0 || height <= 0) {
        return false;
    }
    const std::size_t w = static_cast<std::size_t>(width);
    const std::size_t h = static_cast<std::size_t>(height);
    std::vector<std::uint8_t> region;
    if (mark_background(pixels, w, h, kOpaqueBlackPaletteIndex, region) * 4 <
        w * h) {
        return false;
    }
    for (std::size_t at = 0; at < w * h; ++at) {
        if (region[at] != 0) {
            pixels[at] = 0;
        }
    }
    return true;
}

bool has_opaque_background(const std::uint8_t* pixels, int width,
                           int height) {
    if (pixels == nullptr || width <= 0 || height <= 0) {
        return false;
    }
    const std::size_t w = static_cast<std::size_t>(width);
    const std::size_t h = static_cast<std::size_t>(height);
    // Every colour on the edge or beside a transparent pixel is a candidate.
    std::array<bool, 256> candidate{};
    for (std::size_t y = 0; y < h; ++y) {
        for (std::size_t x = 0; x < w; ++x) {
            const std::size_t at = y * w + x;
            const bool edge = x == 0 || y == 0 || x + 1 == w || y + 1 == h;
            const bool beside_clear =
                (x > 0 && pixels[at - 1] == 0) ||
                (x + 1 < w && pixels[at + 1] == 0) ||
                (y > 0 && pixels[at - w] == 0) ||
                (y + 1 < h && pixels[at + w] == 0);
            if (pixels[at] != 0 && (edge || beside_clear)) {
                candidate[pixels[at]] = true;
            }
        }
    }
    std::vector<std::uint8_t> region;
    for (int colour = 1; colour < 256; ++colour) {
        if (candidate[colour] &&
            mark_background(pixels, w, h, static_cast<std::uint8_t>(colour),
                            region) * 4 >= w * h) {
            return true;
        }
    }
    return false;
}

bool SpriteIndexWriter::finish() {
    if (!started_ || frame_count_ != expected_frame_count_ ||
        !output_.seek_from_beginning()) {
        return false;
    }

    std::array<std::uint8_t, 2> final_frame_count{};
    write_little_endian_u16(final_frame_count.data(),
                            static_cast<std::uint16_t>(frame_count_));
    output_.write(final_frame_count.data(), final_frame_count.size());
    if (!table_bytes_.empty()) {
        output_.write(table_bytes_.data(), table_bytes_.size());
    }
    output_.close();
    return true;
}

BinaryResourceFile* SpriteFileCache::acquire(
    SpriteFileId file_id,
    const SpriteFileSearchPaths& paths,
    BinaryResourceFileSystem& files) {
    const auto existing = index_.find(file_id);
    if (existing != index_.end()) {
        Entry& entry = entries_[existing->second];
        if (entry.file) {
            entry.lru_stamp = ++access_stamp_;
            return entry.file.get();
        }
        index_.erase(existing);
    }

    Entry* selected = &entries_.front();
    std::size_t selected_index = 0;
    for (Entry& entry : entries_) {
        if (!entry.file || (selected->file && entry.lru_stamp < selected->lru_stamp)) {
            selected = &entry;
            selected_index = static_cast<std::size_t>(&entry - entries_.data());
        }
    }

    if (selected->file) {
        index_.erase(selected->file_id);
    }
    selected->file.reset();
    selected->file_id = file_id;
    selected->lru_stamp = 0;

    std::unique_ptr<BinaryResourceFile> file = files.open_for_read(
        path_with_sprite_file(paths.secondary_image_directory, file_id));
    if (!file) {
        file = files.open_for_read(
            path_with_sprite_file(paths.primary_image_directory, file_id));
    }
    if (!file) {
        return nullptr;
    }

    selected->file = std::move(file);
    selected->lru_stamp = ++access_stamp_;
    index_[file_id] = selected_index;
    return selected->file.get();
}

void SpriteFileCache::clear() {
    for (Entry& entry : entries_) {
        entry.file.reset();
        entry.file_id = 0;
        entry.lru_stamp = 0;
    }
    index_.clear();
    access_stamp_ = 0;
}

} // namespace creatures1::display
