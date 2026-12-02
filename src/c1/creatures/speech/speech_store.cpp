#include "speech_store.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace creatures1::creatures::speech {

namespace {

constexpr std::string_view kHeader = "LibreCreatures extension data ";
constexpr int kVersion = 1;

std::string_view trim(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
        text.remove_prefix(1);
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' ||
                             text.back() == '\r')) {
        text.remove_suffix(1);
    }
    return text;
}

// The next space-separated field of `line`, removed from it.
std::string_view next_field(std::string_view& line) {
    line = trim(line);
    const std::size_t end = line.find_first_of(" \t");
    const std::string_view field = line.substr(0, end);
    line.remove_prefix(end == std::string_view::npos ? line.size() : end);
    return field;
}

bool parse_hex(std::string_view text, std::uint32_t& value) {
    if (text.empty() || text.size() > 8) {
        return false;
    }
    std::uint32_t result = 0;
    for (const char c : text) {
        int digit = -1;
        if (c >= '0' && c <= '9') {
            digit = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            digit = c - 'a' + 10;
        } else if (c >= 'A' && c <= 'F') {
            digit = c - 'A' + 10;
        }
        if (digit < 0) {
            return false;
        }
        result = (result << 4) | static_cast<std::uint32_t>(digit);
    }
    value = result;
    return true;
}

bool parse_int(std::string_view text, int minimum, int maximum, int& value) {
    if (text.empty() || text.size() > 6) {
        return false;
    }
    bool negative = false;
    if (text.front() == '-' || text.front() == '+') {
        negative = text.front() == '-';
        text.remove_prefix(1);
    }
    if (text.empty()) {
        return false;
    }
    int result = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        result = result * 10 + (c - '0');
    }
    if (negative) {
        result = -result;
    }
    if (result < minimum || result > maximum) {
        return false;
    }
    value = result;
    return true;
}

// A name or word as kept: one word, no control characters, at most
// kNameTextLimit.
// Page words that older stores name otherwise: "good" and "bad" are now
// "like" and "hate", which read less like "yes" and "no".
struct FormerWord {
    std::string_view text;
    ExtraWord word;
};
constexpr FormerWord kFormerWords[] = {
    {"good", ExtraWord::like},
    {"bad", ExtraWord::hate},
};

// The page word a store line names, by its text now or its former one;
// kExtraWordCount when it names none.
std::size_t page_word_index(std::string_view which) {
    for (std::size_t i = 0; i < kExtraWordCount; ++i) {
        if (which == kExtraWordTexts[i]) {
            return i;
        }
    }
    for (const FormerWord& former : kFormerWords) {
        if (which == former.text) {
            return static_cast<std::size_t>(former.word);
        }
    }
    return kExtraWordCount;
}

// A word taught under its former text says the page's text now.
std::string current_word_text(std::string text, std::size_t index) {
    for (const FormerWord& former : kFormerWords) {
        if (index == static_cast<std::size_t>(former.word) &&
            text == former.text) {
            return kExtraWordTexts[index];
        }
    }
    return text;
}

std::string clean_name(std::string_view text) {
    std::string name;
    for (const char c : text) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (byte <= 0x20 || byte == 0x7f) {
            break;
        }
        if (name.size() == kNameTextLimit) {
            break;
        }
        name += c;
    }
    return name;
}

void write_record(std::string& out, const CreatureRecord& record, bool alive) {
    char line[64];
    std::snprintf(line, sizeof line, "creature %08x %s\n",
                  static_cast<unsigned>(record.moniker),
                  alive ? "alive" : "absent");
    out += line;
    if (record.has_talk) {
        std::snprintf(line, sizeof line, "  talk %d\n", record.talk);
        out += line;
    }
    if (!alive) {
        return;  // what was learned dies with the creature
    }
    for (const KnownName& name : record.names) {
        const std::string text = clean_name(name.text);
        if (name.moniker == 0 || text.empty()) {
            continue;
        }
        std::snprintf(line, sizeof line, "  name %08x %u ",
                      static_cast<unsigned>(name.moniker),
                      static_cast<unsigned>(name.strength));
        out += line;
        out += text;
        out += '\n';
    }
    if (record.has_words) {
        for (std::size_t i = 0; i < kExtraWordCount; ++i) {
            const LearnedWordRecord& word = record.words[i];
            const std::string heard = clean_name(word.recognized_word);
            const std::string said = clean_name(word.response_word);
            if (heard.empty() || said.empty()) {
                continue;
            }
            std::snprintf(line, sizeof line, "  word %s %u ",
                          kExtraWordTexts[i],
                          static_cast<unsigned>(word.reinforcement & 0xffu));
            out += line;
            out += heard;
            out += ' ';
            out += said;
            out += '\n';
        }
    }
    for (const Memory& memory : record.memories) {
        if (memory.strength == 0) {
            continue;
        }
        std::snprintf(line, sizeof line, "  memory %s %d %08x %u %u %u\n",
                      memory_kind_name(memory.kind), memory.category,
                      static_cast<unsigned>(memory.moniker),
                      static_cast<unsigned>(memory.slot),
                      static_cast<unsigned>(memory.strength),
                      static_cast<unsigned>(memory.told));
        out += line;
    }
}

