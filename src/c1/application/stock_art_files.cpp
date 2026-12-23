#include "stock_art_files.hpp"

#include "../common/compat.hpp"
#include "../display/spinning_top.hpp"

#include <algorithm>
#include <cstring>

namespace creatures1::application {
namespace {

std::size_t name_start(std::string_view path) {
    const std::size_t separator = path.find_last_of("\\/");
    return separator == std::string_view::npos ? 0 : separator + 1;
}

class MemoryReadFile final : public ResourceReadFile {
public:
    explicit MemoryReadFile(
        std::shared_ptr<const std::vector<std::uint8_t>> bytes)
        : bytes_(std::move(bytes)) {}

    bool seek_from_beginning(std::uint32_t byte_offset) override {
        if (byte_offset > bytes_->size()) {
            return false;
        }
        position_ = byte_offset;
        return true;
    }

    bool read_exact(std::uint8_t* destination,
                    std::size_t byte_count) override {
        if (byte_count > bytes_->size() - position_) {
            return false;
        }
        if (byte_count != 0) {
            std::memcpy(destination, bytes_->data() + position_, byte_count);
        }
        position_ += byte_count;
        return true;
    }

private:
    std::shared_ptr<const std::vector<std::uint8_t>> bytes_;
    std::size_t position_ = 0;
};

} // namespace

StockArtFileBackend::StockArtFileBackend(ResourceFileBackend& files)
    : files_(files) {}

StockArtFileBackend::Repaired StockArtFileBackend::repaired_spr(
    std::string_view path) const {
    if (!LC_FIX(107) ||
        !display::is_spinning_top_file(path.substr(name_start(path)))) {
        return nullptr;
    }
    const std::string key(path);
    if (const auto found = repaired_.find(key); found != repaired_.end()) {
        return found->second;
    }
    auto spr = std::make_shared<std::vector<std::uint8_t>>();
    if (!files_.read_binary_file(path, *spr)) {
        return nullptr;
    }
    Repaired repaired;
    if (display::repair_spinning_top(*spr)) {
        repaired = std::move(spr);
    }
    repaired_[key] = repaired;
    return repaired;
}

std::unique_ptr<ResourceReadFile> StockArtFileBackend::open_for_read(
    std::string_view path) {
    if (Repaired spr = repaired_spr(path)) {
        return std::make_unique<MemoryReadFile>(std::move(spr));
    }
    return files_.open_for_read(path);
}

std::unique_ptr<ResourceWriteFile> StockArtFileBackend::open_for_create(
    std::string_view path) {
    // A file written here is no longer the one that was repaired.
    repaired_.erase(std::string(path));
    return files_.open_for_create(path);
}

bool StockArtFileBackend::regular_file_exists(std::string_view path) const {
    return files_.regular_file_exists(path);
}

bool StockArtFileBackend::read_binary_file(
    std::string_view path, std::vector<std::uint8_t>& bytes) const {
    if (Repaired spr = repaired_spr(path)) {
        bytes = *spr;
        return true;
    }
    return files_.read_binary_file(path, bytes);
}

bool StockArtFileBackend::read_text_file(std::string_view path,
                                         std::string& text) const {
    return files_.read_text_file(path, text);
}

} // namespace creatures1::application
