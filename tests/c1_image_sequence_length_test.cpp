// `anim [...]` on a simple object or compound part: how long a sequence the
// entity accepts, and how a sequence that fills the whole buffer plays.
//
// The original (SimpleObject::ParseImageSequence @00429420, the compound
// part's @0042b8b0) copies the sequence into a 32-byte buffer without a limit
// and then writes the terminator, so 32 characters work there and 33 write
// sequence bytes past the buffer.

#include "objects/entity.hpp"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

namespace c1 = creatures1;
using c1::objects::Entity;

namespace {

class NullRedraw final : public c1::objects::EntityImageSequenceRenderHost {
public:
    void redraw_image_sequence_change(Entity&, const c1::world::WorldRect&,
                                      const c1::world::WorldRect&) override {
        ++redraws;
    }
    int redraws = 0;
};

struct Parsed {
    bool accepted = false;
    std::string rest;  // script text after the returned cursor
};

// Parses `[<sequence>],setv obv1 5` the way the `anim` command hands it
// over: the cursor at '[' and the end of the readable script buffer.
Parsed parse(Entity& entity, const std::string& sequence) {
    std::string script = "[" + sequence + "],setv obv1 5";
    char* begin = script.data();
    const char* end = script.data() + script.size();
    char* next = entity.parse_image_sequence(begin, end);
    Parsed parsed;
    parsed.accepted = next != nullptr;
    if (next != nullptr) {
        assert(next >= begin && next <= end);
        parsed.rest.assign(static_cast<const char*>(next), end);
    }
    return parsed;
}

// Frames shown by advancing until the sequence is empty, at most `limit`.
std::vector<int> play(Entity& entity, std::size_t limit) {
    NullRedraw redraw;
    std::vector<int> frames;
    while (!entity.image_sequence_is_empty() && frames.size() < limit) {
        entity.advance_image_sequence(redraw);
        frames.push_back(entity.current_image_index());
    }
    return frames;
}

void lengths_around_the_buffer_size() {
    {
        Entity entity;
        const Parsed parsed = parse(entity, std::string(31, '1'));
        assert(parsed.accepted);
        assert(parsed.rest == "setv obv1 5");
        assert(play(entity, 100) == std::vector<int>(31, 1));
    }
    {
        // Exactly 32: accepted, the script goes on after the bracket, and
        // all 32 frames play before the sequence ends.
        Entity entity;
        const Parsed parsed = parse(entity, std::string(32, '2'));
        assert(parsed.accepted);
        assert(parsed.rest == "setv obv1 5");
        assert(play(entity, 100) == std::vector<int>(32, 2));
        assert(entity.image_sequence_is_empty());
    }
    {
        // 33 and more would write past the original's buffer: refused.
        Entity entity;
        assert(!parse(entity, std::string(33, '3')).accepted);
        assert(!parse(entity, std::string(40, '3')).accepted);
    }
    {
        // A missing ']' is still refused at every length.
        Entity entity;
        std::string script = "[" + std::string(32, '4');
        assert(entity.parse_image_sequence(script.data(),
                                           script.data() + script.size()) ==
               nullptr);
    }
    std::printf("image_sequence case=lengths ok\n");
}

// The Teaching Angel sequence: 31 frames and a closing R, 32 characters.
// It loops instead of ending.
void full_buffer_sequence_loops_on_r() {
    Entity entity;
    const std::string sequence = "0000002000000001111111131111111R";
    assert(sequence.size() == 32);
    assert(parse(entity, sequence).accepted);
    const std::vector<int> frames = play(entity, 62);
    assert(frames.size() == 62);
    for (std::size_t index = 0; index < frames.size(); ++index) {
        assert(frames[index] == sequence[index % 31] - '0');
    }
    assert(!entity.image_sequence_is_empty());
    std::printf("image_sequence case=full_buffer_loop ok\n");
}

// A shorter sequence after a full one ends at its own terminator, not at
// the old sequence's bytes.
void shorter_sequence_after_a_full_one() {
    Entity entity;
    assert(parse(entity, std::string(32, '5')).accepted);
    assert(parse(entity, "67").accepted);
    assert(play(entity, 100) == (std::vector<int>{6, 7}));
    std::printf("image_sequence case=shorter_after_full ok\n");
}

} // namespace

int main() {
    lengths_around_the_buffer_size();
    full_buffer_sequence_loops_on_r();
    shorter_sequence_after_a_full_one();
    return 0;
}
