#include "extensions.hpp"

#include <array>
#include <bitset>
#include <cstdlib>
#include <map>
#include <string>

namespace creatures1::common {

namespace {

constexpr int kRowLimit = 128;

// docs/extensions.md, one entry per row with an LC_EXT_<row> above.
constexpr std::array<ExtensionCatalogEntry, 14> kCatalog{{
    {1, "speech: the urge to speak", "Creatures: speech",
     ExtensionTier::default_on},
    {2, "speech: sentences from the creature's state", "Creatures: speech",
     ExtensionTier::default_on},
    {3, "speech: answers to the player", "Creatures: speech",
     ExtensionTier::default_on},
    {4, "speech: words addressed to another creature", "Creatures: speech",
     ExtensionTier::default_on},
    {5, "speech: conversations between creatures", "Creatures: speech",
     ExtensionTier::default_on},
    {6, "speech: requests to other creatures", "Creatures: speech",
     ExtensionTier::default_off},
    {7, "speech: praise shapes pronunciation", "Creatures: speech",
     ExtensionTier::default_on},
    {8, "speech: parents teach their young", "Creatures: speech",
     ExtensionTier::default_on},
    {9, "speech: creatures learn each other's names", "Creatures: speech",
     ExtensionTier::default_on},
    {10, "speech: inherited talkativeness", "Creatures: speech",
     ExtensionTier::default_on},
    {11, "speech: a second page of words on the learning computer",
     "Creatures: speech", ExtensionTier::default_on},
    {12, "speech: creatures remember what happened and tell it later",
     "Creatures: speech", ExtensionTier::default_off},
    {13, "speech: sleeping creatures think words from their day",
     "Creatures: speech", ExtensionTier::default_on},
    {14, "speech: bubbles stay up long enough to read", "Creatures: speech",
     ExtensionTier::default_on},
}};

constexpr std::array<ExtensionSettingEntry, 1> kSettings{{
    {"SpeechTalkativeness", 1, 0, 2,
     "speech (row 1): how readily creatures speak: 0 quiet, 1 normal, "
     "2 chatty",
     "speech: how readily creatures speak", "quiet|normal|chatty"},
}};

// What the functions below read: the two tables above, or a test's own
// (use_extension_catalog_for_testing).
ExtensionList<ExtensionCatalogEntry> g_catalog{kCatalog.data(),
                                               kCatalog.size()};
ExtensionList<ExtensionSettingEntry> g_settings{kSettings.data(),
                                               kSettings.size()};

struct Table {
    std::bitset<kRowLimit> enabled;
    std::map<std::string, int, std::less<>> settings;
};

void set_defaults(Table& table) {
    table.enabled.reset();
    for (const ExtensionCatalogEntry& entry : g_catalog) {
        table.enabled.set(static_cast<std::size_t>(entry.row),
                          entry.tier == ExtensionTier::default_on);
    }
    table.settings.clear();
    for (const ExtensionSettingEntry& entry : g_settings) {
        table.settings[entry.key] = entry.default_value;
    }
}

bool in_catalog(int row) {
    return find_extension_catalog_entry(row) != nullptr;
}

void apply_rows_setting(Table& table, const char* setting) {
    if (setting == nullptr) {
        return;
    }
    const std::string text(setting);
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t comma = text.find(',', start);
        const std::string item = text.substr(
            start, comma == std::string::npos ? std::string::npos
                                              : comma - start);
        if (item == "none" || item == "all") {
            for (const ExtensionCatalogEntry& entry : g_catalog) {
                table.enabled.set(static_cast<std::size_t>(entry.row),
                                  item == "all");
            }
        } else if (!item.empty()) {
            const bool off = item[0] == '-';
            const int row = std::atoi(item.c_str() + (off ? 1 : 0));
            if (in_catalog(row)) {
                table.enabled.set(static_cast<std::size_t>(row), !off);
            }
        }
        if (comma == std::string::npos) {
            break;
        }
        start = comma + 1;
    }
}

Table& table() {
    static Table value = [] {
        Table initial;
        set_defaults(initial);
        apply_rows_setting(initial, std::getenv("C1_EXT_ROWS"));
        return initial;
    }();
    return value;
}

std::string_view trim(std::string_view text) {
    while (!text.empty() &&
           (text.front() == ' ' || text.front() == '\t')) {
        text.remove_prefix(1);
    }
    while (!text.empty() &&
           (text.back() == ' ' || text.back() == '\t' ||
            text.back() == '\r')) {
        text.remove_suffix(1);
    }
    return text;
}

// A whole decimal number, optionally negative; false for anything else.
bool parse_int(std::string_view text, int& value) {
    text = trim(text);
    if (text.empty()) {
        return false;
    }
    bool negative = false;
    if (text.front() == '-') {
        negative = true;
        text.remove_prefix(1);
    }
    if (text.empty() || text.size() > 9) {
        return false;
    }
    int result = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        result = result * 10 + (c - '0');
    }
    value = negative ? -result : result;
    return true;
}

}  // namespace

ExtensionList<ExtensionCatalogEntry> extension_catalog() {
    return g_catalog;
}

const ExtensionCatalogEntry* find_extension_catalog_entry(int row) {
    for (const ExtensionCatalogEntry& entry : g_catalog) {
        if (entry.row == row) {
            return &entry;
        }
    }
    return nullptr;
}

ExtensionList<ExtensionSettingEntry> extension_settings() {
    return g_settings;
}

const ExtensionSettingEntry* find_extension_setting(std::string_view key) {
    for (const ExtensionSettingEntry& entry : g_settings) {
        if (key == entry.key) {
            return &entry;
        }
    }
    return nullptr;
}

