// The extension switches (common/extensions.{hpp,cpp}, docs/extensions.md):
// the live table, libreextensions.ini as text, and C1_EXT_ROWS.
//
// The tests run over their own catalog, so they do not depend on which rows
// the game has.
//
//   scripts/run-portable-tests.sh builds and runs it.

#include "common/extensions.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace common = creatures1::common;

namespace {

int g_failures = 0;

#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__,  \
                        #condition);                                      \
            ++g_failures;                                                 \
        }                                                                 \
    } while (false)

const common::ExtensionCatalogEntry kRows[] = {
    {1, "first", "Test", common::ExtensionTier::default_on},
    {2, "second", "Test", common::ExtensionTier::default_off},
    {5, "fifth", "Test", common::ExtensionTier::default_on},
};

const common::ExtensionSettingEntry kSettings[] = {
    {"Loudness", 1, 0, 2, "0 quiet, 1 normal, 2 loud", "how loud",
     "quiet|normal"},
};

void use_test_catalog() {
    common::use_extension_catalog_for_testing(
        {kRows, sizeof kRows / sizeof kRows[0]},
        {kSettings, sizeof kSettings / sizeof kSettings[0]});
}

void defaults() {
    use_test_catalog();
    CHECK(common::extension_enabled(1));
    CHECK(!common::extension_enabled(2));
    CHECK(common::extension_enabled(5));
    // Rows outside the catalog read off and cannot be turned on.
    CHECK(!common::extension_enabled(3));
    common::set_extension_enabled(3, true);
    CHECK(!common::extension_enabled(3));
    CHECK(!common::extension_enabled(0));
    CHECK(!common::extension_enabled(-1));
    CHECK(!common::extension_enabled(500));
    CHECK(common::extension_setting("Loudness") == 1);
    CHECK(common::extension_setting("Unknown") == 0);
    CHECK(common::extension_summary() == "defaults");

    common::set_extension_enabled(2, true);
    common::set_extension_enabled(1, false);
    CHECK(common::extension_enabled(2));
    CHECK(!common::extension_enabled(1));
    CHECK(common::extension_summary() == "-1,+2");
    common::reset_extensions_to_defaults();
    CHECK(common::extension_enabled(1) && !common::extension_enabled(2));

    common::set_extension_setting("Loudness", 9);  // clamped
    CHECK(common::extension_setting("Loudness") == 2);
    common::set_extension_setting("Loudness", -3);
    CHECK(common::extension_setting("Loudness") == 0);
    CHECK(common::find_extension_catalog_entry(5) != nullptr);
    CHECK(common::find_extension_catalog_entry(4) == nullptr);
}

void ini_round_trip() {
    use_test_catalog();
    common::set_extension_enabled(1, false);
    common::set_extension_enabled(2, true);
    common::set_extension_setting("Loudness", 2);
    const std::string written = common::format_extension_config();
    CHECK(written.find("[Extensions]\n") != std::string::npos);
    CHECK(written.find("Row1=0\n") != std::string::npos);
    CHECK(written.find("Row2=1\n") != std::string::npos);
    CHECK(written.find("Row5=1\n") != std::string::npos);
    CHECK(written.find("[Settings]\n") != std::string::npos);
    CHECK(written.find("Loudness=2\n") != std::string::npos);

    use_test_catalog();  // back to defaults
    CHECK(common::apply_extension_config(written));  // complete
    CHECK(!common::extension_enabled(1));
    CHECK(common::extension_enabled(2));
    CHECK(common::extension_setting("Loudness") == 2);
    CHECK(common::format_extension_config() == written);
}

