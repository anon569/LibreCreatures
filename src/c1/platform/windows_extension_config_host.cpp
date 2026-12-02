#include "windows_extension_config_host.hpp"

#include "../common/extensions.hpp"

#include "windows_prelude.hpp"

#include <fstream>
#include <iterator>
#include <string>

namespace creatures1::platform {

// Beside the running exe, like librefixes.ini.
std::string extension_config_path() {
    char module_path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, module_path, MAX_PATH);
    std::string path(module_path);
    const std::size_t separator = path.find_last_of('\\');
    path = separator == std::string::npos ? std::string()
                                          : path.substr(0, separator + 1);
    return path + "libreextensions.ini";
}

// Always written from the live table, so a stale or hand-edited file heals
// the same way librefixes.ini does.
void write_extension_config(const std::string& path) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return;
    }
    file << creatures1::common::format_extension_config();
}

void load_extension_config() {
    const std::string path = extension_config_path();
    bool complete = false;
    {
        std::ifstream file(path, std::ios::binary);
        if (file) {
            const std::string text((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
            complete = creatures1::common::apply_extension_config(text);
        }
    }
    if (!complete) {
        write_extension_config(path);
    }
    creatures1::common::apply_extension_rows_override();
}

}  // namespace creatures1::platform
