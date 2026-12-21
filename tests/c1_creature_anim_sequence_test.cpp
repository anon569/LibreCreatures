// `anim [...]` on a creature: how long a sequence the skeleton accepts, and
// where the macro goes on afterwards.
//
// The original (Skeleton::ParseAnimationSequence @0043beb0) copies the
// sequence into the 32-byte buffer at +0xa8 without a limit and then writes
// the terminator.  32 characters fill the buffer and the terminator lands on
// the cursor field after it (+0xc8), which the parser resets, so 32
// characters work there; from 33 the original writes over its own cursor.

#include "../src/c1/creatures/skeleton.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using namespace creatures1::creatures;

namespace {

struct Parsed {
    bool accepted = false;
    std::string rest;  // script text after the returned cursor
};

// Parses `[<sequence>],setv obv1 5` the way the `anim` command hands it
// over: the cursor at '[' and the end of the readable script buffer.
Parsed parse(Skeleton& skeleton, const std::string& text) {
    std::string script = text + ",setv obv1 5";
    char* begin = script.data();
    const char* end = script.data() + script.size();
    char* next = skeleton.parse_animation_sequence(begin, end);
    Parsed parsed;
    parsed.accepted = next != nullptr;
    if (next != nullptr) {
        parsed.rest.assign(static_cast<const char*>(next), end);
    }
    return parsed;
}

std::string sequence_of(std::size_t length) {
    std::string sequence;
    for (std::size_t i = 0; i < length; ++i) {
        sequence += static_cast<char>('0' + i % 10);
    }
    return sequence;
}

std::string stored(const Skeleton& skeleton) {
    const auto& buffer = skeleton.animation_sequence;
    return std::string(buffer.data(), strnlen(buffer.data(), buffer.size()));
}

}  // namespace

int main() {
    Skeleton skeleton;

    // 31 characters: stored with a terminator; the macro goes on after "],".
    Parsed parsed = parse(skeleton, "[" + sequence_of(31) + "]");
    assert(parsed.accepted);
    assert(parsed.rest == "setv obv1 5");
    assert(stored(skeleton) == sequence_of(31));
    assert(skeleton.animation_sequence[31] == '\0');
    assert(skeleton.animation_cursor == 0);

    // 32 characters fill the buffer: all kept, no terminator, and the macro
    // goes on after "]," as in the original.
    parsed = parse(skeleton, "[" + sequence_of(32) + "]");
    assert(parsed.accepted);
    assert(parsed.rest == "setv obv1 5");
    assert(stored(skeleton) == sequence_of(32));
    assert(!skeleton.is_animation_sequence_complete());
    skeleton.animation_cursor = 30;
    assert(!skeleton.is_animation_sequence_complete());
    skeleton.animation_cursor = 32;  // past the last entry: the buffer's end
    assert(skeleton.is_animation_sequence_complete());

    // A full sequence that loops: R at the last entry's place.
    parsed = parse(skeleton, "[010203040506070809101112131415R0]");
    assert(parsed.accepted);
    assert(parsed.rest == "setv obv1 5");
    assert(skeleton.animation_sequence[30] == 'R');

    // A shorter sequence after a full one ends at its own terminator.
    parsed = parse(skeleton, "[0102R]");
    assert(parsed.accepted);
    assert(stored(skeleton) == "0102R");
    assert(skeleton.animation_sequence[5] == '\0');

    // 33 and 40 characters (the original writes over its cursor) and a
    // missing ']' are refused.
    assert(!parse(skeleton, "[" + sequence_of(33) + "]").accepted);
    assert(!parse(skeleton, "[" + sequence_of(40) + "]").accepted);
    {
        std::string script = "[0102";
        char* next = skeleton.parse_animation_sequence(
            script.data(), script.data() + script.size());
        assert(next == nullptr);
    }

    // An empty sequence.
    parsed = parse(skeleton, "[]");
    assert(parsed.accepted);
    assert(parsed.rest == "setv obv1 5");
    assert(skeleton.is_animation_sequence_complete());

    std::puts("c1_creature_anim_sequence_test: ok");
    return 0;
}
