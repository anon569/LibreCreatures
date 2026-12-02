#pragma once

#include "memories.hpp"
#include "word_page.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace creatures1::creatures::speech {

// What the speech extension keeps about each creature beyond the running
// world (docs/extensions.md, rows 9 to 12), by moniker.  The world file
// never holds it: it is written to its own file beside the world
// (<world>.lcx), and beside an exported creature (<name>.exp.lcx).  A
// missing or damaged file only means every creature starts with nothing
// learned, as in a world that never had the extension.

// Row 9: another creature's name, as this creature learned it.
struct KnownName {
    std::uint32_t moniker = 0;   // whose name it is
    std::uint8_t strength = 0;   // native-like reinforcement, 0..255
    std::string text;
};

struct CreatureRecord {
    std::uint32_t moniker = 0;
    // Row 10: how much more (positive) or less readily than the world's
    // setting the creature speaks, in percent (kTalkTraitLimit).
    bool has_talk = false;
    int talk = 0;
    // Row 9.
    std::vector<KnownName> names;
    // Row 11: the words of the computer's second page, as the creature knows
    // them (native records 0x50..0x5d).  Empty until first needed.
    bool has_words = false;
    ExtraWordRecords words{};
    // Row 12: what happened to it that it remembers.
    std::vector<Memory> memories;
};

// Row 11: the learning computer's second page, for the world: whether it
// is the page shown, and the words the player typed over its own (empty
// for the page's word).
struct ComputerPages {
    bool second_page_shown = false;
    std::array<std::string, kExtraWordCount> typed_words{};
};

// Dead creatures whose records are kept (their talk trait is inherited);
// beyond this the oldest go.
constexpr std::size_t kKeptDeadRecords = 1024;
// The longest name text kept (native learned words hold 24 characters).
constexpr std::size_t kNameTextLimit = 24;

class SpeechStore {
public:
    void clear();
    bool empty() const { return records_.empty(); }
    std::size_t size() const { return records_.size(); }

    // The record of `moniker`, made empty when there was none.  Records
    // stay where they are while others are added (only clear() and read()
    // remove them), so a reference to one stays good.
    CreatureRecord& record(std::uint32_t moniker);
    const CreatureRecord* find(std::uint32_t moniker) const;
    CreatureRecord* find(std::uint32_t moniker);
    const std::deque<CreatureRecord>& records() const { return records_; }

    ComputerPages& computer() { return computer_; }
    const ComputerPages& computer() const { return computer_; }

    // The file's text.  `alive` says which monikers are living creatures
    // of the world: the others (dead, exported, or not hatched yet) are
    // written as absent, with only what descendants inherit, and the oldest
    // beyond kKeptDeadRecords are left out.
    std::string write(const std::function<bool(std::uint32_t)>& alive) const;

    // Replaces the store with a file's text.  False (and an empty store)
    // when the text is not such a file; unknown or malformed lines are
    // skipped, so a later version's file still loads.
    bool read(std::string_view text);

    // One creature, for an exported creature's file, and the child it
    // carries (`child`, 0 for none): the child's talkativeness was settled
    // at conception and travels with its mother.
    std::string write_creature(std::uint32_t moniker,
                               std::uint32_t child = 0) const;
    // Reads an exported creature's file into the record of `moniker` (the
    // imported creature, whose moniker may have been changed on import),
    // and the carried child's into `child`'s.  False when the text holds no
    // creature.
    bool read_creature(std::string_view text, std::uint32_t moniker,
                       std::uint32_t child = 0);

private:
    std::deque<CreatureRecord> records_;  // oldest first
    ComputerPages computer_;
    std::unordered_map<std::uint32_t, std::size_t> index_;
};

// The store of the running world.
SpeechStore& shared_speech_store();

// "World.sfc" -> "World.lcx"; a path without an extension gets ".lcx".
std::string world_sidecar_path(std::string_view world_path);
// "Fred.exp" -> "Fred.exp.lcx".
std::string export_sidecar_path(std::string_view export_path);

// Whole-file helpers.  Writing goes to "<path>.tmp" first and replaces
// `path` only when that was written completely.
bool read_text_file(const std::string& path, std::string& text);
bool write_text_file_replacing(const std::string& path,
                               const std::string& text);

}  // namespace creatures1::creatures::speech