void copy_word_text(char (&destination)[kLearnedWordTextCapacity],
                    std::string_view text) {
    const std::size_t length =
        std::min(text.size(), kLearnedWordTextCapacity - 1);
    std::memset(destination, 0, kLearnedWordTextCapacity);
    std::memcpy(destination, text.data(), length);
}

}  // namespace

void SpeechStore::clear() {
    records_.clear();
    index_.clear();
    computer_ = {};
}

CreatureRecord& SpeechStore::record(std::uint32_t moniker) {
    const auto found = index_.find(moniker);
    if (found != index_.end()) {
        return records_[found->second];
    }
    index_.emplace(moniker, records_.size());
    records_.emplace_back();
    records_.back().moniker = moniker;
    return records_.back();
}

const CreatureRecord* SpeechStore::find(std::uint32_t moniker) const {
    const auto found = index_.find(moniker);
    return found == index_.end() ? nullptr : &records_[found->second];
}

CreatureRecord* SpeechStore::find(std::uint32_t moniker) {
    const auto found = index_.find(moniker);
    return found == index_.end() ? nullptr : &records_[found->second];
}

std::string SpeechStore::write(
    const std::function<bool(std::uint32_t)>& alive) const {
    std::string out(kHeader);
    out += std::to_string(kVersion);
    out += '\n';

    if (computer_.second_page_shown) {
        out += "computer page 2\n";
    }
    for (std::size_t i = 0; i < kExtraWordCount; ++i) {
        const std::string typed = clean_name(computer_.typed_words[i]);
        if (!typed.empty() && typed != kExtraWordTexts[i]) {
            out += "computer word ";
            out += kExtraWordTexts[i];
            out += ' ';
            out += typed;
            out += '\n';
        }
    }

    std::size_t dead = 0;
    for (const CreatureRecord& record : records_) {
        if (!alive(record.moniker) && record.has_talk) {
            ++dead;
        }
    }
    std::size_t skip_dead =
        dead > kKeptDeadRecords ? dead - kKeptDeadRecords : 0;
    for (const CreatureRecord& record : records_) {
        if (record.moniker == 0) {
            continue;
        }
        const bool living = alive(record.moniker);
        if (!living) {
            if (!record.has_talk) {
                continue;  // nothing a descendant inherits
            }
            if (skip_dead > 0) {
                --skip_dead;
                continue;
            }
        }
        write_record(out, record, living);
    }
    return out;
}

bool SpeechStore::read(std::string_view text) {
    clear();
    std::size_t start = 0;
    bool header = false;
    CreatureRecord* current = nullptr;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        std::string_view line = trim(text.substr(start, end - start));
        start = end + 1;
        if (!header) {
            if (line.substr(0, kHeader.size()) != kHeader) {
                return false;
            }
            int version = 0;
            if (!parse_int(trim(line.substr(kHeader.size())), 1, 999999,
                           version)) {
                return false;
            }
            header = true;
            continue;
        }
        if (line.empty() || line.front() == '#') {
            continue;
        }
        const std::string_view keyword = next_field(line);
        if (keyword == "computer") {
            current = nullptr;
            const std::string_view what = next_field(line);
            if (what == "page") {
                computer_.second_page_shown = next_field(line) == "2";
            } else if (what == "word") {
                const std::string_view which = next_field(line);
                const std::string typed = clean_name(next_field(line));
                const std::size_t i = page_word_index(which);
                if (i < kExtraWordCount) {
                    computer_.typed_words[i] = typed;
                }
            }
        } else if (keyword == "creature") {
            std::uint32_t moniker = 0;
            current = nullptr;
            if (parse_hex(next_field(line), moniker) && moniker != 0) {
                current = &record(moniker);
            }
        } else if (current == nullptr) {
            continue;
        } else if (keyword == "talk") {
            int talk = 0;
            if (parse_int(next_field(line), -100, 100, talk)) {
                current->has_talk = true;
                current->talk = talk;
            }
        } else if (keyword == "name") {
            std::uint32_t moniker = 0;
            int strength = 0;
            if (!parse_hex(next_field(line), moniker) || moniker == 0 ||
                !parse_int(next_field(line), 0, 255, strength)) {
                continue;
            }
            const std::string name = clean_name(trim(line));
            if (!name.empty()) {
                current->names.push_back(
                    {moniker, static_cast<std::uint8_t>(strength), name});
            }
        } else if (keyword == "word") {
            const std::string_view which = next_field(line);
            int strength = 0;
            if (!parse_int(next_field(line), 0, 255, strength)) {
                continue;
            }
            const std::size_t i = page_word_index(which);
            const std::string heard =
                current_word_text(clean_name(next_field(line)), i);
            const std::string said =
                current_word_text(clean_name(next_field(line)), i);
            if (heard.empty() || said.empty() || i >= kExtraWordCount) {
                continue;
            }
            if (!current->has_words) {
                // Words the file leaves out start as a newborn's.
                babble_extra_words(current->words, current->moniker, 0);
                current->has_words = true;
            }
            LearnedWordRecord& word = current->words[i];
            copy_word_text(word.recognized_word, heard);
            copy_word_text(word.response_word, said);
            word.reinforcement = static_cast<std::uint32_t>(strength);
        } else if (keyword == "memory") {
            Memory memory;
            const std::string kind(next_field(line));
            int category = 0;
            std::uint32_t about = 0;
            int slot = 0;
            int strength = 0;
            int told = 0;
            if (!memory_kind_from_name(kind.c_str(), memory.kind) ||
                !parse_int(next_field(line), -1,
                           static_cast<int>(kCategoryCount) - 1, category) ||
                !parse_hex(next_field(line), about) ||
                !parse_int(next_field(line), 0, 255, slot) ||
                !parse_int(next_field(line), 1, 255, strength) ||
                !parse_int(next_field(line), 0, 255, told) ||
                current->memories.size() >= kMemoryLimit) {
                continue;
            }
            memory.category = category;
            memory.moniker = about;
            memory.slot = static_cast<std::uint8_t>(slot);
            memory.strength = static_cast<std::uint8_t>(strength);
            memory.told = static_cast<std::uint8_t>(told);
            current->memories.push_back(memory);
        }
        // Anything else is from a later version: skipped.
    }
    if (!header) {
        clear();
    }
    return header;
}

