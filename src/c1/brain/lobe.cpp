#include "lobe.hpp"
#include "neuron.hpp"
#include "../common/compat.hpp"
#include "../common/lab_trace.hpp"
#include "rules.hpp"
#include "brain.hpp"
#include "brain_recorder.hpp"
#include "../../../include/C1BiochemistrySelectorData.hpp"
#include <algorithm>
#include <cstdlib>
#include <utility>

namespace creatures1::brain {

namespace {

bool g_extended_brain_grid = false;

std::uint32_t normalize_grid_offset(std::uint8_t encoded) {
    return encoded < 0x40u ? encoded : encoded & 0x3fu;
}

std::uint32_t normalize_grid_extent(std::uint8_t encoded) {
    // CLobe::LoadGenome @004025d0 keeps 1..63 and maps any other byte to
    // (encoded % 63) + 1: 0 gives 1, 64 gives 2.
    return encoded >= 1u && encoded <= 63u
               ? encoded
               : (static_cast<std::uint32_t>(encoded) % 63u) + 1u;
}

std::uint32_t minimum_grid_area(StandardLobeIndex lobe_index) {
    switch (lobe_index) {
    case StandardLobeIndex::drive:
    case StandardLobeIndex::verb:
    case StandardLobeIndex::decision:
        return 0x10u;
    case StandardLobeIndex::stimulus_source:
    case StandardLobeIndex::noun:
    case StandardLobeIndex::attention:
        return 0x28u;
    case StandardLobeIndex::general_sensory:
        return 0x20u;
    case StandardLobeIndex::perception:
    case StandardLobeIndex::concept_lobe:
        return 0u;
    }
    return 0u;
}

std::uint8_t sample_connection_count(
    const DendriteType& rule) {
    const int range = static_cast<int>(rule.max_dendrites) -
                      static_cast<int>(rule.min_dendrites);
    const int sample_limit = range + 1;
    const int first_sample = std::rand() % sample_limit;

    int offset = first_sample;
    switch (rule.spread) {
    case DendriteSpread::uniform:
        break;
    case DendriteSpread::two_sample_average:
        offset = (first_sample + std::rand() % sample_limit) / 2;
        break;
    // AllocateRuntimeState @00402840 takes |a + (b - range)| for these two,
    // not |a - b|: the same distribution, but not the same count per draw.
    case DendriteSpread::two_sample_absolute_difference:
        offset = first_sample + (std::rand() % sample_limit - range);
        offset = offset < 0 ? -offset : offset;
        break;
    case DendriteSpread::two_sample_complement_difference:
        offset = first_sample + (std::rand() % sample_limit - range);
        offset = offset < 0 ? -offset : offset;
        offset = range - offset;
        break;
    }

    return static_cast<std::uint8_t>(
        static_cast<int>(rule.min_dendrites) + offset);
}

constexpr std::size_t kRuleRegisterCount = 22;
constexpr std::uint8_t kFirstOperator =
    static_cast<std::uint8_t>(SVRuleToken::true_);

using RuleRegisters = std::array<std::uint8_t, kRuleRegisterCount>;

std::uint8_t evaluate_rule_expression(const SVRule& expression,
                                      const RuleRegisters& registers) {
    std::uint8_t accumulator = 0;
    std::size_t token_index = 0;
    while (token_index < expression.tokens.size()) {
        const std::uint8_t token = expression.tokens[token_index];
        if (token == static_cast<std::uint8_t>(SVRuleToken::end)) {
            break;
        }

        if (token < kFirstOperator) {
            if (token < registers.size()) {
                accumulator = registers[token];
            }
            ++token_index;
            continue;
        }

        switch (static_cast<SVRuleToken>(token)) {
        case SVRuleToken::true_:
            if (accumulator == 0) {
                return accumulator;
            }
            ++token_index;
            break;
        case SVRuleToken::plus:
        case SVRuleToken::minus:
        case SVRuleToken::times: {
            if (token_index + 1 >= expression.tokens.size()) {
                return accumulator;
            }
            const std::uint8_t operand_token =
                expression.tokens[token_index + 1];
            const std::uint8_t operand =
                operand_token < registers.size() ? registers[operand_token] : 0;
            if (static_cast<SVRuleToken>(token) == SVRuleToken::plus) {
                const unsigned int sum = accumulator + operand;
                accumulator = static_cast<std::uint8_t>(
                    std::min(sum, static_cast<unsigned int>(0xff)));
            } else if (static_cast<SVRuleToken>(token) ==
                       SVRuleToken::minus) {
                accumulator = accumulator < operand
                                  ? 0
                                  : static_cast<std::uint8_t>(accumulator - operand);
            } else {
                accumulator = static_cast<std::uint8_t>(
                    (static_cast<unsigned int>(accumulator) * operand) >> 8);
            }
            token_index += 2;
            break;
        }
        case SVRuleToken::incr:
            if (accumulator != 0xff) {
                ++accumulator;
            }
            ++token_index;
            break;
        case SVRuleToken::decr:
            if (accumulator != 0) {
                --accumulator;
            }
            ++token_index;
            break;
        case SVRuleToken::unused_28:
        case SVRuleToken::unused_29:
        default:
            // The native switch has no arm for 0x1c or 0x1d; both simply
            // advance the cursor.
            ++token_index;
            break;
        }
    }
    return accumulator;
}

bool selector_matches_tick(std::uint8_t selector, std::uint32_t tick) {
    const std::size_t index = selector >> 3;
    return (g_biochemistry_tick_selector_masks[index] & tick) ==
           g_biochemistry_tick_selector_masks[index];
}

std::uint8_t decay_byte(std::uint8_t value, std::uint8_t selector) {
    const std::size_t index = selector >> 3;
    return static_cast<std::uint8_t>(
        (static_cast<std::uint32_t>(value) *
         g_biochemistry_tick_selector_q16_multipliers[index]) >> 16);
}

std::uint8_t random_inclusive(std::uint8_t minimum, std::uint8_t maximum) {
    const int range = static_cast<int>(maximum) -
                      static_cast<int>(minimum) + 1;
    return static_cast<std::uint8_t>(
        static_cast<int>(minimum) + std::rand() % range);
}

} // namespace

Lobe::Lobe() = default;

Lobe::~Lobe() = default;

void set_extended_brain_grid(bool enabled) {
    g_extended_brain_grid = enabled;
}

bool extended_brain_grid() {
    return g_extended_brain_grid;
}

void Lobe::load_genome(Genome& genome, StandardLobeIndex lobe_index) {
    const bool extended = g_extended_brain_grid;
    const std::uint8_t encoded_x = genome.read_next_gene_byte();
    const std::uint8_t encoded_y = genome.read_next_gene_byte();
    grid_x_offset = extended ? encoded_x : normalize_grid_offset(encoded_x);
    grid_y_offset = extended ? encoded_y : normalize_grid_offset(encoded_y);

    grid_width = normalize_grid_extent(genome.read_next_gene_byte());
    grid_height = normalize_grid_extent(genome.read_next_gene_byte());

    if (!extended && grid_x_offset + grid_width > 0x40u) {
        grid_x_offset = 0x40u - grid_width;
    }
    if (!extended && grid_y_offset + grid_height > 0x40u) {
        grid_y_offset = 0x40u - grid_height;
    }

    const std::uint32_t minimum_area = minimum_grid_area(lobe_index);
    while (minimum_area != 0u && grid_width * grid_height < minimum_area) {
        ++grid_width;
    }

    // CLobe::LoadGenome clamps an oversized lobe to the canonical 32x32
    // area.  It does not expand the ordinary 16/40-cell minimum lobes: the
    // native signed comparison is `grid_area > 0x400`, not `<`.  The latter
    // was an inverted translation and made every newly loaded creature's
    // drive/verb/noun/etc. lobes 1024 neurons wide, which also made its
    // archive grow by megabytes.
    // Only lobes 1 to 7 reach that clamp in @004025d0: the perception lobe,
    // the concept lobe and any lobe after it keep their size.
    const std::uint32_t grid_area = grid_width * grid_height;
    if (minimum_area != 0u && grid_area > 0x400u) {
        grid_width = 0x20u;
        grid_height = 0x20u;
    }

    // On the extended grid the lobe is kept inside it at its final size.  (C1
    // pulls it back before widening it, above, so a widened lobe can run off
    // the standard grid; on the extended grid that would run past what the
    // brain report can say.)
    if (extended) {
        if (grid_x_offset + grid_width > kExtendedBrainGridExtent) {
            grid_x_offset = kExtendedBrainGridExtent - grid_width;
        }
        if (grid_y_offset + grid_height > kExtendedBrainGridExtent) {
            grid_y_offset = kExtendedBrainGridExtent - grid_height;
        }
    }

    auto encoded_perception_state = genome.read_next_gene_byte();
    if (encoded_perception_state > 2u) {
        encoded_perception_state = static_cast<std::uint8_t>(
            encoded_perception_state % 3u);
    }
    percept_state = static_cast<PerceptionCopyState>(encoded_perception_state);

    activation_threshold = genome.read_next_gene_byte();
    activation_relaxation_selector = genome.read_next_gene_byte();
    activation_baseline = genome.read_next_gene_byte();
    input_gain = genome.read_next_gene_byte();
    state_svrule.load_from_genome(genome);
    winner_take_all_flags = genome.read_next_gene_byte();

    for (DendriteType& rule : dendrite_types) {
        rule.load_from_genome(genome);
    }
}

void Lobe::allocate_runtime_state() {
    // LibreCreatures deviation: AllocateRuntimeState @00402840 takes its
    // neuron and dendrite arrays from operator new[] and never sets a
    // neuron's firing and activation or a dendrite's susceptibility, so a new
    // brain starts with whatever the heap held there.  Here they start at 0,
    // as on fresh heap memory (row 82).
    neuron_count = grid_width * grid_height;
    neurons = std::make_unique<LobeNeuron[]>(neuron_count);
    active_neurons = std::make_unique<LobeNeuron*[]>(neuron_count);
    connections.reset();
    total_connection_count = 0;

    for (std::uint32_t y = 0; y < grid_height; ++y) {
        for (std::uint32_t x = 0; x < grid_width; ++x) {
            LobeNeuron& neuron = neurons[y * grid_width + x];
            neuron.grid_x = static_cast<std::uint8_t>(x);
            neuron.grid_y = static_cast<std::uint8_t>(y);
        }
    }
    // AllocateRuntimeState @00402840 draws the type 0 counts of every
    // neuron, then the type 1 counts, so each count takes the same rand
    // draw as in C1.
    for (std::uint32_t index = 0; index < neuron_count; ++index) {
        neurons[index].type0_dendrite_count =
            sample_connection_count(dendrite_types[0]);
        total_connection_count += neurons[index].type0_dendrite_count;
    }
    for (std::uint32_t index = 0; index < neuron_count; ++index) {
        neurons[index].type1_dendrite_count =
            sample_connection_count(dendrite_types[1]);
        total_connection_count += neurons[index].type1_dendrite_count;
    }

    if (total_connection_count != 0) {
        connections = std::make_unique<Dendrite[]>(
            total_connection_count);
    }

    Dendrite* connection_cursor = connections.get();
    for (std::uint32_t index = 0; index < neuron_count; ++index) {
        LobeNeuron& neuron = neurons[index];
        neuron.type0_dendrites = connection_cursor;
        connection_cursor += neuron.type0_dendrite_count;
        neuron.type1_dendrites = connection_cursor;
        connection_cursor += neuron.type1_dendrite_count;
    }
}

void Lobe::update_early_phase(const Brain* brain, std::uint32_t tick) {
    (void)brain;

    // A lobe is *expected* to be updated only after its runtime neuron
    // array has been allocated, but this is not actually guaranteed --
    // see the active_fraction guard below, added after a real zero-count
    // crash.
    const std::uint32_t count = neuron_count;
    std::uint32_t active_count = 0;
    active_neuron_count_ = 0;

    for (std::uint32_t index = 0; index < count; ++index) {
        LobeNeuron& neuron = neurons[index];
        const int activation_minus_threshold =
            static_cast<int>(neuron.activation) -
            static_cast<int>(activation_threshold);

        if (activation_minus_threshold < 1) {
            neuron.firing_strength = 0;
        } else {
            neuron.firing_strength =
                static_cast<std::uint8_t>(activation_minus_threshold);
            ++active_count;
            active_neurons[active_neuron_count_] = &neuron;
            ++active_neuron_count_;
        }

        std::uint8_t current_activation = neuron.activation;
        if (current_activation != activation_baseline) {
            const std::uint8_t selector = activation_relaxation_selector >> 3;
            const std::uint32_t selector_mask =
                g_biochemistry_tick_selector_masks[selector];
            if ((selector_mask & tick) == selector_mask) {
                const int difference =
                    static_cast<int>(current_activation) -
                    static_cast<int>(activation_baseline);
                const std::uint32_t magnitude =
                    static_cast<std::uint32_t>(difference < 0 ? -difference : difference);
                const auto relaxation_delta = static_cast<std::int8_t>(
                    (magnitude *
                     g_biochemistry_tick_selector_q16_multipliers[selector]) >> 16);
                if (activation_baseline < current_activation) {
                    current_activation = static_cast<std::uint8_t>(
                        static_cast<int>(activation_baseline) + relaxation_delta);
                } else {
                    current_activation = static_cast<std::uint8_t>(
                        static_cast<int>(activation_baseline) - relaxation_delta);
                }
            }
        }
        neuron.activation = current_activation;
    }

    // Native (CLobe::UpdateEarlyPhase @ 0x00405010) divides unconditionally
    // here too -- CLobe::CLobe default-constructs neuron_count to 0, and a
    // lobe only ever reaches this update with a real neuron array once it
    // has genuinely loaded a genome, so native never hits count==0 in
    // practice. This project's own update_late_phase, right below, already
    // guards the identical (active_neuron_count << 8) / neuron_count
    // division for exactly that reason -- this one was just missed.
    // Confirmed via a real crash dump (STATUS_INTEGER_DIVIDE_BY_ZERO,
    // 2026-09-14): whatever upstream state produced a zero-neuron lobe
    // here, native's own code offers no protection against it either, so
    // clamping to 0 instead of dividing is the only safe translation
    // regardless of that root cause.
    const int active_fraction_raw =
        count == 0
            ? 0
            : static_cast<int>(active_count << 8) / static_cast<int>(count);
    active_fraction = static_cast<std::uint8_t>(active_fraction_raw > 0xff
                                                    ? 0xff
                                                    : active_fraction_raw);

    if (active_neuron_count_ != 0 &&
        (winner_take_all_flags &
         static_cast<std::uint8_t>(WinnerTakeAllFlag::enabled)) != 0) {
        LobeNeuron* winner = &neurons[0];
        std::uint8_t winner_strength = 0;
        for (std::uint32_t index = 0; index < count; ++index) {
            LobeNeuron& neuron = neurons[index];
            if (neuron.winner_take_all_excluded == 0 &&
                winner_strength < neuron.firing_strength) {
                winner = &neuron;
                winner_strength = neuron.firing_strength;
            }
            neuron.firing_strength = 0;
        }
        if (winner_strength != 0) {
            winner->firing_strength = winner_strength;
        }
    }
}

void Lobe::update_late_phase(Brain* brain, std::uint32_t tick) {
    RuleRegisters registers{};
    registers[5] = late_phase_runtime_state.token_evaluation_state[0];
    registers[6] = late_phase_runtime_state.token_evaluation_state[1];
    registers[7] = late_phase_runtime_state.token_evaluation_state[2];
    registers[8] = late_phase_runtime_state.token_evaluation_state[3];
    registers[0] = 0;
    registers[1] = 0;
    registers[2] = 1;
    registers[3] = 0x40;
    registers[4] = 0xff;
    registers[9] = 0;
    registers[10] = 0;
    registers[11] = 0;
    registers[12] = 0;
    registers[13] = 0;
    registers[14] = 0;
    registers[15] = 0;

    active_neuron_count_ = 0;
    std::array<std::uint32_t, 2> migration_candidates{0xffffffffu,
                                                       0xffffffffu};
    for (std::size_t rule_index = 0; rule_index < 2; ++rule_index) {
        late_phase_runtime_state.per_type_loose_dendrite_count[rule_index] =
            dendrite_types[rule_index].migration ==
                    MigrationMode::attach_loose_dendrites
                ? 0xff
                : 0;
    }

    // Lab only (C1_BRAIN_RECORD): a winner-take-all lobe (decision,
    // attention) reports how it summed its inputs, for the 'V' record.
    const bool record_votes =
        g_brain_votes_wanted &&
        (winner_take_all_flags &
         static_cast<std::uint8_t>(WinnerTakeAllFlag::enabled)) != 0;
    if (record_votes) {
        begin_lobe_votes(brain, *this);
    }
    // Lab only: the dendrite updates go into one 'U' record, with what each
    // type's susceptibility decays by this tick.
    if (g_brain_events_wanted) {
        std::array<std::uint32_t, 2> suscept_decay{};
        for (std::size_t rule_index = 0; rule_index < 2; ++rule_index) {
            const std::uint8_t selector = dendrite_types[rule_index].relax_suscept;
            if (selector_matches_tick(selector, tick)) {
                suscept_decay[rule_index] =
                    g_biochemistry_tick_selector_q16_multipliers[selector >> 3];
            }
        }
        begin_lobe_update(brain, *this, tick, suscept_decay);
    }

    for (std::uint32_t neuron_index = 0; neuron_index < neuron_count;
         ++neuron_index) {
        LobeNeuron& neuron = neurons[neuron_index];
        registers[9] = neuron.activation;
        registers[10] = neuron.firing_strength;
        registers[11] = activation_threshold;
        // Native stops at the first rule with no connections rather than
        // skipping it, so an empty rule 0 left rule 1 unevaluated even when
        // rule 1 had connections of its own, and either empty rule left its
        // register pair holding the *previous neuron's* values instead of
        // zeroes -- one neuron's activation could depend on an unrelated
        // neuron's leftover connectivity data. Confirmed as a genuine C1
        // implementation bug, not an intentional neural-net property: reset
        // both pairs per neuron and evaluate each rule independently of the
        // other's connection count.  (original-bugs.md row 2)
        if (LC_FIX(2)) {
            registers[12] = 0;
            registers[13] = 0;
            registers[14] = 0;
            registers[15] = 0;
        }

        int raw_sums[2] = {0, 0};
        // One input-register pair per connection rule: register 12+i is the
        // gain-scaled weighted sum of that rule's firing targets, and 14+i is
        // the same value gated on *every* target firing.
        for (std::size_t rule_index = 0; rule_index < 2; ++rule_index) {
            Dendrite* connection_array =
                rule_index == 0 ? neuron.type0_dendrites
                                : neuron.type1_dendrites;
            const std::uint8_t connection_count =
                rule_index == 0 ? neuron.type0_dendrite_count
                                : neuron.type1_dendrite_count;
            if (connection_count == 0) {
                if (!LC_FIX(2)) {
                    break;  // native: the other rule is not evaluated
                }
                continue;
            }

            int weighted_sum = 0;
            std::uint8_t all_targets_firing = 0xff;
            for (std::uint8_t index = 0; index < connection_count; ++index) {
                const Dendrite& input = connection_array[index];
                const std::uint8_t target_strength =
                    input.source == nullptr
                        ? 0
                        : input.source->firing_strength;
                if (target_strength == 0) {
                    all_targets_firing = 0;
                } else {
                    const int contribution = (input.stw * target_strength) >> 8;
                    weighted_sum += contribution;
                    if (record_votes) {
                        record_vote(brain, input,
                                    static_cast<std::uint8_t>(contribution));
                    }
                }
            }
            raw_sums[rule_index] = weighted_sum;
            weighted_sum = std::clamp(weighted_sum, 0, 0xff);
            const std::uint8_t scaled_sum = static_cast<std::uint8_t>(
                (static_cast<unsigned int>(input_gain) * weighted_sum) >> 8);
            registers[12 + rule_index] = scaled_sum;
            registers[14 + rule_index] =
                static_cast<std::uint8_t>(all_targets_firing & scaled_sum);
        }

        // Trial: a sum past the ceiling takes the same amount off both sides,
        // so their difference stays (decision lobe only).
        static const bool keep_difference =
            std::getenv("C1_TEST_VOTE_CEILING") != nullptr;
        if (keep_difference && brain != nullptr && this == &brain->lobe(6) &&
            std::max(raw_sums[0], raw_sums[1]) > 0xff) {
            const int excess =
                std::min(std::max(raw_sums[0], raw_sums[1]) - 0xff,
                         std::min(raw_sums[0], raw_sums[1]));
            for (int side = 0; side < 2; ++side) {
                registers[12 + side] = static_cast<std::uint8_t>(
                    (static_cast<unsigned int>(input_gain) *
                     std::clamp(raw_sums[side] - excess, 0, 0xff)) >>
                    8);
            }
        }

        if (record_votes) {
            record_neuron_sums(brain, *this, neuron_index, registers[12],
                               registers[13]);
        }
        registers[9] = evaluate_rule_expression(state_svrule, registers);
        neuron.activation = registers[9];
        const int strength = static_cast<int>(registers[9]) -
                             static_cast<int>(activation_threshold);
        if (strength < 1) {
            neuron.firing_strength = 0;
        } else {
            neuron.firing_strength = static_cast<std::uint8_t>(strength);
            if (active_neurons != nullptr) {
                active_neurons[active_neuron_count_] = &neuron;
            }
            ++active_neuron_count_;
        }

        if (neuron.activation != activation_baseline &&
            selector_matches_tick(activation_relaxation_selector, tick)) {
            const int difference = static_cast<int>(neuron.activation) -
                                   static_cast<int>(activation_baseline);
            const std::uint32_t magnitude =
                static_cast<std::uint32_t>(difference < 0 ? -difference
                                                          : difference);
            const std::size_t selector = activation_relaxation_selector >> 3;
            const std::uint8_t delta = static_cast<std::uint8_t>(
                (magnitude * g_biochemistry_tick_selector_q16_multipliers[
                                  selector]) >>
                16);
            neuron.activation = activation_baseline < neuron.activation
                                    ? static_cast<std::uint8_t>(
                                          activation_baseline + delta)
                                    : static_cast<std::uint8_t>(
                                          activation_baseline - delta);
        }

        for (std::size_t rule_index = 0; rule_index < 2; ++rule_index) {
            DendriteType& rule = dendrite_types[rule_index];
            Dendrite* connection_array =
                rule_index == 0 ? neuron.type0_dendrites
                                : neuron.type1_dendrites;
            const std::uint8_t connection_count =
                rule_index == 0 ? neuron.type0_dendrite_count
                                : neuron.type1_dendrite_count;
            int loose_connection_count = 0;
            for (std::uint8_t connection_index = 0;
                 connection_index < connection_count; ++connection_index) {
                Dendrite& connection = connection_array[connection_index];

                // Native UpdateLatePhase @00405450..0040547d loads this
                // connection's live state into the SVRule register file
                // (ESP+0x4c) before evaluating any of its rules:
                //   16 <- source neuron firing_strength   ([target]+2 -> 0x5c)
                //   18 <- susceptibility                  (+6 -> 0x5e)
                //   19 <- stw                   (+7 -> 0x5f)
                //   20 <- ltw                 (+8 -> 0x60)
                //   21 <- strength                  (+9 -> 0x61)
                // Register 17 is never written.  The decompiler hides these
                // stores and an earlier note concluded 16..21 read zero; they
                // do not.  With them zeroed, dendrite decay rules that depend
                // on the source neuron firing fired every tick, retiring the
                // concept lobe's dendrites and zeroing their weights.
                registers[16] = connection.source == nullptr
                                    ? 0
                                    : connection.source->firing_strength;
                registers[18] = connection.susceptibility;
                registers[19] = connection.stw;
                registers[20] = connection.ltw;
                registers[21] = connection.strength;

                // Native counts every dendrite that is already loose (state 0)
                // as it reaches it -- LEA EBP,[ECX+1]; TEST AL,AL; CMOVNZ
                // EBP,ECX -- in addition to any that retire this tick below.
                if (connection.strength == 0) {
                    ++loose_connection_count;
                }

                std::uint8_t signal = evaluate_rule_expression(
                    rule.suscept_svrule, registers);
                if (connection.susceptibility < signal) {
                    if (g_brain_events_wanted) {
                        record_eligibility(brain, connection, signal);
                    }
                    const std::uint8_t gap = static_cast<std::uint8_t>(
                        signal - connection.susceptibility);
                    connection.susceptibility = static_cast<std::uint8_t>(
                        connection.susceptibility + (gap >> 3));
                } else if (connection.susceptibility != 0 &&
                           selector_matches_tick(rule.relax_suscept,
                                                 tick)) {
                    connection.susceptibility = decay_byte(
                        connection.susceptibility,
                        rule.relax_suscept);
                }

                if (connection.susceptibility != 0) {
                    const std::uint8_t target_signal = evaluate_rule_expression(
                        rule.reinforce_svrule, registers);
                    const std::uint32_t weighted_signal =
                        (static_cast<std::uint32_t>(connection.susceptibility) *
                         target_signal) >>
                        8;
                    // Native @004055dc..00405607: no signal leaves the
                    // target alone, and the rise past the headroom is taken
                    // as a byte (MOVZX EAX,CL) before it is added -- with
                    // the target below the baseline a large rise wraps low
                    // instead of pinning the weight at 255.
                    const int headroom = static_cast<int>(connection.stw) -
                                         static_cast<int>(connection.ltw);
                    if (weighted_signal != 0 &&
                        headroom < static_cast<int>(weighted_signal)) {
                        const std::uint32_t raised =
                            static_cast<std::uint32_t>(connection.stw) +
                            static_cast<std::uint8_t>(
                                static_cast<int>(weighted_signal) - headroom);
                        const Dendrite before = connection;
                        connection.stw = static_cast<std::uint8_t>(
                            std::min(raised, static_cast<std::uint32_t>(0xff)));
                        if (g_brain_events_wanted) {
                            record_dendrite_event(brain, connection,
                                                  DendriteEvent::reinforce, before,
                                                  target_signal);
                        }
                    }
                }

                if (connection.stw != connection.ltw) {
                    if (selector_matches_tick(rule.relax_stw,
                                               tick)) {
                        const int difference =
                            static_cast<int>(connection.stw) -
                            static_cast<int>(connection.ltw);
                        const std::uint32_t magnitude =
                            static_cast<std::uint32_t>(difference < 0 ? -difference
                                                                      : difference);
                        const std::size_t selector =
                            rule.relax_stw >> 3;
                        const std::uint8_t delta = static_cast<std::uint8_t>(
                            (magnitude *
                             g_biochemistry_tick_selector_q16_multipliers[
                                 selector]) >>
                            16);
                        const Dendrite before = connection;
                        connection.stw =
                            connection.ltw < connection.stw
                                ? static_cast<std::uint8_t>(
                                      connection.ltw + delta)
                                : static_cast<std::uint8_t>(
                                      connection.ltw - delta);
                        if (g_brain_events_wanted &&
                            connection.stw != before.stw) {
                            record_dendrite_event(brain, connection,
                                                  DendriteEvent::relax, before);
                        }
                    }
                    if (connection.stw != connection.ltw &&
                        rule.ltw_gain_rate != 0 &&
                        tick % rule.ltw_gain_rate == 0) {
                        const Dendrite before = connection;
                        if (connection.ltw < connection.stw) {
                            ++connection.ltw;
                        } else {
                            --connection.ltw;
                        }
                        if (g_brain_events_wanted) {
                            record_dendrite_event(brain, connection,
                                                  DendriteEvent::ltw_step, before);
                        }
                    }
                }

                if (rule.gain_rate != 0 &&
                    connection.strength != 0xff &&
                    tick % rule.gain_rate == 0) {
                    const std::uint8_t growth = evaluate_rule_expression(
                        rule.gain_svrule, registers);
                    if (connection.strength < growth) {
                        const Dendrite before = connection;
                        connection.strength = growth;
                        if (g_brain_events_wanted) {
                            record_dendrite_event(brain, connection,
                                                  DendriteEvent::strengthen, before);
                        }
                    }
                }
                if (rule.lose_rate != 0 &&
                    connection.strength != 0 &&
                    tick % rule.lose_rate == 0 &&
                    evaluate_rule_expression(rule.lose_svrule,
                                             registers) != 0) {
                    const Dendrite before = connection;
                    --connection.strength;
                    if (connection.strength == 0) {
                        ++loose_connection_count;
                        connection.susceptibility = 0;
                        connection.stw = 0;
                        connection.ltw = 0;
                        neuron.firing_strength = 0;
                        neuron.activation = 0;
                    }
                    if (g_brain_events_wanted) {
                        record_dendrite_event(
                            brain, connection,
                            connection.strength == 0
                                ? DendriteEvent::went_loose
                                : DendriteEvent::weaken,
                            before);
                    }
                }
            }

            if (rule.migration == MigrationMode::attach_loose_dendrites) {
                if (loose_connection_count <
                    late_phase_runtime_state.per_type_loose_dendrite_count[
                        rule_index]) {
                    late_phase_runtime_state.per_type_loose_dendrite_count[
                        rule_index] = static_cast<std::uint8_t>(
                        loose_connection_count);
                }
            } else if (loose_connection_count != 0) {
                auto& loose_count =
                    late_phase_runtime_state.per_type_loose_dendrite_count[
                        rule_index];
                if (loose_count != 0xff) {
                    ++loose_count;
                }
                // Native @00405b46: CMP neuron_index, [lobe+0xb8+rule*4]; JGE
                // skip; MOV [ESP+0x44+rule*4], neuron_index.  Only the LOCAL
                // candidate is written here, so it ends as the highest neuron
                // with loose dendrites below the previous candidate; the stored
                // candidate is updated once, after the neuron loop.
                if (neuron_index <
                    (rule_index == 0 ? type0_migration_candidate
                                     : type1_migration_candidate)) {
                    migration_candidates[rule_index] = neuron_index;
                }
            }
        }
    }

    if (g_brain_events_wanted) {
        end_lobe_update(brain);
    }

    active_fraction = neuron_count == 0
                          ? 0
                          : static_cast<std::uint8_t>(std::min(
                                (active_neuron_count_ << 8) / neuron_count,
                                static_cast<std::uint32_t>(0xff)));

    if (active_neuron_count_ != 0 &&
        (winner_take_all_flags & static_cast<std::uint8_t>(
             WinnerTakeAllFlag::enabled)) != 0) {
        LobeNeuron* winner = nullptr;
        std::uint8_t winner_strength = 0;
        for (std::uint32_t index = 0; index < neuron_count; ++index) {
            LobeNeuron& neuron = neurons[index];
            if (neuron.winner_take_all_excluded == 0 &&
                winner_strength < neuron.firing_strength) {
                winner = &neuron;
                winner_strength = neuron.firing_strength;
            }
            neuron.firing_strength = 0;
        }
        if (winner != nullptr && winner_strength != 0) {
            winner->firing_strength = winner_strength;
        }
    }

    if (brain == nullptr) {
        return;
    }
    for (std::size_t rule_index = 0; rule_index < 2; ++rule_index) {
        DendriteType& rule = dendrite_types[rule_index];
        if (rule.migration == MigrationMode::attach_loose_dendrites &&
            rule.source_lobe < 32) {
            Lobe& target_lobe = brain->lobe(rule.source_lobe);
            if (target_lobe.active_neuron_count() != 0) {
                for (std::uint32_t neuron_index = 0;
                     neuron_index < neuron_count; ++neuron_index) {
                    LobeNeuron& neuron = neurons[neuron_index];
                    Dendrite* connection_array = rule_index == 0
                                                       ? neuron.type0_dendrites
                                                       : neuron.type1_dendrites;
                    const std::uint8_t count = rule_index == 0
                                                   ? neuron.type0_dendrite_count
                                                   : neuron.type1_dendrite_count;
                    if (count == 0 || connection_array == nullptr) {
                        continue;
                    }
                    // Native UpdateLatePhase @00405990:
                    //     CMP byte ptr [EDI + ECX + 1], 0     ; neuron+2
                    // with EDI = &rule{n}_connection_count (neuron+0xc+n) and
                    // ECX = -0xb / -0xc, so both rules test neuron+2 --
                    // firing_strength.  A loose dendrite is re-attached only
                    // on a neuron that is firing this tick.  Native never
                    // reads per_type_loose_dendrite_count before attaching; it
                    // only decrements it afterwards.  "Migrate failed - no
                    // loose dens" is the branch where a firing neuron has no
                    // zero-state dendrite, not an exhausted budget.
                    //
                    // An earlier revision gated this on that count instead.
                    // During a newborn's dream the concept lobe's dendrites
                    // decay to state 0 (zeroing their weights) and were never
                    // re-attached, so every weight stayed at zero, the concept
                    // lobe could not fire, and the creature never chose an
                    // action.
                    if (neuron.firing_strength == 0) {
                        continue;
                    }
                    Dendrite* loose = nullptr;
                    for (std::uint8_t index = 0; index < count; ++index) {
                        if (connection_array[index].strength == 0) {
                            loose = &connection_array[index];
                            break;
                        }
                    }
                    if (loose == nullptr) {
                        continue;
                    }
                    LobeNeuron* selected = target_lobe.active_neuron(
                        static_cast<std::uint32_t>(std::rand() %
                                                    target_lobe.active_neuron_count()));
                    // LibreCreatures deviation.  UpdateLatePhase @00405990
                    // checks the selected target against every dendrite of
                    // the neuron, the loose one included.  Decay zeroes a
                    // dendrite's weights but keeps its target, so the loose
                    // dendrite rejected its own previous target.  When that
                    // target was the only active neuron, the dendrite could
                    // not re-attach while the same input stayed active.  Only
                    // a different dendrite can make the target a duplicate,
                    // and only an attached one.  Another loose dendrite's old
                    // target is no connection, and since the repair always
                    // takes the first loose dendrite, that later one could
                    // never move out of the way.
                    bool duplicate = false;
                    for (std::uint8_t index = 0; index < count; ++index) {
                        // Native tests every dendrite, the loose one and
                        // other loose ones included (original-bugs.md row 6).
                        if ((!LC_FIX(6) ||
                             (&connection_array[index] != loose &&
                              connection_array[index].strength != 0)) &&
                            connection_array[index].source == selected) {
                            duplicate = true;
                            break;
                        }
                    }
                    if (duplicate) {
                        continue;
                    }
                    common::lab_trace(
                        common::LabTrace::dendrites,
                        "loose %s rule=%d active=%u",
                        loose->source == selected ? "rescue" : "attach",
                        static_cast<int>(rule_index),
                        target_lobe.active_neuron_count());
                    const Dendrite before = *loose;
                    loose->source = selected;
                    loose->ltw = random_inclusive(
                        rule.min_ltw, rule.max_ltw);
                    loose->stw = loose->ltw;
                    loose->strength = random_inclusive(
                        rule.min_strength, rule.max_strength);
                    if (g_brain_events_wanted) {
                        record_dendrite_event(
                            brain, *loose,
                            before.source == selected
                                ? DendriteEvent::rescue
                                : DendriteEvent::attach,
                            before);
                    }
                    auto& remaining =
                        late_phase_runtime_state.per_type_loose_dendrite_count[
                            rule_index];
                    if (remaining != 0) {
                        --remaining;
                    }
                }
            }
        }
    }

    // Native tail of UpdateLatePhase: for each migrate-mode rule, no
    // candidate resets the stored index to 99999 so the downward walk wraps;
    // otherwise migrate that neuron's rule, also migrate its other rule when
    // that rule is in migrate mode too, and store the candidate.
    for (std::size_t rule_index = 0; rule_index < 2; ++rule_index) {
        if (dendrite_types[rule_index].migration !=
            MigrationMode::migrate_connections) {
            continue;
        }
        std::uint32_t& stored = rule_index == 0
                                    ? type0_migration_candidate
                                    : type1_migration_candidate;
        const std::uint32_t candidate = migration_candidates[rule_index];
        if (candidate == 0xffffffffu) {
            stored = 99999;
            continue;
        }
        if (candidate < neuron_count) {
            migrate_rule_connections(neurons[candidate], *brain, *this,
                                     static_cast<int>(rule_index));
            const std::size_t other_rule = rule_index == 0 ? 1 : 0;
            if (dendrite_types[other_rule].migration ==
                MigrationMode::migrate_connections) {
                migrate_rule_connections(neurons[candidate], *brain, *this,
                                         static_cast<int>(other_rule));
            }
        }
        stored = candidate;
    }
}

const DendriteType& Lobe::dendrite_type(std::size_t index) const {
    return dendrite_types[index];
}

DendriteType& Lobe::dendrite_type(std::size_t index) {
    return dendrite_types[index];
}

LobeLatePhaseRuntimeState& Lobe::late_phase_state() {
    return late_phase_runtime_state;
}

std::uint32_t Lobe::active_neuron_count() const {
    return active_neuron_count_;
}

LobeNeuron* Lobe::active_neuron(std::uint32_t index) const {
    return active_neurons[index];
}

void Lobe::swap_active_neurons(std::uint32_t first, std::uint32_t second) {
    std::swap(active_neurons[first], active_neurons[second]);
}

std::uint32_t Lobe::neuron_count_value() const {
    return neuron_count;
}

std::uint32_t Lobe::grid_width_value() const {
    return grid_width;
}

std::uint32_t Lobe::grid_height_value() const {
    return grid_height;
}

LobeNeuron& Lobe::neuron(std::uint32_t index) {
    return neurons[index];
}

const LobeNeuron& Lobe::neuron(std::uint32_t index) const {
    return neurons[index];
}

std::uint32_t Lobe::grid_x_offset_value() const {
    return grid_x_offset;
}

std::uint32_t Lobe::grid_y_offset_value() const {
    return grid_y_offset;
}

std::uint8_t* Lobe::resolve_genome_locus(GenomeLocusKind kind,
                                         std::uint8_t locus_index) {
    if (kind == GenomeLocusKind::receptor) {
        switch (locus_index) {
        case 0:
            return &activation_threshold;
        case 1:
            return &activation_relaxation_selector;
        case 2:
            return &activation_baseline;
        case 3:
            return &dendrite_types[0].relax_suscept;
        case 4:
            return &dendrite_types[0].relax_stw;
        case 5:
            return &dendrite_types[0].ltw_gain_rate;
        case 6:
            return &dendrite_types[0].gain_rate;
        case 7:
            return &dendrite_types[0].lose_rate;
        case 8:
            return &dendrite_types[1].relax_suscept;
        case 9:
            return &dendrite_types[1].relax_stw;
        case 10:
            return &dendrite_types[1].ltw_gain_rate;
        case 11:
            return &dendrite_types[1].gain_rate;
        case 12:
            return &dendrite_types[1].lose_rate;
        case 13:
        case 14:
        case 15:
        case 16:
            return &late_phase_runtime_state.token_evaluation_state[
                locus_index - 13];
        default:
            break;
        }

        if (locus_index >= 17 && locus_index <= 32) {
            const std::uint32_t neuron_index = locus_index - 17;
            return neuron_index < neuron_count
                       ? &neurons[neuron_index].activation
                       : nullptr;
        }
        return nullptr;
    }

    // Emitter loci 0..2 are the lobe's own activity counters, not the
    // receptor-driven token state.  CBrainLocusResolver::ResolveGenomeLocus
    // @ 0x004043b0 returns lobe+192, +193 and +194, which CLobe's layout makes
    // active_fraction and the two per-rule loose-dendrite counts.
    //
    // Reading token_evaluation_state here broke the pruning homeostat the
    // standard genome builds out of one emitter and one receptor: lobe 8
    // emits chemical 52 from loose_dendrite_count[0], and a receptor turns
    // that chemical back into token_evaluation_state[1], which is the sole
    // term of the lobe's dendrite decay expression.  With the wrong source the
    // emitter never fired, the chemical never appeared, the decay gate stayed
    // at its nominal 4, and every dendrite in the lobe decayed to zero and was
    // released -- taking the concept lobe, and the creature's ability to
    // decide, with it.
    if (locus_index == 0) {
        return &active_fraction;
    }
    if (locus_index <= 2) {
        return &late_phase_runtime_state.per_type_loose_dendrite_count[
            locus_index - 1];
    }
    if (locus_index >= 3 && locus_index <= 18) {
        const std::uint32_t neuron_index = locus_index - 3;
        return neuron_index < neuron_count
                   ? &neurons[neuron_index].firing_strength
                   : nullptr;
    }
    return nullptr;
}

void Lobe::add_neuron_activation(std::uint32_t index,
                                 std::uint8_t activation_delta) {
    if (index >= neuron_count) {
        return;
    }

    LobeNeuron& target = neurons[index];
    const std::uint32_t sum =
        static_cast<std::uint32_t>(target.activation) + activation_delta;
    target.activation = static_cast<std::uint8_t>(sum > 0xffu ? 0xffu : sum);
}

void Lobe::set_neuron_activation(std::uint32_t index,
                                 std::uint8_t activation) {
    if (index >= neuron_count) {
        return;
    }
    neurons[index].activation = activation;
    // The native trig stores the same byte in the adjacent firing-strength
    // lane of the 16-byte neuron record. Keep that image-level pairing behind
    // the Lobe owner instead of exposing a byte offset to Macro.
    neurons[index].firing_strength = activation;
}

void Lobe::reset_runtime_activity(const Brain* brain) {
    for (std::uint32_t index = 0; index < neuron_count; ++index) {
        LobeNeuron& target = neurons[index];
        target.firing_strength = 0;
        target.activation = 0;

        for (std::size_t rule_index = 0; rule_index < 2; ++rule_index) {
            Dendrite* connection_array = rule_index == 0
                                              ? target.type0_dendrites
                                              : target.type1_dendrites;
            const std::uint8_t count = rule_index == 0
                                            ? target.type0_dendrite_count
                                            : target.type1_dendrite_count;
            for (std::uint8_t connection_index = 0;
                 connection_index < count; ++connection_index) {
                Dendrite& connection = connection_array[connection_index];
                const Dendrite before = connection;
                connection.susceptibility = 0;
                connection.stw = connection.ltw;
                if (g_brain_events_wanted &&
                    (before.susceptibility != 0 ||
                     before.stw != connection.stw)) {
                    record_dendrite_event(brain, connection,
                                          DendriteEvent::reset, before);
                }
            }
        }
    }
}

} // namespace creatures1::brain
