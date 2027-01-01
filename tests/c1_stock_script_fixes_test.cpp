// The repairs of the shipped world's scripts
// (scripting/stock_script_fixes.hpp), docs/original-bugs.md rows 69 to
// 72, 92, 98, 108 and 135 to 138.
// Build: c++ -std=c++20 -I src/c1 -I include
//            tests/c1_stock_script_fixes_test.cpp
//            src/c1/scripting/stock_script_fixes.cpp
//            src/c1/scripting/tables.cpp src/c1/biochemistry/biochemistry.cpp
//            src/c1/creatures/genome.cpp src/c1/brain/brain_recorder.cpp
//            src/c1/brain/lobe.cpp src/c1/brain/neuron.cpp
//            src/c1/brain/rules.cpp src/c1/common/lab_trace.cpp
//            src/c1/common/logging.cpp src/c1/common/static_data.cpp
// With the game's folder as its argument, it also reads the game's own
// data, which is not in this repository, and writes nothing there:
//   ./a.out <install dir>
// - Eden.sfc must hold each fix's stock text, under its classifier and
//   event.  World.sfc, the world the game saves, is only reported: a played
//   world may hold a fixed or a changed script.
// - Every genome in Genetics (*.gen) is given the shower's touch stimulus
//   as shipped, as fixed (row 92), and not at all: as shipped it heats a
//   creature to the top of the drive and punishes it; as fixed it cools a
//   hot one and never punishes.  docs/shower.md has the results.

#include "biochemistry/biochemistry.hpp"
#include "creatures/genome.hpp"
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
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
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
        other_species.species = 200;  // no fix is for it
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

// A script's commands, as CAOS reads them: the stock Lay Egg script has
// "pose 0" after "new: simp"'s operands with no comma before it.
std::vector<std::string> commands_of(std::string_view text) {
    std::vector<std::string> commands;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t comma = (std::min)(text.find(',', start), text.size());
        std::string command(text.substr(start, comma - start));
        const std::size_t pose = command.find(" pose ");
        if (command.rfind("new: ", 0) == 0 && pose != std::string::npos) {
            commands.push_back(command.substr(0, pose));
            command.erase(0, pose + 1);
        }
        commands.push_back(command);
        start = comma + 1;
    }
    return commands;
}

// The commands from "new: simp" to the first "mvto", both included.
std::vector<std::string> egg_setup(const std::vector<std::string>& commands) {
    auto first = std::find_if(commands.begin(), commands.end(),
                              [](const std::string& command) {
                                  return command.rfind("new: simp", 0) == 0;
                              });
    auto last = std::find_if(first, commands.end(),
                             [](const std::string& command) {
                                 return command.rfind("mvto ", 0) == 0;
                             });
    assert(first != commands.end() && last != commands.end());
    return {first, last + 1};
}

const StockScriptFix& lay_egg() {
    const StockScriptFix* fix = fix_for(classifier_of(4, 0, 0, 65));
    assert(fix != nullptr && fix->row == 98);
    return *fix;
}

// Row 98 reorders the Lay Egg script and changes nothing else: the same
// commands, but between "new: simp" and the "mvto" that places the egg
// only setv, subv and the egg's "tick 900", so nothing there ends the
// mother's turn.  The stock text ends a turn at "pose 0" there, and starts
// the timer only after the "mvto".
void test_lay_egg_order() {
    const auto stock = commands_of(lay_egg().stock);
    const auto fixed = commands_of(lay_egg().fixed);
    auto stock_sorted = stock;
    auto fixed_sorted = fixed;
    std::sort(stock_sorted.begin(), stock_sorted.end());
    std::sort(fixed_sorted.begin(), fixed_sorted.end());
    assert(stock_sorted == fixed_sorted);
    assert(std::count(stock.begin(), stock.end(), "tick 900") == 1);
    assert(std::count(stock.begin(), stock.end(), "pose 0") == 1);

    const auto only_setup = [](const std::vector<std::string>& setup) {
        for (std::size_t i = 1; i + 1 < setup.size(); ++i) {
            const std::string& command = setup[i];
            if (command.rfind("setv ", 0) != 0 &&
                command.rfind("subv ", 0) != 0 && command != "tick 900") {
                return false;
            }
        }
        return true;
    };
    const auto stock_setup = egg_setup(stock);
    const auto fixed_setup = egg_setup(fixed);
    assert(!only_setup(stock_setup));
    assert(std::count(stock_setup.begin(), stock_setup.end(), "tick 900") == 0);
    assert(only_setup(fixed_setup));
    assert(std::count(fixed_setup.begin(), fixed_setup.end(), "tick 900") == 1);
    // The new egg's image is the one "new: simp" chose; "pose 0" now
    // follows the "mvto", still before the script targets the mother again.
    const auto pose = std::find(fixed.begin(), fixed.end(), "pose 0");
    const auto mvto = std::find(fixed.begin(), fixed.end(), fixed_setup.back());
    const auto ownr = std::find(fixed.begin(), fixed.end(), "targ ownr");
    assert(pose == mvto + 1 && pose < ownr);
    assert(c1::scripting::kLaidEggTimerTicks == 900);
}