std::string extension_setting_label(const ExtensionSettingEntry& entry) {
    return entry.label != nullptr ? entry.label : entry.key;
}

std::string extension_setting_value_name(const ExtensionSettingEntry& entry,
                                         int value) {
    if (entry.value_names != nullptr && value >= entry.minimum) {
        std::string_view names(entry.value_names);
        for (int index = entry.minimum; index < value; ++index) {
            const std::size_t bar = names.find('|');
            if (bar == std::string_view::npos) {
                names = std::string_view();
                break;
            }
            names.remove_prefix(bar + 1);
        }
        const std::string_view name = names.substr(0, names.find('|'));
        if (!name.empty()) {
            return std::string(name);
        }
    }
    return std::to_string(value);
}

bool extension_enabled(int row) {
    return row > 0 && row < kRowLimit &&
           table().enabled.test(static_cast<std::size_t>(row));
}

void set_extension_enabled(int row, bool enabled) {
    if (in_catalog(row)) {
        table().enabled.set(static_cast<std::size_t>(row), enabled);
    }
}

void reset_extensions_to_defaults() {
    set_defaults(table());
}

int extension_setting(std::string_view key) {
    const Table& live = table();
    const auto found = live.settings.find(key);
    return found == live.settings.end() ? 0 : found->second;
}

void set_extension_setting(std::string_view key, int value) {
    const ExtensionSettingEntry* entry = find_extension_setting(key);
    if (entry == nullptr) {
        return;
    }
    if (value < entry->minimum) {
        value = entry->minimum;
    } else if (value > entry->maximum) {
        value = entry->maximum;
    }
    table().settings[entry->key] = value;
}

bool apply_extension_config(std::string_view text) {
    std::bitset<kRowLimit> rows_seen;
    std::map<std::string, bool, std::less<>> settings_seen;
    bool complete = true;
    enum class Section { other, extensions, settings } section = Section::other;

    while (!text.empty()) {
        const std::size_t newline = text.find('\n');
        std::string_view line = trim(text.substr(0, newline));
        text.remove_prefix(newline == std::string_view::npos ? text.size()
                                                             : newline + 1);
        if (line.empty() || line.front() == ';' || line.front() == '#') {
            continue;
        }
        if (line.front() == '[') {
            section = line == "[Extensions]" ? Section::extensions
                      : line == "[Settings]" ? Section::settings
                                             : Section::other;
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            continue;
        }
        const std::string_view key = trim(line.substr(0, equals));
        int value = 0;
        const bool numeric = parse_int(line.substr(equals + 1), value);

        if (section == Section::extensions) {
            int row = 0;
            if (key.size() < 4 || key.substr(0, 3) != "Row" ||
                !parse_int(key.substr(3), row) || !in_catalog(row)) {
                continue;  // an older or newer build's row: left alone
            }
            if (!numeric || (value != 0 && value != 1)) {
                complete = false;
                continue;
            }
            set_extension_enabled(row, value != 0);
            rows_seen.set(static_cast<std::size_t>(row));
        } else if (section == Section::settings) {
            const ExtensionSettingEntry* entry = find_extension_setting(key);
            if (entry == nullptr) {
                continue;
            }
            if (!numeric || value < entry->minimum ||
                value > entry->maximum) {
                complete = false;
                continue;
            }
            set_extension_setting(key, value);
            settings_seen[entry->key] = true;
        }
    }

    for (const ExtensionCatalogEntry& entry : g_catalog) {
        if (!rows_seen.test(static_cast<std::size_t>(entry.row))) {
            complete = false;
        }
    }
    for (const ExtensionSettingEntry& entry : g_settings) {
        if (settings_seen.find(entry.key) == settings_seen.end()) {
            complete = false;
        }
    }
    return complete;
}

std::string format_extension_config() {
    std::string text =
        "; libreextensions.ini -- LibreCreatures' own extensions: behaviour "
        "the original\n"
        "; game never had (docs/extensions.md).  1 turns an extension on, 0 "
        "runs stock\n"
        "; LibreCreatures.  Saved worlds stay compatible either way.  A row "
        "or setting\n"
        "; missing here is added back at its recommended default.\n"
        "[Extensions]\n";
    for (const ExtensionCatalogEntry& entry : g_catalog) {
        text += "; " + std::to_string(entry.row) + ": " + entry.label +
                " (" + entry.category + ")\n";
        text += "Row" + std::to_string(entry.row) + "=" +
                (extension_enabled(entry.row) ? "1" : "0") + "\n";
    }
    text += "[Settings]\n";
    for (const ExtensionSettingEntry& entry : g_settings) {
        text += std::string("; ") + entry.comment + "\n";
        text += std::string(entry.key) + "=" +
                std::to_string(extension_setting(entry.key)) + "\n";
    }
    return text;
}

void apply_extension_rows_override() {
    apply_rows_setting(table(), std::getenv("C1_EXT_ROWS"));
}

void use_extension_catalog_for_testing(
    ExtensionList<ExtensionCatalogEntry> catalog,
    ExtensionList<ExtensionSettingEntry> settings) {
    g_catalog = catalog;
    g_settings = settings;
    set_defaults(table());
}

std::string extension_summary() {
    std::string text;
    for (const ExtensionCatalogEntry& entry : g_catalog) {
        const bool on = extension_enabled(entry.row);
        if (on == (entry.tier == ExtensionTier::default_on)) {
            continue;
        }
        if (!text.empty()) {
            text += ",";
        }
        text += (on ? "+" : "-") + std::to_string(entry.row);
    }
    return text.empty() ? "defaults" : text;
}

}  // namespace creatures1::common