std::string SpeechStore::write_creature(std::uint32_t moniker,
                                        std::uint32_t child) const {
    std::string out(kHeader);
    out += std::to_string(kVersion);
    out += '\n';
    if (const CreatureRecord* found = find(moniker)) {
        write_record(out, *found, true);
    } else {
        CreatureRecord empty;
        empty.moniker = moniker;
        write_record(out, empty, true);
    }
    if (child != 0 && child != moniker) {
        if (const CreatureRecord* unborn = find(child)) {
            if (unborn->has_talk) {
                write_record(out, *unborn, false);
            }
        }
    }
    return out;
}

bool SpeechStore::read_creature(std::string_view text, std::uint32_t moniker,
                                std::uint32_t child) {
    SpeechStore file;
    if (!file.read(text) || file.records().empty() || moniker == 0) {
        return false;
    }
    const CreatureRecord& source = file.records().front();
    CreatureRecord& target = record(moniker);
    target.has_talk = source.has_talk;
    target.talk = source.talk;
    target.names.clear();
    for (const KnownName& name : source.names) {
        if (name.moniker != moniker && name.moniker != source.moniker) {
            target.names.push_back(name);
        }
    }
    target.has_words = source.has_words;
    target.words = source.words;
    target.memories.clear();
    for (const Memory& memory : source.memories) {
        if (memory.moniker != moniker && memory.moniker != source.moniker) {
            target.memories.push_back(memory);
        }
    }
    if (child != 0 && child != moniker && file.records().size() > 1 &&
        file.records()[1].has_talk) {
        CreatureRecord& unborn = record(child);
        unborn.has_talk = true;
        unborn.talk = file.records()[1].talk;
    }
    return true;
}

SpeechStore& shared_speech_store() {
    static SpeechStore store;
    return store;
}

std::string world_sidecar_path(std::string_view world_path) {
    std::string path(world_path);
    const std::size_t slash = path.find_last_of("/\\");
    const std::size_t dot = path.find_last_of('.');
    if (dot != std::string::npos &&
        (slash == std::string::npos || dot > slash)) {
        path.resize(dot);
    }
    path += ".lcx";
    return path;
}

std::string export_sidecar_path(std::string_view export_path) {
    std::string path(export_path);
    path += ".lcx";
    return path;
}

bool read_text_file(const std::string& path, std::string& text) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    text.assign(std::istreambuf_iterator<char>(file),
                std::istreambuf_iterator<char>());
    return !file.bad();
}

bool write_text_file_replacing(const std::string& path,
                               const std::string& text) {
    const std::string temporary = path + ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) {
            return false;
        }
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.flush();
        if (!file) {
            file.close();
            std::remove(temporary.c_str());
            return false;
        }
    }
    if (std::rename(temporary.c_str(), path.c_str()) == 0) {
        return true;
    }
    // Windows' rename does not replace an existing file.
    std::remove(path.c_str());
    if (std::rename(temporary.c_str(), path.c_str()) == 0) {
        return true;
    }
    std::remove(temporary.c_str());
    return false;
}

}  // namespace creatures1::creatures::speech