// Which eggs a load gives their timer (row 98): a laid egg (2 5 2, any
// object number in the classifier's low byte) at pose 0, never picked up,
// with no timer and no script running for it.  Anything else is left alone.
void test_laid_egg_without_timer() {
    using c1::scripting::laid_egg_without_timer;
    constexpr std::uint32_t egg = 0x02050200u;
    assert(laid_egg_without_timer(egg, 0, 0, 0, false));
    assert(laid_egg_without_timer(egg | 0x7fu, 0, 0, 0, false));
    // Other eggs and objects: the first egg (2 5 1), the grendel egg
    // (2 5 6), another genus or family.
    for (std::uint32_t other : {0x02050100u, 0x02050600u, 0x02040200u,
                                0x03050200u, 0x04000000u, 0u}) {
        assert(!laid_egg_without_timer(other, 0, 0, 0, false));
    }
    // Grown, picked up (by a creature or the hand), timed, or a script
    // running for it (its own timer script part way, or a load in the
    // middle of laying): each sets or keeps its timer itself.
    for (int pose : {1, 2, 3, 7}) {
        assert(!laid_egg_without_timer(egg, pose, 0, 0, false));
    }
    for (std::uint32_t obv2 : {1u, 2u}) {
        assert(!laid_egg_without_timer(egg, 0, obv2, 0, false));
    }
    for (std::int32_t timer : {1, 100, 900, -1}) {
        assert(!laid_egg_without_timer(egg, 0, 0, timer, false));
    }
    assert(!laid_egg_without_timer(egg, 0, 0, 0, true));
}

// Row 135 adds one command to the carrot's Activate 1: "setv actv 0", after
// the branch that feeds, so an unripe carrot's push clears the state too.
void test_carrot_clears_active() {
    const StockScriptFix* fix = fix_for(classifier_of(2, 6, 3, 1));
    assert(fix != nullptr && fix->row == 135);
    auto stock = commands_of(fix->stock);
    const auto fixed = commands_of(fix->fixed);
    assert(std::count(stock.begin(), stock.end(), "setv actv 0") == 0);
    assert(stock.size() >= 2 && stock[stock.size() - 2] == "endi");
    stock.insert(stock.end() - 1, "setv actv 0");
    assert(stock == fixed);
}

// Row 136 takes one command out of the creature's script for eating each
// herb and weed: the pick-up (event 4).  The bite (event 0) and the waits
// stay.  The plants a creature can carry, and the food, are left alone.
void test_plants_not_picked_up() {
    std::set<std::pair<int, int>> plants;
    for (const StockScriptFix& fix : fixes()) {
        if (fix.row != 136) continue;
        assert(fix.family == 2 && fix.event == 17);
        plants.emplace(fix.genus, fix.species);
        auto stock = commands_of(fix.stock);
        const auto fixed = commands_of(fix.fixed);
        const auto pick_up =
            std::find(stock.begin(), stock.end(), "mesg writ _it_ 4");
        assert(pick_up != stock.end());
        stock.erase(pick_up);
        assert(stock == fixed);
        assert(std::count(fixed.begin(), fixed.end(), "mesg writ _it_ 4") == 0);
        assert(std::count(fixed.begin(), fixed.end(), "mesg writ _it_ 0") == 1);
    }
    const std::set<std::pair<int, int>> expected = {
        {4, 9},  {4, 10}, {4, 11}, {4, 12}, {4, 13}, {4, 14}, {15, 1},
        {15, 2}, {15, 3}, {15, 4}, {15, 5}, {15, 6}, {15, 7}};
    assert(plants == expected);
}

