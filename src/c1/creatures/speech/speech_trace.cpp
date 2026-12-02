#include "speech_trace.hpp"

#include "snapshot.hpp"

#include "../../common/lab_trace.hpp"
#include "../creature.hpp"
#include "../../objects/object.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

namespace creatures1::creatures::speech {

const char* occasion_name(Occasion occasion) {
    switch (occasion) {
    case Occasion::script:
        return "script";
    case Occasion::spontaneous:
        return "spontaneous";
    case Occasion::asked_what:
        return "what";
    case Occasion::echo:
        return "echo";
    case Occasion::urge:
        return "urge";
    case Occasion::answer:
        return "answer";
    case Occasion::conversation:
        return "conversation";
    case Occasion::recall:
        return "recall";
    case Occasion::dream:
        return "dream";
    }
    return "?";
}

void trace_speech(const Creature& creature, Occasion occasion,
                  std::string_view phrase, int attended_category,
                  const char* detail) {
    if (!common::lab_trace_enabled(common::LabTrace::speech)) {
        return;
    }
    // The three strongest drives, strongest first.
    const auto& levels = creature.control_state().goal_direction_drive_levels;
    std::array<std::size_t, kDriveCount> order{};
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) {
                         return levels[a] > levels[b];
                     });
    std::string drives;
    for (std::size_t i = 0; i < 3; ++i) {
        char item[16];
        std::snprintf(item, sizeof item, "%s%u:%u", i == 0 ? "" : ",",
                      static_cast<unsigned>(order[i]),
                      static_cast<unsigned>(levels[order[i]]));
        drives += item;
    }
    const std::string said(phrase);
    common::lab_trace(
        common::LabTrace::speech,
        "moniker=%08lx why=%s said=\"%s\" act=%d target=%08x att=%d "
        "drives=%s%s%s",
        static_cast<unsigned long>(creature.skeleton().genome_source_filename),
        occasion_name(occasion), said.c_str(),
        static_cast<int>(
            static_cast<std::int8_t>(creature.selected_action_id() & 0xffu)),
        creature.motion_link() == nullptr
            ? 0u
            : static_cast<unsigned>(creature.motion_link()->classifier_base()),
        attended_category, drives.c_str(), detail == nullptr ? "" : " ",
        detail == nullptr ? "" : detail);
}

}  // namespace creatures1::creatures::speech
