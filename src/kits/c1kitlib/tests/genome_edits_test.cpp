// Portable tests for the Designer's genome edits (c1kit/genome_edits.hpp).
//   g++ -std=c++17 -I../include genome_edits_test.cpp && ./a.out [GENOME.gen...]
// Each genome named on the command line must read back byte for byte up to
// and including "gend" (the stock files are padded past it with bytes the
// game never reads).

#include "c1kit/genome_edits.hpp"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

using namespace c1kit;

namespace {

Gene gene(std::uint8_t family, std::uint8_t subtype, std::uint8_t id,
          std::vector<std::uint8_t> payload, std::uint8_t flags = kGeneMutable | kGeneDuplicable) {
    Gene g;
    g.family = family;
    g.subtype = subtype;
    g.id = id;
    g.flags = flags;
    g.payload = std::move(payload);
    return g;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<Gene> genes = {
        gene(0, 0, 0, std::vector<std::uint8_t>(120, 1)),                       // a lobe
        gene(1, 2, 1, {1, kChemicalHungerIncrease, 0, 0, 1, 2, 1, kChemicalPunishment, 40}),
        gene(1, 2, 2, {1, 17, 0, 0, 1, 1, 1, kChemicalPunishment, 40}),          // pain raiser
        gene(1, 2, 3, {1, kChemicalReward, 0, 0, 1, 51, 0, 0, 40}),              // a reinforcer
        gene(1, 0, 4, {1, 0, 6, kChemicalAgeing, 5, 117, 255, 3}),               // old-age death
        gene(1, 0, 5, {1, 0, 2, kChemicalAgeing, 155, 110, 255, 3}),             // ageing -> stage 3
        gene(1, 0, 6, {0, 6, 13, kChemicalReward, 0, 0, 255, 0}),                // brain receptor
        gene(1, 4, 7, {kChemicalGlycogen, 122}),
        gene(1, 4, 8, {kChemicalGlucose, 200}),
        gene(1, 4, 9, {kChemicalFirstAntibody, 130}),
        gene(2, 6, 10, {0, 0x90, 'g', 'e', 'x', 't', 0x40, 0x50}),               // pigment + gext
    };
    const std::vector<std::uint8_t> file = write_genome(genes);
    std::vector<Gene> parsed;
    assert(parse_genome(file, parsed) && parsed.size() == genes.size());
    assert(write_genome(parsed) == file);
    assert(parsed.back().payload.size() == 8 && parsed.back().payload[2] == 'g');

    std::vector<Gene> edited = parsed;
    assert(remove_drive_raise_punishment(edited) == 1);
    assert(edited[1].payload[7] == 0 && edited[1].payload[6] == 0 && edited[1].payload[5] == 2);
    assert(edited[2].payload[7] == kChemicalPunishment);  // pain keeps its punishment

    edited = parsed;
    assert(remove_old_age_death(edited) == 1 && edited.size() == parsed.size() - 1);
    assert(edited[4].id == 5);  // the stage-3 ageing receptor stays

    edited = parsed;
    // The lobe, every reaction making or using a reinforcer (the two drive
    // raisers make Punishment), and the brain receptor.
    assert(lock_learning_genes(edited) == 5);
    assert(edited[0].flags == 0 && edited[1].flags == 0 && edited[3].flags == 0 &&
           edited[6].flags == 0);
    assert(edited[7].flags != 0);

    edited = parsed;
    assert(harden_newborns(edited) == 1 + 7);  // glycogen raised, glucose already 200, 7 antibodies
    assert(edited[7].payload[1] == 160 && edited[8].payload[1] == 200);
    assert(edited.size() == parsed.size() + 7 && edited.back().id == 17);

    // The stock norns' medicine reaction and their females' two emitters on
    // the fertility locus; and genes beside them that must stay.
    Gene youth = gene(1, 1, 1, {1, 2, 0, kChemicalOestrogen, 0, 17, 6, 6}, 23);
    youth.switch_on_stage = 2;
    Gene old_age = gene(1, 1, 2, {1, 2, 0, 0, 0, 82, 5, 6}, 23);
    old_age.switch_on_stage = 5;
    Gene old_male = old_age;
    old_male.flags = 15;
    Gene other_locus = old_age;
    other_locus.payload[2] = 1;
    Gene young = old_age;
    young.switch_on_stage = 2;
    const Gene medicine =
        gene(1, 2, 3, {1, kChemicalCoughMedicine, 2, kChemicalHistamineA, 2, 23, 1, 0, 32}, 0);
    const Gene swapped =
        gene(1, 2, 4, {2, kChemicalHistamineA, 1, kChemicalCoughMedicine, 2, 23, 1, 0, 32}, 0);
    const Gene other_medicine =
        gene(1, 2, 5, {1, 102, 2, kChemicalHistamineA, 2, 23, 1, 0, 32}, 0);
    const std::vector<Gene> stock = {youth, old_age, old_male, other_locus, young,
                                     medicine, swapped, other_medicine};
    edited = stock;
    assert(repair_old_age_oestrogen(edited) == 1 && edited[1].payload[3] == kChemicalOestrogen);
    for (const std::size_t kept : {0, 2, 3, 4}) {
        assert(edited[kept].payload == stock[kept].payload);
    }
    // The stock reaction stays and its copy for Histamine B follows it, once.
    assert(repair_cough_medicine(edited) == 1 && edited.size() == stock.size() + 1);
    assert(edited[5].payload == medicine.payload && edited[5].id == medicine.id);
    std::vector<std::uint8_t> cough = medicine.payload;
    cough[3] = kChemicalHistamineB;
    assert(edited[6].payload == cough && edited[6].id == 64 && edited[6].flags == medicine.flags &&
           edited[6].family == 1 && edited[6].subtype == 2);
    assert(edited[7].payload == swapped.payload && edited[8].payload == other_medicine.payload);
    assert(repair_cough_medicine(edited) == 0 && repair_old_age_oestrogen(edited) == 0);

    // The medicine as the second reactant; and the number 64 in use, which
    // only another reaction's number makes unfit.
    Gene receptor_65 = gene(1, 0, 65, {1, 0, 2, kChemicalAgeing, 155, 110, 255, 3});
    Gene reaction_64 = other_medicine;
    reaction_64.id = 64;
    std::vector<Gene> numbered = {swapped, reaction_64, receptor_65};
    assert(repair_cough_medicine(numbered) == 1 && numbered.size() == 4);
    assert(numbered[1].payload[1] == kChemicalHistamineB && numbered[1].id == 65);
    numbered = {other_medicine, receptor_65};
    assert(repair_cough_medicine(numbered) == 0 && numbered.size() == 2);

    // The stock emitters of boredom (no flag) and fear (with it).
    const Gene boredom = gene(1, 1, 23, {1, 5, 10, kChemicalAdrenaline, 232, 25, 7, 0}, 7);
    const Gene fear = gene(1, 1, 22, {1, 5, 9, kChemicalAdrenaline, 180, 9, 26, 3}, 7);
    const Gene other_chemical = gene(1, 1, 24, {1, 5, 10, 70, 232, 25, 7, 0}, 7);
    std::vector<Gene> drives = {boredom, fear, other_chemical};
    assert(repair_boredom_adrenaline(drives) == 1);
    assert((drives[0].payload ==
            std::vector<std::uint8_t>{1, 5, 10, kChemicalAdrenaline, 232, 25, 7, 2}));
    assert(drives[1].payload == fear.payload && drives[2].payload == other_chemical.payload);
    assert(repair_boredom_adrenaline(drives) == 0);

    // The stock emitter from effort to Hexokinase, at each setting.
    const Gene effort = gene(1, 1, 11, {1, 0, 0, kChemicalHexokinase, 0, 17, 1, 0}, 3);
    std::vector<Gene> exercise = {effort, boredom};
    assert(set_exercise_cost(exercise, ExerciseCost::original) == 0);
    assert(exercise[0].payload == effort.payload);
    assert(set_exercise_cost(exercise, ExerciseCost::mild) == 1);
    assert((exercise[0].payload ==
            std::vector<std::uint8_t>{1, 0, 0, kChemicalHexokinase, 0, 34, 2, 2}));
    exercise = {effort, boredom};
    assert(set_exercise_cost(exercise, ExerciseCost::normal) == 1);
    assert((exercise[0].payload ==
            std::vector<std::uint8_t>{1, 0, 0, kChemicalHexokinase, 0, 17, 2, 2}));
    assert(exercise[1].payload == boredom.payload);

    // The stock reactions of Adrenaline: only the one with nothing beside it.
    const Gene stress = gene(1, 2, 50, {1, kChemicalAdrenaline, 1, 0, 1, 0, 1, 0, 88}, 7);
    const Gene burn = gene(1, 2, 47, {4, kChemicalAdrenaline, 1, kChemicalGlucose, 1, 0, 1, 0, 96}, 7);
    std::vector<Gene> ages = {burn, stress};
    assert(set_stress_ageing(ages, StressAgeing::original) == 0);
    assert(ages[1].payload == stress.payload);
    for (const StressAgeing ageing : {StressAgeing::mild, StressAgeing::normal}) {
        const std::uint8_t rate = ageing == StressAgeing::mild ? 120 : 112;
        ages = {burn, stress};
        assert(set_stress_ageing(ages, ageing) == 1 && ages[0].payload == burn.payload);
        assert((ages[1].payload == std::vector<std::uint8_t>{16, kChemicalAdrenaline, 1,
                                                             kChemicalAgeing, 1, 0, 1, 0, rate}));
        assert(set_stress_ageing(ages, ageing) == 0);
    }

    // Each is a switch of its own.
    for (const int which : {1, 2, 3}) {
        DesignerChoices repair;
        repair.repair_medicine = (which & 1) != 0;
        repair.infertile_old_females = (which & 2) != 0;
        std::vector<std::uint8_t> repaired = write_genome(stock);
        std::vector<Gene> expected = stock;
        std::string expected_summary;
        if (repair.repair_medicine) {
            repair_cough_medicine(expected);
            expected_summary = "cough medicine genes added: 1";
        }
        if (repair.infertile_old_females) {
            repair_old_age_oestrogen(expected);
            expected_summary += std::string(expected_summary.empty() ? "" : "; ") +
                                "old age genes repaired: 1";
        }
        std::string repair_summary;
        assert(apply_designer_choices(repaired, repair, &repair_summary));
        assert(repaired == write_genome(expected) && repair_summary == expected_summary);
    }

    std::vector<std::uint8_t> bytes = file;
    DesignerChoices all;
    all.eat_better = all.no_old_age_death = all.lock_learning = all.hardier_babies = true;
    std::string summary;
    assert(apply_designer_choices(bytes, all, &summary) && bytes != file && !summary.empty());
    std::vector<std::uint8_t> broken = {'x', 'y'};
    assert(!apply_designer_choices(broken, all) && broken.size() == 2);

    for (int i = 1; i < argc; ++i) {
        std::ifstream in(argv[i], std::ios::binary);
        const std::vector<std::uint8_t> real((std::istreambuf_iterator<char>(in)),
                                             std::istreambuf_iterator<char>());
        std::vector<Gene> real_genes;
        assert(parse_genome(real, real_genes));
        std::size_t end = 0;
        while (end + 4 <= real.size() && !tag_at(real, end, "gend")) {
            ++end;
        }
        const std::vector<std::uint8_t> used(real.begin(),
                                             real.begin() + static_cast<std::ptrdiff_t>(end + 4));
        assert(write_genome(real_genes) == used);
        std::printf("%s: %zu genes read back exactly\n", argv[i], real_genes.size());
    }
    std::puts("genome_edits_test: ok");
    return 0;
}