// The fixes of the COBs' scripts (rows 137 and 138): repaired when `scrp`
// stores the script and when a world that holds it loads, with the row on
// and only the exact text under its own classifier and event.
void test_cob_scripts() {
    namespace scripting = c1::scripting;
    std::set<int> rows;
    for (const StockScriptFix& fix : scripting::cob_script_fixes()) {
        rows.insert(fix.row);
        const auto own = classifier_of(fix);
        const std::string stock(fix.stock);
        assert(fix.stock != fix.fixed);

        g_rows = {fix.row};
        assert(scripting::repaired_cob_script(own, stock, row_on) == fix.fixed);
        assert(scripting::repaired_cob_script(own, fix.fixed, row_on) ==
               fix.fixed);
        auto other = own;
        other.species = 200;
        assert(scripting::repaired_cob_script(other, stock, row_on) == stock);
        other = own;
        other.event = static_cast<ScriptEvent>(50);
        assert(scripting::repaired_cob_script(other, stock, row_on) == stock);
        const std::string changed = stock + " ";
        assert(scripting::repaired_cob_script(own, changed, row_on) == changed);

        load({{own, stock}});
        assert(repair().size() == 1 && script(own) == fix.fixed);
        load({{own, changed}});
        assert(repair().empty() && script(own) == changed);

        g_rows.clear();
        assert(scripting::repaired_cob_script(own, stock, row_on) == stock);
        load({{own, stock}});
        assert(repair().empty() && script(own) == stock);
    }
    assert((rows == std::set<int>{137, 138}));
}

const StockScriptFix& shower() {
    const StockScriptFix* fix = fix_for(classifier_of(2, 12, 1, 9));
    assert(fix != nullptr && fix->row == 92);
    return *fix;
}

// A "stim tact" (significance, input, intensity, features, then four
// chemical and amount pairs), as Macro::execute_stimulus_command reads it.
// With features 0 the amounts are given unscaled, and only to an awake
// creature.
struct Dose {
    int features = -1;
    int chemical[4] = {};
    int amount[4] = {};
};

Dose dose_of(std::string_view text) {
    const std::size_t at = text.find("stim tact ");
    assert(at != std::string_view::npos);
    std::istringstream in(std::string(text.substr(at + 10)));
    int significance = 0, input = 0, intensity = 0;
    Dose dose;
    in >> significance >> input >> intensity >> dose.features;
    for (int i = 0; i < 4; ++i) in >> dose.chemical[i] >> dose.amount[i];
    assert(in);
    return dose;
}

