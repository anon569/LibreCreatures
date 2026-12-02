#pragma once

#include <cstddef>
#include <string>
#include <string_view>

// Switches for LibreCreatures' own extensions: behaviour the original game
// never had (docs/extensions.md), as opposed to the fixes of original
// defects that compat.hpp switches.
//
// Each row of docs/extensions.md has a macro LC_EXT_<row>.  Code that
// differs reads LC_EXT(<row>) and keeps the stock behaviour beside it:
//
//     if (LC_EXT(1)) {
//         ... the extension ...
//     } else {
//         ... stock LibreCreatures, unchanged ...
//     }
//
// LC_EXT(<row>) is always a live switch: a compile-time gate and a runtime
// table.
//   LC_EXT_<row>      0 compiles the extension out (-DLC_EXT_<row>=0).
//                     The native build (LC_NATIVE_MODE) compiles every
//                     extension out.
//   runtime table     every catalog row starts at its recommended default
//                     (ExtensionTier, below).  libreextensions.ini sets the
//                     player's values at start-up (see
//                     apply_extension_config()), and C1_EXT_ROWS sets the
//                     lab's on top of both (apply_extension_rows_override()).
//
// A row that is not in the list below cannot be switched: LC_EXT(<row>) on
// it does not compile.
//
// Extensions never change the save format: an extension that keeps state
// keeps it in memory or in its own file beside the world, so a world saved
// with any combination of rows loads in stock LibreCreatures and in the
// original game.

// LC_EXT_DEFAULT is every row's compile-time gate unless the row's own
// LC_EXT_<row> is given; -DLC_EXT_DEFAULT=0 builds stock LibreCreatures
// (tests/equivalence does, so its "as shipped" builds measure the fixes
// alone).
#ifndef LC_EXT_DEFAULT
#if defined(LC_NATIVE_MODE)
#define LC_EXT_DEFAULT 0
#else
#define LC_EXT_DEFAULT 1
#endif
#endif

// Creatures: speech.
#ifndef LC_EXT_1
#define LC_EXT_1 LC_EXT_DEFAULT  // speech: the urge to speak
#endif
#ifndef LC_EXT_2
#define LC_EXT_2 LC_EXT_DEFAULT  // speech: sentences from the creature's state
#endif
#ifndef LC_EXT_3
#define LC_EXT_3 LC_EXT_DEFAULT  // speech: answers to the player
#endif
#ifndef LC_EXT_4
#define LC_EXT_4 LC_EXT_DEFAULT  // speech: words addressed to another creature
#endif
#ifndef LC_EXT_5
#define LC_EXT_5 LC_EXT_DEFAULT  // speech: conversations between creatures
#endif
#ifndef LC_EXT_6
#define LC_EXT_6 LC_EXT_DEFAULT  // speech: requests to other creatures
#endif
#ifndef LC_EXT_7
#define LC_EXT_7 LC_EXT_DEFAULT  // speech: praise shapes pronunciation
#endif
#ifndef LC_EXT_8
#define LC_EXT_8 LC_EXT_DEFAULT  // speech: parents teach their young
#endif
#ifndef LC_EXT_9
#define LC_EXT_9 LC_EXT_DEFAULT  // speech: creatures learn each other's names
#endif
#ifndef LC_EXT_10
#define LC_EXT_10 LC_EXT_DEFAULT  // speech: inherited talkativeness
#endif
#ifndef LC_EXT_11
#define LC_EXT_11 LC_EXT_DEFAULT  // speech: a second page of words
#endif
#ifndef LC_EXT_12
#define LC_EXT_12 LC_EXT_DEFAULT  // speech: memories told later
#endif
#ifndef LC_EXT_13
#define LC_EXT_13 LC_EXT_DEFAULT  // speech: sleep talk in a thought bubble
#endif
#ifndef LC_EXT_14
#define LC_EXT_14 LC_EXT_DEFAULT  // speech: bubbles stay long enough to read
#endif

namespace creatures1::common {

// Whether a row starts on in a fresh libreextensions.ini.
enum class ExtensionTier {
    default_off,  // changes balance or is still being measured
    default_on,
};

struct ExtensionCatalogEntry {
    int row;
    const char* label;     // one line, as in docs/extensions.md
    const char* category;  // the system it extends
    ExtensionTier tier;
};

// One numeric setting of an extension (libreextensions.ini, [Settings]).
struct ExtensionSettingEntry {
    const char* key;
    int default_value;
    int minimum;
    int maximum;
    const char* comment;  // one line for the ini
    // For Options > LibreExtensions: what the setting is, and its values'
    // names from `minimum` up, '|' between them ("quiet|normal|chatty").
    // Either may be null (the key, and the numbers, are shown instead).
    const char* label = nullptr;
    const char* value_names = nullptr;
};

// A read-only list (the game builds as C++17, so no std::span).
template <typename T>
struct ExtensionList {
    const T* first = nullptr;
    std::size_t count = 0;
    const T* begin() const { return first; }
    const T* end() const { return first + count; }
    std::size_t size() const { return count; }
};

// Sorted by row number.
ExtensionList<ExtensionCatalogEntry> extension_catalog();
const ExtensionCatalogEntry* find_extension_catalog_entry(int row);

ExtensionList<ExtensionSettingEntry> extension_settings();
const ExtensionSettingEntry* find_extension_setting(std::string_view key);

// What Options > LibreExtensions shows for a setting and for one of its
// values: the entry's label (else its key), and the value's name (else
// the number).
std::string extension_setting_label(const ExtensionSettingEntry& entry);
std::string extension_setting_value_name(const ExtensionSettingEntry& entry,
                                         int value);

// The live switch behind LC_EXT(row).  Rows outside the catalog read off.
bool extension_enabled(int row);

// Changes one catalog row at once (every LC_EXT(row) re-reads it).  A row
// outside the catalog is ignored.
void set_extension_enabled(int row, bool enabled);

// Every row and setting back to its recommended default.
void reset_extensions_to_defaults();

// A setting's live value; the entry's default when the key is unknown to
// the ini.  An unknown key reads 0.
int extension_setting(std::string_view key);
// Clamped to the entry's range; an unknown key is ignored.
void set_extension_setting(std::string_view key, int value);

// libreextensions.ini, as text, so the parsing stays portable and tested;
// reading and writing the file is the platform layer's job
// (platform/windows_extension_config_host.cpp).
//
// apply_extension_config() sets every row and setting the text names and
// leaves the rest as they are.  It returns false when the text lacks a
// catalog row or setting, or names a value out of range, so the caller can
// rewrite the file with format_extension_config().
bool apply_extension_config(std::string_view text);
std::string format_extension_config();

// C1_EXT_ROWS, over whatever the ini set: a comma list applied in order,
// "none" turning every row off, "all" every row on, "<row>" one row on and
// "-<row>" one row off ("none,2" runs only row 2).  The lab's A/B runs use
// it; unset, it changes nothing.  The table also applies it the first time
// it is read, so a test or tool that never loads the ini still sees it.
void apply_extension_rows_override();

// The rows that differ from their default, for logs: "defaults", or
// "+1,-2" style.
std::string extension_summary();

// Tests only: run the functions above over a test's own rows and settings
// (which must outlive their use), every row and setting at its default.
// The game never calls it.
void use_extension_catalog_for_testing(
    ExtensionList<ExtensionCatalogEntry> catalog,
    ExtensionList<ExtensionSettingEntry> settings);

}  // namespace creatures1::common

#define LC_EXT(row) \
    (LC_EXT_##row && ::creatures1::common::extension_enabled(row))
