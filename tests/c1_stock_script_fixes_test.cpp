// The repairs of the shipped world's scripts
// (scripting/stock_script_fixes.hpp), docs/original-bugs.md rows 69 to 72.
// Build: c++ -std=c++20 -I src/c1 tests/c1_stock_script_fixes_test.cpp
//            src/c1/scripting/stock_script_fixes.cpp
//            src/c1/scripting/tables.cpp
// With the game's folder as its argument, it also reads the game's own
// data, which is not in this repository, and writes nothing there:
//   ./a.out <install dir>
// Eden.sfc must hold each fix's stock text, under its classifier and event.
// World.sfc, the world the game saves, is only reported: a played world may
// hold a fixed or a changed script.

#include "scripting/stock_script_fixes.hpp"
#include "scripting/tables.hpp"

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace c1 = creatures1;
using c1::scripting::ScriptClassifier;
using c1::scripting::ScriptEvent;
using c1::scripting::StockScriptFix;

namespace {

ScriptClassifier classifier_of(int family, int genus, int species,
                               int event) {
    ScriptClassifier classifier;
    classifier.family = static_cast<std::uint8_t>(family);
    classifier.genus = static_cast<std::uint8_t>(genus);
    classifier.species = static_cast<std::uint8_t>(species);
    classifier.event = static_cast<ScriptEvent>(event);
    return classifier;
}

ScriptClassifier classifier_of(const StockScriptFix& fix) {
    return classifier_of(fix.family, fix.genus, fix.species, fix.event);
}

bool same(ScriptClassifier a, ScriptClassifier b) {
    return a.family == b.family && a.genus == b.genus &&
           a.species == b.species && a.event == b.event;
}

const std::vector<StockScriptFix>& fixes() {
    return c1::scripting::stock_script_fixes();
}

// The fix for a classifier and event, if there is one.
const StockScriptFix* fix_for(ScriptClassifier classifier) {
    for (const StockScriptFix& fix : fixes()) {
        if (same(classifier_of(fix), classifier)) return &fix;
    }
    return nullptr;
}

using Scripts = std::vector<std::pair<ScriptClassifier, std::string>>;

// A world's script table, as a load leaves it.
void load(const Scripts& scripts) {
    namespace scripting = c1::scripting;
    scripting::initialize_script_definition_table();
    for (const auto& [classifier, text] : scripts) {
        auto& entry = scripting::g_script_definition_entries
            [scripting::g_script_definition_count++];
        entry.classifier_event = classifier;
        entry.script_text = text;
    }
}

std::string script(ScriptClassifier wanted) {
    namespace scripting = c1::scripting;
    for (std::size_t i = 0; i < scripting::g_script_definition_count; ++i) {
        const auto& entry = scripting::g_script_definition_entries[i];
        if (same(entry.classifier_event, wanted)) return entry.script_text;
    }
    return "(none)";
}

// The rows switched on.
std::set<int> g_rows;
bool row_on(int row) { return g_rows.count(row) != 0; }

std::vector<const StockScriptFix*> repair() {
    return c1::scripting::repair_stock_scripts(row_on);
}

std::set<int> all_rows() {
    std::set<int> rows;
    for (const StockScriptFix& fix : fixes()) rows.insert(fix.row);
    return rows;
}

// Every fix's stock text, and a script that no row changes.
Scripts stock_world() {
    Scripts scripts;
    for (const StockScriptFix& fix : fixes()) {
        assert(fix.stock != fix.fixed);
        scripts.emplace_back(classifier_of(fix), std::string(fix.stock));
    }
    scripts.emplace_back(classifier_of(2, 12, 1, 1),
                         "sndl show,anim [12R],tick 25,endm");
    return scripts;
}

void test_rows() {
    const Scripts stock = stock_world();

    // Every row off: nothing changes, as in the native game.
    load(stock);
    g_rows.clear();
    assert(repair().empty());
    for (const auto& [classifier, text] : stock) {
        assert(script(classifier) == text);
    }

    for (int row : all_rows()) {
        // One row on: its scripts get their fixed text, and nothing else
        // changes.
        load(stock);
        g_rows = {row};
        const auto applied = repair();
        const auto own = std::count_if(
            fixes().begin(), fixes().end(),
            [row](const StockScriptFix& fix) { return fix.row == row; });
        assert(applied.size() == static_cast<std::size_t>(own));
        for (const StockScriptFix* fix : applied) assert(fix->row == row);
        for (const auto& [classifier, text] : stock) {
            const StockScriptFix* fix = fix_for(classifier);
            const bool fixed = fix != nullptr && fix->row == row;
            assert(script(classifier) ==
                   (fixed ? std::string(fix->fixed) : text));
        }
        // The next load of a world saved now finds nothing more to do.
        assert(repair().empty());
        // With the row switched off again, the fixed text stays: a world
        // saved with the row on keeps the changed script.
        g_rows.clear();
        assert(repair().empty());
        for (const StockScriptFix* fix : applied) {
            assert(script(classifier_of(*fix)) == fix->fixed);
        }
    }

    // Every row on: each stock text gets its fixed text.
    load(stock);
    g_rows = all_rows();
    assert(repair().size() == fixes().size());
    for (const StockScriptFix& fix : fixes()) {
        assert(script(classifier_of(fix)) == fix.fixed);
    }
}

char upper(char c) {
    return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
}

// A changed script is left alone, however small the change; so is a fix's
// stock text under another classifier or another event.
void test_changed_scripts_kept() {
    g_rows = all_rows();
    for (const StockScriptFix& fix : fixes()) {
        const std::string stock(fix.stock);
        std::string spaced = stock;  // a space before the last command
        spaced.insert(spaced.rfind(','), " ");
        std::string capitals = stock;  // the first command in capitals
        std::transform(capitals.begin(), capitals.begin() + 4,
                       capitals.begin(), upper);
        std::string number = stock;  // one digit changed
        const std::size_t digit = number.find_first_of("0123456789");
        number[digit] = number[digit] == '9'
                            ? '8'
                            : static_cast<char>(number[digit] + 1);

        ScriptClassifier other_species = classifier_of(fix);
        other_species.species = static_cast<std::uint8_t>(fix.species + 1);
        ScriptClassifier other_event = classifier_of(fix);
        other_event.event = static_cast<ScriptEvent>(fix.event == 0 ? 1 : 0);
        assert(fix_for(other_species) == nullptr);
        assert(fix_for(other_event) == nullptr);

        for (const std::string& changed : {spaced, capitals, number}) {
            assert(changed != stock);
            load({{classifier_of(fix), changed},
                  {other_species, stock},
                  {other_event, stock}});
            assert(repair().empty());
            assert(script(classifier_of(fix)) == changed);
            assert(script(other_species) == stock);
            assert(script(other_event) == stock);
        }
    }
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return text;
}

// The entry of `folder` whose name, compared without case, is `name`.
std::filesystem::path find_in(const std::filesystem::path& folder,
                              const std::string& name) {
    std::error_code error;
    for (const auto& item :
         std::filesystem::directory_iterator(folder, error)) {
        if (lower(item.path().filename().string()) == lower(name)) {
            return item.path();
        }
    }
    return {};
}

std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
}

