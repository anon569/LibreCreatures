#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "tables.hpp"

namespace creatures1::scripting {

// A script of the shipped world (World.sfc and Eden.sfc) with a CAOS
// mistake, and its repaired text.  `row` is the mistake's row in
// docs/original-bugs.md.
struct StockScriptFix {
    int row;
    std::uint8_t family;
    std::uint8_t genus;
    std::uint8_t species;
    std::uint8_t event;
    std::string_view stock;
    std::string_view fixed;
};

const std::vector<StockScriptFix>& stock_script_fixes();

// The same for scripts of the COBs that come with the game.  A world holds
// them once the COB is injected.
const std::vector<StockScriptFix>& cob_script_fixes();

// Whether this build runs the fix of a row of stock_script_fixes() or
// cob_script_fixes() (LC_FIX).
bool stock_script_row_fixed(int row);

// LibreCreatures deviation, run when a world loads: gives the fixed text to
// each stored script whose classifier and event are a fix's and whose text
// is exactly that fix's stock text, for each fix whose row `row_fixed`
// accepts.  Any other text is left alone, so a world whose script was
// changed keeps its own.  Nothing turns a fixed text back: with its row off,
// a fixed text stays as it is, so a world saved with a row on keeps the
// changed script.  Returns the fixes that changed a script.
std::vector<const StockScriptFix*> repair_stock_scripts(
    bool (*row_fixed)(int row) = stock_script_row_fixed);

// LibreCreatures deviation, run when `scrp` stores a script: the fixed text
// if `text` is exactly the stock text of a fix of cob_script_fixes() under
// its classifier and event and `row_fixed` accepts its row, else `text`.  So
// a COB works from its injection on, and injecting it again finds the same
// script and asks no question.
std::string_view repaired_cob_script(
    ScriptClassifier classifier, std::string_view text,
    bool (*row_fixed)(int row) = stock_script_row_fixed);

// The timer the stock Lay Egg script (4 0 0 65) gives a new egg.
constexpr std::int32_t kLaidEggTimerTicks = 900;

// Whether an object is a laid egg (2 5 2) that the stock Lay Egg script
// left without its timer (original-bugs.md row 98): pose 0, never picked
// up (obv2 0), no timer and no script running for it.  Every script of the
// egg ends by setting its timer, so no other egg is in that state.
bool laid_egg_without_timer(std::uint32_t classifier_base, int pose,
                            std::uint32_t obv2, std::int32_t timer,
                            bool runs_script);

} // namespace creatures1::scripting
