#pragma once

#include "speech_types.hpp"

#include <string_view>

namespace creatures1::creatures {
class Creature;
}

namespace creatures1::creatures::speech {

// Lab trace (category "speech"): one line per phrase a creature says, with
// why it said it, its strongest drives, its action and what it attends to:
//
//   moniker=<hex> why=<occasion> said="<phrase>" act=<action>
//       target=<classifier of what it attends to, 0 for nothing>
//       att=<attention category, -1 when not worked out>
//       drives=<drive>:<level>,... (the three strongest) [<detail>]
//
// Only observes: it calls no host and draws no random number.
void trace_speech(const Creature& creature, Occasion occasion,
                  std::string_view phrase, int attended_category = -1,
                  const char* detail = nullptr);

}  // namespace creatures1::creatures::speech
