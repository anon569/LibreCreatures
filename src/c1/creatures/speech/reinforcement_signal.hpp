#pragma once

#include "../../brain/lobe.hpp"

#include <cstdint>

namespace creatures1::creatures::speech {

// The decision lobe's reward and punishment inputs, read from the genome's
// own rules rather than from fixed chemical numbers, so a custom genome
// that wires reinforcement differently is still read right.
//
// A lobe has four chemical inputs (rule tokens chem0..chem3, set by
// receptor genes).  Each of its two dendrite types has a reinforcement
// rule; the chemical that rule reads is what strengthens that type's
// links.  The lobe's state rule adds one type's sum and subtracts the
// other's: the added type excites, the subtracted one inhibits.  Reward is
// the chemical that grows the exciting type, punishment the one that grows
// the inhibiting type.  In the stock genome type 0 excites and is grown by
// Reward (chem0), type 1 inhibits and is grown by Punishment (chem1);
// scripts/brain_concepts.py reads the same rules the same way.
struct ReinforcementChannels {
    int reward = -1;      // chemical input 0..3, or -1 when not identified
    int punishment = -1;

    bool known() const { return reward >= 0 && punishment >= 0; }
};

// The first chemN token of a rule (0..3), or -1.  Tokens after <end> are
// not part of the rule.
int rule_chemical_input(const brain::SVRule& rule);

// +1 when the state rule adds type<type> (first operand or after PLUS), -1
// when it subtracts it (after MINUS), 0 when it does not say.
int dendrite_type_sign(const brain::SVRule& state_rule, int type);

ReinforcementChannels identify_reinforcement_channels(
    const brain::SVRule& state_rule,
    const brain::SVRule& type0_reinforce_rule,
    const brain::SVRule& type1_reinforce_rule);

ReinforcementChannels identify_reinforcement_channels(
    const brain::Lobe& decision_lobe);

// The current level of one identified input; 0 when not identified.
std::uint8_t channel_level(const brain::Lobe& lobe, int channel);

}  // namespace creatures1::creatures::speech