// A script table record: the packed classifier (event, species, genus,
// family), then the text as MFC's CArchive writes a CString.
std::vector<std::uint8_t> record_of(const StockScriptFix& fix,
                                    std::string_view text) {
    std::vector<std::uint8_t> bytes = {fix.event, fix.species, fix.genus,
                                       fix.family};
    if (text.size() < 0xff) {
        bytes.push_back(static_cast<std::uint8_t>(text.size()));
    } else {
        bytes.push_back(0xff);
        bytes.push_back(static_cast<std::uint8_t>(text.size() & 0xff));
        bytes.push_back(static_cast<std::uint8_t>(text.size() >> 8));
    }
    bytes.insert(bytes.end(), text.begin(), text.end());
    return bytes;
}

bool holds(const std::vector<std::uint8_t>& file,
           const std::vector<std::uint8_t>& record) {
    return std::search(file.begin(), file.end(), record.begin(),
                       record.end()) != file.end();
}

void test_world_files(const std::filesystem::path& folder) {
    const auto eden = read_file(find_in(folder, "Eden.sfc"));
    assert(!eden.empty());
    for (const StockScriptFix& fix : fixes()) {
        assert(holds(eden, record_of(fix, fix.stock)));
    }
    std::printf("Eden.sfc: holds all %zu stock scripts\n", fixes().size());
    const auto world = read_file(find_in(folder, "World.sfc"));
    if (world.empty()) return;
    for (const StockScriptFix& fix : fixes()) {
        const char* state = holds(world, record_of(fix, fix.stock)) ? "stock"
                            : holds(world, record_of(fix, fix.fixed))
                                ? "fixed"
                                : "changed or absent";
        std::printf("World.sfc: row %d, %d %d %d %d: %s\n", fix.row,
                    fix.family, fix.genus, fix.species, fix.event, state);
    }
}

} // namespace

int main(int argc, char** argv) {
    test_rows();
    test_changed_scripts_kept();
    if (argc > 1) {
        test_world_files(argv[1]);
    }
    std::puts("stock_script_fixes_test: all passed");
    return 0;
}