void ini_repairs() {
    use_test_catalog();
    // CRLF, spaces, comments, a row and a setting this build does not know,
    // and a missing row: everything known is applied; the file is reported
    // incomplete so the caller rewrites it.
    const char* text =
        "; a comment\r\n"
        "[Extensions]\r\n"
        "Row1 = 0\r\n"
        "Row9=1\r\n"
        "Row2=1\r\n"
        "[Settings]\r\n"
        "Loudness=0\r\n"
        "Brightness=3\r\n";
    CHECK(!common::apply_extension_config(text));  // Row5 is missing
    CHECK(!common::extension_enabled(1));
    CHECK(common::extension_enabled(2));
    CHECK(common::extension_enabled(5));  // missing: kept at its default
    CHECK(common::extension_setting("Loudness") == 0);

    // Invalid values are ignored and reported.
    use_test_catalog();
    CHECK(!common::apply_extension_config(
        "[Extensions]\nRow1=7\nRow2=x\nRow5=0\n[Settings]\nLoudness=5\n"));
    CHECK(common::extension_enabled(1));    // 7 is not 0 or 1
    CHECK(!common::extension_enabled(2));   // x is not a number
    CHECK(!common::extension_enabled(5));
    CHECK(common::extension_setting("Loudness") == 1);  // out of range

    // A row in another section is not a switch.
    use_test_catalog();
    CHECK(!common::apply_extension_config("[Fixes]\nRow1=0\n"));
    CHECK(common::extension_enabled(1));

    // An empty file is incomplete and changes nothing.
    use_test_catalog();
    CHECK(!common::apply_extension_config(""));
    CHECK(common::extension_enabled(1) && !common::extension_enabled(2));
}

void lab_override() {
    use_test_catalog();
    setenv("C1_EXT_ROWS", "none,2", 1);
    common::apply_extension_rows_override();
    CHECK(!common::extension_enabled(1));
    CHECK(common::extension_enabled(2));
    CHECK(!common::extension_enabled(5));

    use_test_catalog();
    setenv("C1_EXT_ROWS", "all,-5,7", 1);
    common::apply_extension_rows_override();
    CHECK(common::extension_enabled(1));
    CHECK(common::extension_enabled(2));
    CHECK(!common::extension_enabled(5));
    CHECK(!common::extension_enabled(7));  // not a row

    // The override wins over the ini: it is applied after it.
    use_test_catalog();
    setenv("C1_EXT_ROWS", "-1", 1);
    common::apply_extension_config("[Extensions]\nRow1=1\n");
    common::apply_extension_rows_override();
    CHECK(!common::extension_enabled(1));

    unsetenv("C1_EXT_ROWS");
    use_test_catalog();
    common::apply_extension_rows_override();  // unset: no change
    CHECK(common::extension_enabled(1) && !common::extension_enabled(2));
}

}  // namespace

// What Options > LibreExtensions shows for a setting.
void setting_names() {
    const common::ExtensionSettingEntry& loudness = kSettings[0];
    CHECK(common::extension_setting_label(loudness) == "how loud");
    CHECK(common::extension_setting_value_name(loudness, 0) == "quiet");
    CHECK(common::extension_setting_value_name(loudness, 1) == "normal");
    // A value past the names, or below the minimum, is its number.
    CHECK(common::extension_setting_value_name(loudness, 2) == "2");
    CHECK(common::extension_setting_value_name(loudness, -1) == "-1");
    const common::ExtensionSettingEntry speed{"Speed", 3, 1, 4, "1 .. 4"};
    CHECK(common::extension_setting_label(speed) == "Speed");
    CHECK(common::extension_setting_value_name(speed, 3) == "3");
    const common::ExtensionSettingEntry gaps{"Gaps", 1, 1, 3, "", "", "a||c"};
    CHECK(common::extension_setting_value_name(gaps, 1) == "a");
    CHECK(common::extension_setting_value_name(gaps, 2) == "2");
    CHECK(common::extension_setting_value_name(gaps, 3) == "c");
}

// The game's own settings (read before any test catalog replaces them)
// have a label and a name for every value they allow.
void game_settings_named() {
    CHECK(common::extension_settings().size() > 0);
    for (const common::ExtensionSettingEntry& entry :
         common::extension_settings()) {
        CHECK(entry.label != nullptr);
        for (int value = entry.minimum; value <= entry.maximum; ++value) {
            CHECK(common::extension_setting_value_name(entry, value) !=
                  std::to_string(value));
        }
    }
}

int main() {
    game_settings_named();
    setting_names();
    defaults();
    ini_round_trip();
    ini_repairs();
    lab_override();
    if (g_failures != 0) {
        std::printf("extensions: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("extensions: ok\n");
    return 0;
}
