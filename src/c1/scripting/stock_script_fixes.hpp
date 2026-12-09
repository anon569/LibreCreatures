#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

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

// Whether this build runs the fix of a row of stock_script_fixes()
// (LC_FIX).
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

} // namespace creatures1::scripting