// Row 92 changes one number: the first chemical, 21 (Hotness Increase),
// becomes 37 (Hotness Decrease).
void test_shower_dose() {
    const Dose shipped = dose_of(shower().stock);
    const Dose fixed = dose_of(shower().fixed);
    assert(shipped.features == 0 && fixed.features == 0);
    assert(shipped.chemical[0] == 21 && fixed.chemical[0] == 37);
    assert(shipped.amount[0] == fixed.amount[0]);
    for (int i = 1; i < 4; ++i) {
        assert(shipped.chemical[i] == fixed.chemical[i]);
        assert(shipped.amount[i] == fixed.amount[i]);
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

class GenomeBytes final : public c1::creatures::GenomeFileStore {
public:
    explicit GenomeBytes(std::vector<std::uint8_t> bytes)
        : bytes_(std::move(bytes)) {}
    std::string secondary_genetics_path(
        c1::creatures::GenomeFilenameId) const override {
        return "genome";
    }
    std::string primary_genetics_path(
        c1::creatures::GenomeFilenameId) const override {
        return "genome";
    }
    bool regular_file_exists(const std::string&) const override {
        return true;
    }
    std::vector<std::uint8_t> read_file(const std::string&) override {
        return bytes_;
    }
    void write_secondary_genetics_file(
        c1::creatures::GenomeFilenameId,
        const std::vector<std::uint8_t>&) override {}

private:
    std::vector<std::uint8_t> bytes_;
};

// No brain and no body: every locus reads 0.
class ZeroLoci final : public c1::biochemistry::BiochemistryLocusHost {
public:
    std::uint8_t* resolve_brain_locus(c1::creatures::GenomeLocusKind kind,
                                      std::uint8_t tissue,
                                      std::uint8_t locus) override {
        return &loci_[{0, static_cast<int>(kind), tissue, locus}];
    }
    std::uint8_t* resolve_creature_locus(c1::creatures::GenomeLocusKind kind,
                                         std::uint8_t tissue,
                                         std::uint8_t locus) override {
        return &loci_[{1, static_cast<int>(kind), tissue, locus}];
    }

private:
    std::map<std::tuple<int, int, int, int>, std::uint8_t> loci_;
};

constexpr int kColdness = 4, kHotness = 5, kTiredness = 6, kPunishment = 50;

struct Start {
    const char* name;
    int hotness;
    int coldness;
};
constexpr Start kStarts[] = {
    {"comfortable", 0, 0}, {"hot", 200, 0}, {"cold", 0, 200}};

struct Response {
    int hotness[3] = {};  // at 0, 45 and 90 seconds
    int coldness = 0;     // at 90 seconds
    int tiredness = 0;    // at 90 seconds
    int punished = 0;     // updates that end with Punishment above 0
};

// One awake youth standing under the running shower, or beside it when
// `dose` is null.  The shower's timer runs every 25 world ticks (its
// Activate 1 sets "tick 25") and gives the stimulus's chemicals, as
// Creature::apply_stimulus does; the creature's biochemistry runs every 5
// ticks (one creature cohort in five per tick).  A world tick is about
// 90 ms, so 1000 ticks are 90 seconds.  Every drive starts at 0 but the
// start's, and tiredness at 120, to show the shower's other effects.
Response respond(GenomeBytes& file, c1::creatures::GenomeSex sex,
                 const Dose* dose, const Start& start) {
    auto chemistry = std::make_unique<c1::biochemistry::Biochemistry>();
    ZeroLoci loci;
    for (int stage = 0; stage <= 3; ++stage) {
        c1::creatures::Genome genome(
            1, sex, static_cast<c1::creatures::GenomeLifeStage>(stage), &file);
        chemistry->load_genome(genome, loci);
    }
    auto& chemicals = chemistry->chemical_states();
    for (int drive = 1; drive <= 15; ++drive) {
        chemicals[drive].concentration = 0;
    }
    chemicals[kHotness].concentration =
        static_cast<std::uint8_t>(start.hotness);
    chemicals[kColdness].concentration =
        static_cast<std::uint8_t>(start.coldness);
    chemicals[kTiredness].concentration = 120;
    Response response;
    std::uint32_t update = 0;
    for (int tick = 0; tick <= 1000; ++tick) {
        if (dose != nullptr && tick > 0 && tick % 25 == 0) {
            for (int i = 0; i < 4; ++i) {
                chemistry->add_chemical_moles(
                    dose->chemical[i],
                    static_cast<std::uint32_t>(dose->amount[i]));
            }
        }
        if (tick % 5 == 0) {
            chemistry->update(update++);
            if (chemicals[kPunishment].concentration > 0) ++response.punished;
        }
        if (tick % 500 == 0) {
            response.hotness[tick / 500] = chemicals[kHotness].concentration;
        }
    }
    response.coldness = chemicals[kColdness].concentration;
    response.tiredness = chemicals[kTiredness].concentration;
    return response;
}

void print(const char* label, const Response& r) {
    std::printf("  %s %3d %3d %3d %3d %3d %3d", label, r.hotness[0],
                r.hotness[1], r.hotness[2], r.punished, r.coldness,
                r.tiredness);
}

void test_genomes(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> genomes;
    std::error_code error;
    for (const auto& item : std::filesystem::directory_iterator(
             find_in(folder, "Genetics"), error)) {
        if (lower(item.path().extension().string()) == ".gen") {
            genomes.push_back(item.path());
        }
    }
    std::sort(genomes.begin(), genomes.end());
    assert(!genomes.empty());
    const Dose shipped = dose_of(shower().stock);
    const Dose fixed = dose_of(shower().fixed);
    std::puts("Hotness at 0, 45 and 90 s, the biochemistry updates (of 201)"
              " that end with Punishment above 0, then coldness and"
              " tiredness at 90 s:");
    for (const auto& path : genomes) {
        GenomeBytes file(read_file(path));
        for (auto sex : {c1::creatures::GenomeSex::male,
                         c1::creatures::GenomeSex::female}) {
            for (const Start& start : kStarts) {
                const Response a = respond(file, sex, &shipped, start);
                const Response b = respond(file, sex, &fixed, start);
                const Response none = respond(file, sex, nullptr, start);
                std::printf("%-9s %-6s %-11s",
                            path.filename().string().c_str(),
                            sex == c1::creatures::GenomeSex::male ? "male"
                                                                  : "female",
                            start.name);
                print("shipped", a);
                print("fixed", b);
                print("none", none);
                std::puts("");
                // As shipped: hotness to the top of the drive, punished.
                assert(a.hotness[2] >= 250 && a.punished > 0);
                // Fixed: a hot creature cools down, and is never punished.
                assert(b.hotness[2] <= 10 && b.punished == 0);
                // Without the shower a hot creature stays hot.
                assert(start.hotness == 0 || none.hotness[2] >= 150);
                // Both showers take coldness and tiredness away; without
                // one, a cold or tired creature stays so.
                assert(a.coldness <= 10 && b.coldness <= 10);
                assert(start.coldness == 0 || none.coldness >= 150);
                assert(a.tiredness <= 10 && b.tiredness <= 10);
                assert(none.tiredness >= 100);
            }
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    test_rows();
    test_changed_scripts_kept();
    test_shower_dose();
    test_lay_egg_order();
    test_laid_egg_without_timer();
    test_carrot_clears_active();
    test_plants_not_picked_up();
    test_cob_scripts();
    if (argc > 1) {
        test_world_files(argv[1]);
        test_genomes(argv[1]);
    }
    std::puts("stock_script_fixes_test: all passed");
    return 0;
}
