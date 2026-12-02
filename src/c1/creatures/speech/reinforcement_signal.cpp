#include "reinforcement_signal.hpp"

#include "../../brain/rules.hpp"

namespace creatures1::creatures::speech {

namespace {

using brain::SVRuleToken;

SVRuleToken token_at(const brain::SVRule& rule, std::size_t index) {
    // CLobeRuleExpression::LoadFromGenome stores each token modulo 30.
    return static_cast<SVRuleToken>(rule.tokens[index] % 30);
}

}  // namespace

int rule_chemical_input(const brain::SVRule& rule) {
    for (std::size_t i = 0; i < rule.tokens.size(); ++i) {
        const SVRuleToken token = token_at(rule, i);
        if (token == SVRuleToken::end) {
            break;
        }
        if (token >= SVRuleToken::chem0 && token <= SVRuleToken::chem3) {
            return static_cast<int>(token) -
                   static_cast<int>(SVRuleToken::chem0);
        }
    }
    return -1;
}

int dendrite_type_sign(const brain::SVRule& state_rule, int type) {
    const SVRuleToken wanted = type == 0 ? SVRuleToken::type0
                                         : SVRuleToken::type1;
    const SVRuleToken anded = type == 0 ? SVRuleToken::anded0
                                        : SVRuleToken::anded1;
    for (std::size_t i = 0; i < state_rule.tokens.size(); ++i) {
        const SVRuleToken token = token_at(state_rule, i);
        if (token == SVRuleToken::end) {
            break;
        }
        if (token != wanted && token != anded) {
            continue;
        }
        if (i == 0) {
            return 1;
        }
        const SVRuleToken before = token_at(state_rule, i - 1);
        if (before == SVRuleToken::plus) {
            return 1;
        }
        if (before == SVRuleToken::minus) {
            return -1;
        }
        return 0;
    }
    return 0;
}

ReinforcementChannels identify_reinforcement_channels(
    const brain::SVRule& state_rule,
    const brain::SVRule& type0_reinforce_rule,
    const brain::SVRule& type1_reinforce_rule) {
    const int sign0 = dendrite_type_sign(state_rule, 0);
    const int sign1 = dendrite_type_sign(state_rule, 1);
    const int chem0 = rule_chemical_input(type0_reinforce_rule);
    const int chem1 = rule_chemical_input(type1_reinforce_rule);

    ReinforcementChannels channels;
    if (sign0 == 1 && sign1 == -1) {
        channels.reward = chem0;
        channels.punishment = chem1;
    } else if (sign0 == -1 && sign1 == 1) {
        channels.reward = chem1;
        channels.punishment = chem0;
    }
    if (channels.reward == channels.punishment) {
        // One chemical grows both kinds of link: it is neither.
        channels = {};
    }
    return channels;
}

ReinforcementChannels identify_reinforcement_channels(
    const brain::Lobe& decision_lobe) {
    return identify_reinforcement_channels(
        decision_lobe.state_rule(),
        decision_lobe.dendrite_type(0).reinforce_svrule,
        decision_lobe.dendrite_type(1).reinforce_svrule);
}

std::uint8_t channel_level(const brain::Lobe& lobe, int channel) {
    if (channel < 0 || channel > 3) {
        return 0;
    }
    return lobe.chemical_inputs()[static_cast<std::size_t>(channel)];
}

}  // namespace creatures1::creatures::speech
