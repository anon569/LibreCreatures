#pragma once

#include <string>

namespace creatures1::platform {

// libreextensions.ini beside the running exe: the player's extension
// switches (docs/extensions.md).  load_extension_config() reads it into the
// live table (common/extensions.hpp), rewrites it when a row or setting is
// missing or invalid (writing a default one on first run), then applies the
// lab's C1_EXT_ROWS on top.  Start-up calls it once, after librefixes.ini;
// Options > LibreExtensions (windows_extensions_dialog.cpp) rewrites it.
std::string extension_config_path();
void load_extension_config();
void write_extension_config(const std::string& path);

}  // namespace creatures1::platform
