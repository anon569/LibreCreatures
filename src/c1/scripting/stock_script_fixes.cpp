#include "stock_script_fixes.hpp"

#include "../common/compat.hpp"
#include "tables.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>

namespace creatures1::scripting {
namespace {

// LibreCreatures deviation: scripts of the stock world with CAOS mistakes.
// A script is replaced only while its text is exactly the shipped one, so a
// world whose scripts were changed keeps its own.
//
// Retreat (4 0 0 21): the pain branch ends with a stray "endi" after
// "wait 30", which closes it early.  The following "pose 12 ... stop" then
// runs for every retreat, and the plain retreat at the end ("anim
// [49505152R]") can never run.  The fix removes that "endi"; the branch
// then matches the fear branch above it.
//
// Say Need (4 0 0 24, and 4 0 0 40 without "aim: 0"): the drive-to-pose
// table tests "var0 eq 5" twice, so sleepiness (drive 6) never gets the
// tired pose that tiredness (5) gets.  The second test becomes "eq 6".
//
// Drum (2 9 2 1): Activate 1 never clears actv, as the Harp's does, and
// the stock world saves the drum with actv 1.  A creature's Activate 1 is
// refused while the object is already in that state
// (SimpleObject::handle_queued_event), so norns cannot play the drum
// until something deactivates it.  The script now ends with
// "setv actv 0", and a drum whose script is patched has actv cleared
// (C1WindowsDocument::repair_world_data).
//
// Island Boat (3 1 7): its timer (event 9) is left from an older boat.  It
// stops at x 892 and 2650 with the two directions swapped, poses a part 4
// the boat does not have, prints "dbug posl", and nothing starts it.  It
// could not work as written anyway: a timer is skipped while its object
// runs another script, and the boat's trips looped until they docked.
// The boat now works as the rafts and the cart do: a trip starts the boat
// moving, sets the timer and ends; the timer docks the boat at x 7170
// (paddling right) or x 6395 (paddling left) with the trip's old arrival
// steps, then after 300 ticks sends it back, as the trips did.
//
// Shower (2 12 1 9): the timer's touch stimulus gives chemical 21, Hotness
// Increase, beside Coldness, Tiredness and Need for Pleasure Decrease.  The
// game's other temperature remedy, Gentian (2 4 13), gives 37, Hotness
// Decrease, with Coldness Decrease.  In the stock genomes Hotness Increase
// becomes Hotness and Punishment, so a creature under the running shower
// heats to the top of the drive and is punished for it.  The fix gives 37;
// the rest of the stimulus is unchanged.
//
// Lay Egg (4 0 0 65): the egg is set up across three turns of the mother's
// script.  `new: simp` ends the first turn (row 18), the `pose 0` after it
// ends the second with the egg still the unclassified object at the world
// origin, and `mvto` ends the third with the egg classified and in place
// but without its timer: "tick 900" comes after it.  An event that replaces
// the mother's script, or her removal, in that last one-tick gap leaves an
// egg that never grows, never becomes pickable (attr 67 comes with the last
// growth step) and never hatches; in the second gap it leaves the egg at
// the origin even with row 18 on.  The fix starts the timer before the
// `mvto` and moves `pose 0`, which repeats the image `new: simp` already
// chose, after it, so with row 18 on the egg is made, classified, timed and
// placed in one turn.  An egg left without its timer by the stock script is
// given it on load (laid_egg_without_timer, C1WindowsDocument::
// repair_world_data).
//
// Spinning top (2 13 1 4): Activate 1 sets actv 1, spins and clears it at
// its end.  Picking the top up runs event 4 in its place, which stops the
// spin but leaves actv 1, so a top picked up while it spins refuses every
// creature's push until something else spins it to the end.  Event 4 now
// clears actv too, and a top whose script is patched has actv cleared
// (C1WindowsDocument::repair_world_data).
//
// Carrot (2 6 3 1): Activate 1 feeds a ripe carrot's eater and never clears
// actv; only the drop script (event 5) does.  An unripe carrot takes a push
// too and gives nothing, but it cannot be picked up, so no drop follows: it
// stays active while it grows, and the ripe carrot refuses its first bite.
// A ripe one is left active as well when the eater's script ends between
// the bite and the drop.  Activate 1 now ends with "setv actv 0", and a
// carrot whose script is patched has actv cleared
// (C1WindowsDocument::repair_world_data).
//
// Herbs and weeds (2 4 9 to 14, 2 15 1 to 7, event 17): the creature's
// script for eating one is the script of the food it can carry.  It sends
// the plant a pick-up (event 4) before the bite, but these plants grow where
// they stand (attr 4): a creature's pick-up of an object that cannot be
// picked up answers with Disappointment
// (SimpleObject::handle_queued_event_4), so every plant eaten disappoints
// its eater.  The fix leaves the pick-up out; the waits are unchanged.  The
// drop after the bite stays: an object that is not carried ignores it.
constexpr std::string_view kEatPlantStock =
    "drop,impt 3,aim: 0,appr,touc,wait 4,mesg writ _it_ 4,wait 10,pose 73,"
    "wait 5,snde chwl,mesg writ _it_ 0,pose 74,wait 7,pose 12,wait 4,"
    "mesg writ _it_ 5,impt 0,wait 20,done,endm";
constexpr std::string_view kEatPlantFixed =
    "drop,impt 3,aim: 0,appr,touc,wait 4,wait 10,pose 73,"
    "wait 5,snde chwl,mesg writ _it_ 0,pose 74,wait 7,pose 12,wait 4,"
    "mesg writ _it_ 5,impt 0,wait 20,done,endm";

constexpr StockScriptFix kStockScriptFixes[] = {
    {69, 4, 0, 0, 21,
     "doif driv 9 gt 40,impt 4,pose 39,wait 7,anim [53545556R],wait 40,"
     "pose 12,stm# writ targ 17,wait 20,done,stop,endi,doif driv 0 gt 40,"
     "impt 4,pose 39,wait 7,anim [20191817R],wait 30,endi,pose 12,"
     "stm# writ targ 17,wait 20,done,stop,endi,impt 4,aim: 0,"
     "anim [49505152R],stm# writ targ 17,done,endm",
     "doif driv 9 gt 40,impt 4,pose 39,wait 7,anim [53545556R],wait 40,"
     "pose 12,stm# writ targ 17,wait 20,done,stop,endi,doif driv 0 gt 40,"
     "impt 4,pose 39,wait 7,anim [20191817R],wait 30,pose 12,"
     "stm# writ targ 17,wait 20,done,stop,endi,impt 4,aim: 0,"
     "anim [49505152R],stm# writ targ 17,done,endm"},
    {70, 4, 0, 0, 24,
     "impt 2,aim: 0,setv var0 drv!,doif driv var0 lt 64,pose 33,else,"
     "pose 34,doif var0 eq 0,pose 35,endi,doif var0 eq 2,pose 36,endi,"
     "doif var0 eq 3,pose 36,endi,doif var0 eq 5,pose 37,endi,"
     "doif var0 eq 5,pose 37,endi,doif var0 eq 7,pose 38,endi,"
     "doif var0 eq 12,pose 38,endi,doif var0 eq 9,pose 39,endi,"
     "doif var0 eq 10,anim [40404141R],endi,doif var0 eq 11,"
     "anim [4243R],endi,endi,sayn,stm# writ targ 20,wait 50,done,endm",
     "impt 2,aim: 0,setv var0 drv!,doif driv var0 lt 64,pose 33,else,"
     "pose 34,doif var0 eq 0,pose 35,endi,doif var0 eq 2,pose 36,endi,"
     "doif var0 eq 3,pose 36,endi,doif var0 eq 5,pose 37,endi,"
     "doif var0 eq 6,pose 37,endi,doif var0 eq 7,pose 38,endi,"
     "doif var0 eq 12,pose 38,endi,doif var0 eq 9,pose 39,endi,"
     "doif var0 eq 10,anim [40404141R],endi,doif var0 eq 11,"
     "anim [4243R],endi,endi,sayn,stm# writ targ 20,wait 50,done,endm"},
    {70, 4, 0, 0, 40,
     "impt 2,setv var0 drv!,doif driv var0 lt 64,pose 33,else,"
     "pose 34,doif var0 eq 0,pose 35,endi,doif var0 eq 2,pose 36,endi,"
     "doif var0 eq 3,pose 36,endi,doif var0 eq 5,pose 37,endi,"
     "doif var0 eq 5,pose 37,endi,doif var0 eq 7,pose 38,endi,"
     "doif var0 eq 12,pose 38,endi,doif var0 eq 9,pose 39,endi,"
     "doif var0 eq 10,anim [40404141R],endi,doif var0 eq 11,"
     "anim [4243R],endi,endi,sayn,stm# writ targ 20,wait 50,done,endm",
     "impt 2,setv var0 drv!,doif driv var0 lt 64,pose 33,else,"
     "pose 34,doif var0 eq 0,pose 35,endi,doif var0 eq 2,pose 36,endi,"
     "doif var0 eq 3,pose 36,endi,doif var0 eq 5,pose 37,endi,"
     "doif var0 eq 6,pose 37,endi,doif var0 eq 7,pose 38,endi,"
     "doif var0 eq 12,pose 38,endi,doif var0 eq 9,pose 39,endi,"
     "doif var0 eq 10,anim [40404141R],endi,doif var0 eq 11,"
     "anim [4243R],endi,endi,sayn,stm# writ targ 20,wait 50,done,endm"},
    {71, 2, 9, 2, 1,
     "snde drm1,stim writ from 10 255 0 0 43 5 34 5 22 5 0 0,"
     "stim shou 10 255 0 4 43 5 34 5 0 0 0 0,endm",
     "snde drm1,stim writ from 10 255 0 0 43 5 34 5 22 5 0 0,"
     "stim shou 10 255 0 4 43 5 34 5 0 0 0 0,setv actv 0,endm"},
    {72, 3, 1, 7, 1,
     "doif posl ge 7170,inst,setv xvec 0,setv yvec 0,setv actv 0,stop,"
     "endi,gpas,stim writ from 0 -1 0 0 43 30 0 0 0 0 0 0,part 2 pose 1,"
     "part 1 pose 0,part 3 anim [012345R],sndl padl,setv xvec 900,"
     "setv yvec 0,loop,wait 1,untl posl ge 7170,fade,snde pade,"
     "part 3 pose 0,part 2 pose 0,setv xvec 0,setv yvec 0,setv actv 0,"
     "dpas,wait 300,mesg writ targ 1,endm",
     "doif posl ge 7170,inst,setv xvec 0,setv yvec 0,setv actv 0,stop,"
     "endi,gpas,stim writ from 0 -1 0 0 43 30 0 0 0 0 0 0,"
     "part 2 pose 1,part 1 pose 0,part 3 anim [012345R],sndl padl,"
     "setv xvec 900,setv yvec 0,setv obv0 2,tick 1,endm"},
    {72, 3, 1, 7, 2,
     "doif posl le 6395,inst,setv xvec 0,setv yvec 0,setv actv 0,stop,"
     "endi,gpas,stim writ from 0 -1 0 0 43 30 0 0 0 0 0 0,part 1 pose 1,"
     "part 2 pose 0,part 3,anim [543210R],sndl padl,setv xvec -900,"
     "setv yvec 0,loop,wait 1,untl posl le 6395,fade,snde pade,"
     "part 3 pose 0,part 1 pose 0,setv xvec 0,setv yvec 0,setv actv 0,"
     "dpas,wait 300,mesg writ targ 0,endm",
     "doif posl le 6395,inst,setv xvec 0,setv yvec 0,setv actv 0,stop,"
     "endi,gpas,stim writ from 0 -1 0 0 43 30 0 0 0 0 0 0,"
     "part 1 pose 1,part 2 pose 0,part 3,anim [543210R],sndl padl,"
     "setv xvec -900,setv yvec 0,setv obv0 2,tick 1,endm"},
    {72, 3, 1, 7, 9,
     "doif actv gt 0,dbug posl,setv var0 0,doif actv eq 2,"
     "doif posl ge 2650,setv var0 1,endi,endi,doif actv eq 1,"
     "doif posl le 892,setv var0 1,endi,endi,doif var0 eq 1,setv xvec 0,"
     "part 1,pose 0,part 2,pose 0,part 3,pose 0,part 4,pose 0,tick 0,"
     "setv actv 0,endi,endi,endm",
     "doif xvec gt 0,doif posl ge 7170,inst,fade,snde pade,"
     "part 3 pose 0,part 2 pose 0,setv xvec 0,setv yvec 0,setv actv 0,"
     "dpas,setv obv0 1,tick 300,endi,stop,endi,doif xvec lt 0,"
     "doif posl le 6395,inst,fade,snde pade,part 3 pose 0,"
     "part 1 pose 0,setv xvec 0,setv yvec 0,setv actv 0,dpas,"
     "setv obv0 0,tick 300,endi,stop,endi,tick 0,doif obv0 lt 2,"
     "mesg writ targ obv0,endi,endm"},
    {92, 2, 12, 1, 9,
     "stim tact 0 255 0 0 21 10 36 10 38 10 34 10,endm",
     "stim tact 0 255 0 0 37 10 36 10 38 10 34 10,endm"},
    {98, 4, 0, 0, 65,
     "ltcy 1 255 255,doif carr ne 0,stop,endi,doif baby gt 0,pose 48,"
     "wait 40,setv var0 baby,setv baby 0,setv var1 posl,addv var1 16,"
     "setv var2 limb,rndv var3 0 5,mulv var3 8,"
     "new: simp eggs 8 var3 2000 0 pose 0,setv clas 33882624,setv attr 64,"
     "setv obv0 var0,setv obv1 0,subv var2 hght,mvto var1 var2,slim,"
     "evnt targ,tick 900,dde: negg,targ ownr,stm# writ ownr 29,wait 60,"
     "endi,done,endm",
     "ltcy 1 255 255,doif carr ne 0,stop,endi,doif baby gt 0,pose 48,"
     "wait 40,setv var0 baby,setv baby 0,setv var1 posl,addv var1 16,"
     "setv var2 limb,rndv var3 0 5,mulv var3 8,"
     "new: simp eggs 8 var3 2000 0,setv clas 33882624,setv attr 64,"
     "setv obv0 var0,setv obv1 0,tick 900,subv var2 hght,mvto var1 var2,"
     "pose 0,slim,evnt targ,dde: negg,targ ownr,stm# writ ownr 29,wait 60,"
     "endi,done,endm"},
    {108, 2, 13, 1, 4,
     "setv obv0 1,fade,pose 0,endm",
     "setv obv0 1,setv actv 0,fade,pose 0,endm"},
    {135, 2, 6, 3, 1,
     "doif pose gt 4,stim writ from 10 255 0 0 35 100 34 70 57 100 0 0,"
     "snde chwp,pose 0,endi,endm",
     "doif pose gt 4,stim writ from 10 255 0 0 35 100 34 70 57 100 0 0,"
     "snde chwp,pose 0,endi,setv actv 0,endm"},
    {136, 2, 4, 9, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 4, 10, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 4, 11, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 4, 12, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 4, 13, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 4, 14, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 15, 1, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 15, 2, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 15, 3, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 15, 4, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 15, 5, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 15, 6, 17, kEatPlantStock, kEatPlantFixed},
    {136, 2, 15, 7, 17, kEatPlantStock, kEatPlantFixed},
};

// Scripts of the COBs in the game's folder.  Each has two texts: the one the
// COB was published with, and the one of the GOG release's fix pack.
//
// Coconut piece (2 6 10 4) and Albian Carrot Beetle (2 10 12 4): the pick-up
// script sets actv 1, and a creature picks its food up before the bite
// (Activate 1), which is refused while the object is already in that state
// (SimpleObject::handle_queued_event).  So the bite fails and disappoints.
// The script now sets actv 1 only when the hand picks the object up, and
// clears it when a creature does, also one that takes it out of the hand.  An
// object in the hand has no carrier: `carr` is 0 there, never `pntr`
// (SimpleObject::handle_queued_event_4).
//
// Bouncy carrot (2 6 8 1): a copy of the stock carrot's Activate 1, with the
// same fault and the same repair (row 135).
constexpr StockScriptFix kCobScriptFixes[] = {
    {137, 2, 6, 10, 4,
     "setv actv 1,tick 0,endm",
     "setv actv 0,doif carr eq 0,setv actv 1,endi,tick 0,endm"},
    {137, 2, 10, 12, 4,
     "setv actv 1,base 12 anim [0123443210R],endm",
     "setv actv 0,doif carr eq 0,setv actv 1,endi,"
     "base 12 anim [0123443210R],endm"},
    {137, 2, 10, 12, 4,
     "setv actv 1 base 12 anim [0123443210R] endm",
     "setv actv 0 doif carr eq 0 setv actv 1 endi "
     "base 12 anim [0123443210R] endm"},
    {138, 2, 6, 8, 1,
     "doif pose gt 4 stim writ from 10 255 0 0 35 100 34 70 57 100 0 0 "
     "snde chwp pose 0 setv attr 64 endi,endm",
     "doif pose gt 4 stim writ from 10 255 0 0 35 100 34 70 57 100 0 0 "
     "snde chwp pose 0 setv attr 64 endi,setv actv 0,endm"},
    {138, 2, 6, 8, 1,
     "doif pose gt 4 stim writ from 10 255 0 0 35 100 34 70 57 100 0 0 "
     "snde chwp pose 0 setv attr 64 endi endm",
     "doif pose gt 4 stim writ from 10 255 0 0 35 100 34 70 57 100 0 0 "
     "snde chwp pose 0 setv attr 64 endi setv actv 0 endm"},
};

bool matches(const StockScriptFix& fix, const ScriptClassifier& classifier,
             std::string_view text) {
    return classifier.family == fix.family && classifier.genus == fix.genus &&
           classifier.species == fix.species &&
           static_cast<std::uint8_t>(classifier.event) == fix.event &&
           text == fix.stock;
}

} // namespace

const std::vector<StockScriptFix>& cob_script_fixes() {
    static const std::vector<StockScriptFix> fixes(
        std::begin(kCobScriptFixes), std::end(kCobScriptFixes));
    return fixes;
}

std::string_view repaired_cob_script(ScriptClassifier classifier,
                                     std::string_view text,
                                     bool (*row_fixed)(int row)) {
    for (const StockScriptFix& fix : cob_script_fixes()) {
        if (matches(fix, classifier, text) && row_fixed(fix.row)) {
            return fix.fixed;
        }
    }
    return text;
}

const std::vector<StockScriptFix>& stock_script_fixes() {
    static const std::vector<StockScriptFix> fixes(
        std::begin(kStockScriptFixes), std::end(kStockScriptFixes));
    return fixes;
}

bool stock_script_row_fixed(int row) {
    switch (row) {
    case 69:
        return LC_FIX(69);
    case 70:
        return LC_FIX(70);
    case 71:
        return LC_FIX(71);
    case 72:
        return LC_FIX(72);
    case 92:
        return LC_FIX(92);
    case 98:
        return LC_FIX(98);
    case 108:
        return LC_FIX(108);
    case 135:
        return LC_FIX(135);
    case 136:
        return LC_FIX(136);
    case 137:
        return LC_FIX(137);
    case 138:
        return LC_FIX(138);
    default:
        return false;
    }
}

std::vector<const StockScriptFix*> repair_stock_scripts(
    bool (*row_fixed)(int row)) {
    std::vector<const StockScriptFix*> applied;
    const std::size_t script_count =
        (std::min)(g_script_definition_count, kScriptDefinitionCapacity);
    for (const auto* fixes : {&stock_script_fixes(), &cob_script_fixes()}) {
        for (const StockScriptFix& fix : *fixes) {
            if (!row_fixed(fix.row)) {
                continue;
            }
            for (std::size_t index = 0; index < script_count; ++index) {
                ScriptDefinitionEntry& entry =
                    g_script_definition_entries[index];
                if (matches(fix, entry.classifier_event, entry.script_text)) {
                    entry.script_text.assign(fix.fixed);
                    applied.push_back(&fix);
                }
            }
        }
    }
    return applied;
}

bool laid_egg_without_timer(std::uint32_t classifier_base, int pose,
                            std::uint32_t obv2, std::int32_t timer,
                            bool runs_script) {
    constexpr std::uint32_t kLaidEgg = 0x02050200u;  // 2 5 2
    return (classifier_base & 0xffffff00u) == kLaidEgg && pose == 0 &&
           obv2 == 0 && timer == 0 && !runs_script;
}

} // namespace creatures1::scripting
