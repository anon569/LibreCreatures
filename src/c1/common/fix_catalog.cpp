#include "fix_catalog.hpp"

namespace creatures1::common {

namespace {

// Strict, normal, generous: in the window's order, the recommended one in
// the middle.  The pixel margins are in
// Skeleton::motion_target_is_within_reach.
const FixChoice kReachChoices[] = {
    {kReachStrict, "Strict",
     "just what its raised hands touch; babies miss the higher lemons and "
     "hootch, nobody reaches the hootch on the pianola"},
    {kReachNormal, "Normal",
     "a little higher (18 pixels); only babies and children miss the hootch "
     "on the pianola"},
    {kReachGenerous, "Generous",
     "higher still (36 pixels); everyone reaches everything in the stock "
     "world"},
};

}  // namespace

const FixCatalogEntry kFixCatalog[] = {
    {1, "creature cohorts: five, stepped by five", "Brain, genetics, biochemistry", FixTier::locked},
    {2, "rule registers reset per neuron", "Brain, genetics, biochemistry", FixTier::locked},
    {4, "migrating neuron does not match itself", "Brain, genetics, biochemistry", FixTier::locked},
    {5, "migration duplicate test by target sets", "Brain, genetics, biochemistry", FixTier::locked},
    {6, "loose dendrite duplicate test", "Brain, genetics, biochemistry", FixTier::locked},
    {7, "mutation keeps the gext tag", "Brain, genetics, biochemistry", FixTier::locked},
    {8, "sense values of 128+ reach the brain", "Creatures", FixTier::default_off},
    {9, "parked (killed) objects are forgotten", "Creatures", FixTier::default_off},
    {11, "involuntary action with no script", "Creatures", FixTier::locked},
    {12, "gait selection tests the chosen gait", "Creatures", FixTier::locked},
    {13, "empty-handed drop does not disappoint", "Creatures", FixTier::default_off},
    {14, "\"come Norn\", \"run Norn\"", "Creatures", FixTier::locked},
    {15, "status report pregnancy stage", "Creatures", FixTier::locked},
    {16, "missing body sprite rebuilt", "Creatures", FixTier::locked},
    {17, "stm# tact reaches only the toucher", "Creatures", FixTier::default_off},
    {18, "the egg in the sky", "Scripts", FixTier::default_off},
    {22, "the Black Hole", "World, objects and vehicles", FixTier::default_off},
    {23, "the Flying Lemon", "World, objects and vehicles", FixTier::default_off},
    {24, "lift called to its own floor", "World, objects and vehicles", FixTier::default_off},
    {26, "Ocean Dome Sound unseen by creatures", "World data (repaired on load)", FixTier::locked},
    {27, "drop in a room's upper half", "World, objects and vehicles", FixTier::default_off},
    {28, "click target by plane", "The hand and the interface", FixTier::default_off},
    {29, "hand moves before the click", "The hand and the interface", FixTier::locked},
    {30, "deleting a creature keeps the selection", "The hand and the interface", FixTier::default_on},
    {31, "hand freed when its object goes", "The hand and the interface", FixTier::locked},
    {32, "no empty spoken word", "The hand and the interface", FixTier::locked},
    {33, "save/speed change keep a pause", "The hand and the interface", FixTier::locked},
    {35, "SFC.OLE brain report runs its script", "Kit protocol and sound", FixTier::locked},
    {36, "sound cache size", "Kit protocol and sound", FixTier::locked},
    {37, "every listener hears every word", "Creatures", FixTier::locked},
    {38, "unknown parents are not siblings", "Creatures", FixTier::locked},
    {39, "no empty heard words", "Creatures", FixTier::locked},
    {40, "a command to category 0 is delivered", "Creatures", FixTier::locked},
    {41, "lift arrival at fractional speeds", "World, objects and vehicles", FixTier::default_off},
    {42, "mutated bacterium output keeps its offset", "Creatures", FixTier::default_off},
    {43, "status report names the norn's own room", "Creatures", FixTier::locked},
    {44, "bacterial threshold mutation clamps", "Creatures", FixTier::default_off},
    {45, "all eight lift call slots answered", "World, objects and vehicles", FixTier::default_off},
    {49, "renamed import keeps its gamete's name", "Creatures", FixTier::locked},
    {50, "reaction product yield not cut to a byte", "Brain, genetics, biochemistry", FixTier::locked},
    {51, "same reactant twice counted once", "Brain, genetics, biochemistry", FixTier::locked},
    {52, "circling vehicle wraps its position", "World, objects and vehicles", FixTier::default_off},
    {53, "enum/next survives kill", "Scripts", FixTier::locked},
    {54, "empty enum skips to its own next", "Scripts", FixTier::locked},
    {55, "block scans skip bracketed text", "Scripts", FixTier::locked},
    {56, "gsub label scan skips bracketed text", "Scripts", FixTier::locked},
    {57, "mvto/mvby/mcrt move a vehicle's position", "World, objects and vehicles", FixTier::default_on},
    {59, "moving vehicle frame codes", "World, objects and vehicles", FixTier::default_off},
    {61, "ended script does not cost the next a turn", "Scripts", FixTier::locked},
    {62, "looping sounds survive mute", "Kit protocol and sound", FixTier::locked},
    {64, "dead kit's slot is freed", "Kit protocol and sound", FixTier::locked},
    {67, "kit toolbar tooltips", "The hand and the interface", FixTier::locked},
    {68, "event bar smooth scroll", "The hand and the interface", FixTier::default_on},
    {69, "Retreat script", "World data (repaired on load)", FixTier::locked},
    {70, "Say Need scripts", "World data (repaired on load)", FixTier::locked},
    {71, "the drum", "World data (repaired on load)", FixTier::locked},
    {72, "the island boat", "World data (repaired on load)", FixTier::locked},
    {73, "perception outside every room", "Creatures", FixTier::default_off},
    {74, "empty macro reply (CE 10.4)", "Kit protocol and sound", FixTier::locked},
    {75, "kit window raised (CE 10.4)", "Kit protocol and sound", FixTier::default_on},
    {76, "kit pipe waits for a starting kit", "Kit protocol and sound", FixTier::locked},
    {83, "body sprite file without two stray bytes", "Creatures", FixTier::locked},
    {88, "angry face when Anger is the strongest drive, past its upper threshold", "Creatures", FixTier::default_off},
    {90, "creature dropped in a room's upper half", "World, objects and vehicles", FixTier::default_off},
    {91, "held object centred in the hand's grip", "The hand and the interface", FixTier::default_on},
    {92, "the shower cools", "World data (repaired on load)", FixTier::default_off},
    {93, "creatures reach only what is within reach", "Creatures", FixTier::default_off,
     "How far above its raised hands a creature reaches:", kReachChoices,
     sizeof(kReachChoices) / sizeof(kReachChoices[0])},
    {94, "middle-button drag ends with the button", "The hand and the interface", FixTier::locked},
    {95, "the hand keeps its hold while the view is dragged", "The hand and the interface", FixTier::locked},
    {96, "typing survives a push of the learning computer", "The hand and the interface", FixTier::default_on},
    {97, "dropped lemons land just below the carrot's plane", "World data (repaired on load)", FixTier::default_on},
    {98, "laid eggs get their timer", "World data (repaired on load)", FixTier::default_off},
    {105, "teleported creature gets its own plane back", "World, objects and vehicles", FixTier::default_on},
    {107, "the spinning top's even pixels", "World, objects and vehicles", FixTier::default_on},
    {108, "the spinning top picked up while it spins", "World data (repaired on load)", FixTier::locked},
    {109, "hand keeps a creature its vehicle lets out", "The hand and the interface", FixTier::locked},
    {110, "moving vehicle redraws all that goes along", "World, objects and vehicles", FixTier::locked},
    {111, "hand lets go of what a script takes", "The hand and the interface", FixTier::locked},
    {112, "a script goes on after scrx", "Kit protocol and sound", FixTier::locked},
    {113, "kit command waits for the player's answer", "Kit protocol and sound", FixTier::locked},
    {114, "waiting does not keep a processor core busy", "The hand and the interface", FixTier::default_on},
    {115, "a file dropped on the window is not opened", "The hand and the interface", FixTier::locked},
    {116, "creatures' heads and limbs joined where they belong", "Creatures", FixTier::default_on},
    {117, "misplaced pictures of three creatures shown in the right view", "Creatures", FixTier::default_on},
    {118, "a head stays in place when the eyes shut or the face changes", "Creatures", FixTier::default_on},
    {119, "the Tools menu lists each kit once", "The hand and the interface", FixTier::locked},
    {120, "stray marks beside some creatures' pictures taken out", "Creatures", FixTier::default_on},
    {121, "a face wider than the head is drawn whole", "Creatures", FixTier::default_on},
    {122, "cut-off edges of some creatures' pictures put back", "Creatures", FixTier::default_on},
    {123, "holes in a Santa Norn's eyes filled in", "Creatures", FixTier::default_on},
    {124, "a gap beside a Purple Mountain Norn's hand closed", "Creatures", FixTier::default_on},
    {125, "a bright blue patch on a Forest Norn's arm toned down", "Creatures", FixTier::default_on},
    {126, "open-eye pixels on Norns' closed eyelids removed", "Creatures", FixTier::default_on},
    {127, "a senile Ron Norn female's angry closed-eye face aged", "Creatures", FixTier::default_on},
    {128, "green pixels in a Ron Norn female's blue eyes removed", "Creatures", FixTier::default_on},
    {129, "action phrases are voiced once", "Creatures", FixTier::default_on},
    {130, "female norns say \"boh\", not \"beh\"", "Kit protocol and sound", FixTier::default_on},
    {131, "a creature does not keep turning round at a thing at its own place", "Creatures", FixTier::default_on},
    {132, "a creature finishes the turn it has begun", "Creatures", FixTier::default_on},
    {133, "the reaching pose that lost a character is whole again", "Creatures", FixTier::default_on},
};

const std::size_t kFixCatalogSize = sizeof(kFixCatalog) / sizeof(kFixCatalog[0]);

const FixCatalogEntry* find_fix_catalog_entry(int row) {
    for (std::size_t i = 0; i < kFixCatalogSize; ++i) {
        if (kFixCatalog[i].row == row) {
            return &kFixCatalog[i];
        }
    }
    return nullptr;
}

const FixChoice* find_fix_choice(const FixCatalogEntry& entry, int value) {
    for (std::size_t i = 0; i < entry.choice_count; ++i) {
        if (entry.choices[i].value == value) {
            return &entry.choices[i];
        }
    }
    return nullptr;
}

}  // namespace creatures1::common
