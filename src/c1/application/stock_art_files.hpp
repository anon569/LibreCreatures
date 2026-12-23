#pragma once

#include "resource_hosts.hpp"

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace creatures1::application {

// LibreCreatures deviation (original-bugs.md row 107): a file layer in front
// of the disk that answers for the shipped stop.spr, the spinning top, with
// its uneven pictures repaired (display/spinning_top).  Every other file,
// and a stop.spr that is not byte for byte the shipped one, is read from
// the layer below as it is.  The file on disk is never changed.
//
// The row is tested on every read, so Options > LibreFixes takes effect the
// next time the pictures are read.  neorender does the same inside its .s32
// file layer (S32SpriteFileBackend).
class StockArtFileBackend final : public ResourceFileBackend {
public:
    explicit StockArtFileBackend(ResourceFileBackend& files);

    std::unique_ptr<ResourceReadFile> open_for_read(
        std::string_view path) override;
    std::unique_ptr<ResourceWriteFile> open_for_create(
        std::string_view path) override;
    bool regular_file_exists(std::string_view path) const override;
    bool read_binary_file(std::string_view path,
                          std::vector<std::uint8_t>& bytes) const override;
    bool read_text_file(std::string_view path,
                        std::string& text) const override;

private:
    using Repaired = std::shared_ptr<const std::vector<std::uint8_t>>;

    // The repaired copy of `path`, or null when the file is to be read as it
    // is: another file, row 107 off, or other art.
    Repaired repaired_spr(std::string_view path) const;

    ResourceFileBackend& files_;
    // Each stop.spr read, repaired; null for other art, so it is tried once.
    mutable std::map<std::string, Repaired> repaired_;
};

} // namespace creatures1::application
