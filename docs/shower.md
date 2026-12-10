# The shower

This page tells what the shower in the stock world does to a creature, why
its stimulus looks like a mistake in the world data, and what LibreFixes
row 92 changes. Informal name: the shower fix.

The mistake is in the shipped world files, `World.sfc` and `Eden.sfc`, not
in the executable. "Stock" means a script as these files ship it.

## 1. What the shower does

The shower is a simple object, classifier 2 12 1. Its scripts are the same
in both world files:

| Event | Script | What it does |
| --- | --- | --- |
| 1, Activate 1 | `sndl show,anim [12R],tick 25,endm` | Loops the shower sound, runs the water animation and starts the timer: every 25 world ticks, about two seconds. |
| 0, Deactivate | `stpc,pose 0,tick 0,endm` | Stops the sound, shows the shower off and stops the timer. |
| 9, Timer | `stim tact 0 255 0 0 21 10 36 10 38 10 34 10,endm` | Gives a touch stimulus to every creature that touches the shower. |
| 17, a creature's Activate 1 | `impt 3,aim: 0,appr,touc,mesg writ _it_ 0,endm` | The creature walks to the shower, touches it and switches it on. |

A stimulus is significance, input, intensity and features, then four
chemicals with their amounts. The shower's neuron values are 0 or none
(significance 0, input 255, intensity 0), so what it does is its
chemicals. With features 0 the amounts are not scaled, and a sleeping
creature ignores the stimulus (`Creature::apply_stimulus`, native
@0040b8a0).

| Chemical | Name in the game's chemical list | Amount |
| --- | --- | --- |
| 21 | Hotness Increase | 10 |
| 36 | Coldness Decrease | 10 |
| 38 | Tiredness Decrease | 10 |
| 34 | Need for Pleasure Decrease | 10 |

All 14 genomes in the stock `Genetics` folder have the same reactions for
these chemicals, for both sexes, from birth:

| Reaction | Effect |
| --- | --- |
| 1 Hotness Increase → 1 Hotness + 1 Punishment | Hotness rises, and the creature is punished. |
| 1 Coldness Decrease + 1 Coldness → 1 Reward | Coldness falls, and the creature is rewarded. |
| 1 Tiredness Decrease + 1 Tiredness → 1 Reward | Tiredness falls, and the creature is rewarded. |
| 1 Need for Pleasure Decrease + 1 Need for Pleasure → 1 Reward | Need for Pleasure falls, and the creature is rewarded. |
| 1 Hotness Decrease + 1 Hotness → 1 Reward | Chemical 37, which the stock shower does not give: hotness falls, and the creature is rewarded. |

Three of the shower's four chemicals take a drive down and reward the
creature. The fourth takes hotness up and punishes it, whatever the
creature's temperature was. A creature that stays under the running
shower heats to 255, the top of the drive.

## 2. Why the stock stimulus looks like a mistake

- **The stimulus works against itself.** It takes Coldness, Tiredness and
  Need for Pleasure down, and Hotness up. Every stock genome rewards the
  first three and punishes the last.
- **The game's other temperature remedy gives 37.** Gentian (2 4 13), the
  herb, gives Hotness Decrease and Coldness Decrease, 100 each, when a
  creature eats it: `stim writ from 10 255 0 0 37 100 36 100 57 90 0 0`
  (57 is Starch). The shower pairs Coldness Decrease with 21 where
  Gentian pairs it with 37.
- **The stove is the warm object.** The stove's timer (2 11 1 9) gives
  nearby creatures `stim shou 0 255 0 0 36 20 33 5 44 10 21 5`: Coldness
  Decrease 20, Pain Decrease 5, Anger Decrease 10 and Hotness Increase 5.
  The shower gives twice the stove's Hotness Increase.
- **The game's own texts make the shower cool or soothing.**
  - The Creatures Development Guide lists the genera of simple objects:
    11 is "Hot", the stove's, and 12 is "Soothing", the shower's.
  - The Tip of the Day (`tips.txt`, line 51): "There's nothing a hot or
    tired norn likes better than a good shower." The next tip sends a
    fretful or listless norn to "the warmth of the kitchen fire".
  - The game's help (`CREATURES.HLP`) lists "cold showers" among the
    things that await a norn.
- **The game's design report uses the shower as its example.** In 1996
  Stephen Grand and Anil Malhotra of Millennium Interactive, where the
  game was made, and Dave Cliff of the University of Sussex explained
  learning from reward with it: "For example, if the creature takes a
  shower by activating a shower object, the shower might respond by
  reducing hotness and coldness (normalizing temperature), decreasing
  tiredness and increasing sleepiness." (Section 3.1.2, under Learning,
  p. 6.) It is an example, not a specification: no shipped script raises
  sleepiness. But it names the shower's purpose, to bring temperature
  back to normal, which Hotness Decrease with Coldness Decrease does.
  Wood (2005, p. 54) retells the same example.

## 3. What row 92 changes

With row 92 on, the shower's timer script (2 12 1 9) becomes, when a world
loads:

```
stim tact 0 255 0 0 37 10 36 10 38 10 34 10,endm
```

Only the first chemical changes, 21 to 37. The text keeps its length, 48
characters, and the world file keeps its format.

- The script is replaced only while its text is exactly the stock one,
  under that classifier and event. A world whose shower script was
  changed, by a COB, an injector or by hand, keeps its own. The stock
  scripts of rows 69 to 72 are repaired the same way.
- Row 92 is off by default. Switch it on in Options > LibreFixes
  ("World data (repaired on load): the shower cools"), or in
  `librefixes.ini` beside the game:

  ```
  [Fixes]
  Row92=1
  ```

- It takes effect when a world loads: switched while a world runs, it
  changes the shower at the next load.
- **A saved world keeps the changed script.** A world saved with row 92 on
  holds the fixed script, and switching the row off later does not change
  it back: nothing turns a fixed script back into the stock one. To return
  such a world to the stock script, load it with the row off, send these
  two commands in the game's CAOS console (View > CAOS Console) and save
  the world (World > Save the world):

  ```
  scrx 2 12 1 9
  scrp 2 12 1 9 stim tact 0 255 0 0 21 10 36 10 38 10 34 10,endm
  ```

  `scrx` removes the script first, so that `scrp` does not ask about a
  duplicate. A copy of the world saved before the row was switched on
  also has the stock script.
- Nothing else changes: not the shower's other scripts, not the genomes,
  not the biochemistry.

## 4. The test

`tests/c1_stock_script_fixes_test.cpp` tests the stock-script repairs of
rows 69 to 72 and 92 (`src/c1/scripting/stock_script_fixes.cpp`). Build
and run it from the top of the repository:

```
c++ -std=c++20 -I src/c1 -I include -o stock_script_fixes_test \
    tests/c1_stock_script_fixes_test.cpp \
    src/c1/scripting/stock_script_fixes.cpp src/c1/scripting/tables.cpp \
    src/c1/biochemistry/biochemistry.cpp src/c1/creatures/genome.cpp \
    src/c1/brain/brain_recorder.cpp src/c1/brain/lobe.cpp \
    src/c1/brain/neuron.cpp src/c1/brain/rules.cpp \
    src/c1/common/lab_trace.cpp src/c1/common/logging.cpp \
    src/c1/common/static_data.cpp
./stock_script_fixes_test
./stock_script_fixes_test "<game folder>"
```

Without an argument it needs no game files. It checks that:

- each row's repair changes only its own scripts, and only with its row
  on; a second pass changes nothing;
- a repaired script stays repaired when its row is then switched off;
- a changed script is left alone: the stock text with a space before its
  last command, with its first command in capitals, or with one digit
  changed; so is the stock text under another species or event;
- the repaired shower stimulus differs from the stock one only in its
  first chemical, 21 to 37.

With the game folder as its argument, it also reads the game's own data,
which is not in this repository, and writes nothing there:

- `Eden.sfc` must hold every repair's stock text under its classifier and
  event. `World.sfc` is only reported, each script as stock, fixed, or
  changed or absent: a played world may hold any of them.
- Every genome in `Genetics` (`*.gen`) is run, for both sexes, as a youth
  (the genes of life stages 0 to 3), from three starts: comfortable,
  Hotness 200, and Coldness 200. Tiredness starts at 120 and every other
  drive at 0. For 1000 world ticks, about 90 seconds, the creature gets the
  stock stimulus, the fixed one or none every 25 ticks, and its
  biochemistry runs every 5 ticks, as one creature's does in the game.
  Only the biochemistry runs, with no brain or body behind it and no
  other stimulus: every emitter reads a locus of 0, and nothing reads
  what the receptors write.

The results are the same for all 14 stock genomes and both sexes, in the
default build and with `-DLC_NATIVE_MODE`:

| Start | Shower | Hotness at 0 / 45 / 90 s | Updates ending with Punishment above 0, of 201 | Coldness at 90 s | Tiredness at 90 s |
| --- | --- | --- | --- | --- | --- |
| Comfortable | stock | 0 / 179 / 255 | 79 | 0 | 0 |
| Comfortable | row 92 | 0 / 0 / 0 | 0 | 0 | 0 |
| Comfortable | none | 0 / 0 / 0 | 0 | 0 | 120 |
| Hotness 200 | stock | 200 / 255 / 255 | 79 | 0 | 0 |
| Hotness 200 | row 92 | 200 / 3 / 0 | 0 | 0 | 0 |
| Hotness 200 | none | 200 / 184 / 169 | 0 | 0 | 120 |
| Coldness 200 | stock | 0 / 179 / 255 | 79 | 0 | 0 |
| Coldness 200 | row 92 | 0 / 0 / 0 | 0 | 0 | 0 |
| Coldness 200 | none | 0 / 0 / 0 | 0 | 169 | 120 |

The test fails if the stock shower does not heat every creature to at
least 250 and punish it, if the fixed one leaves Hotness above 10 or
punishes at all, if either shower leaves Coldness or Tiredness above 10,
or if without a shower a hot or cold creature falls below 150 or a tired
one below 100.

## 5. In the game

Twelve runs of the x86 runtime build (`LC_COMPAT_RUNTIME`, the kind that
is released) of the fix, made by the project's Windows workflow, under
Wine 9.0 on Linux:

- Each run loads a fresh copy of the stock `Eden.sfc` as `World.sfc`, or
  the world an earlier run saved, with `librefixes.ini` set to `Row92=0`
  or `Row92=1`.
- A new creature is made under the shower: `new: crea tokn dad1 1`, a male
  from `dad1.gen` (runs H: `mum1.gen`, female), moved to the shower's
  middle, with its starting Hotness or Coldness set by `chem`.
- No creature can switch the shower on or off: the runs give it
  `bhvr 0 0`, so the dose does not depend on what the creature chooses to
  do. The shower is then switched on as its Activate 1 does it, or left
  off.
- Every 2 seconds for 90 seconds the creature's Hotness and Coldness are
  read, and a creature that has walked out from under the shower is moved
  back.
- At the end the game is closed through its window, which saves the
  world, and the shower's timer script is read from the saved
  `World.sfc`.

Times are seconds from when the shower was switched on, at the normal
world speed.

| Run | Row 92 | World loaded | Creature | Start | Shower | Hotness at 0 / 20 / 40 / 60 / 90 s | Timer script saved |
| --- | --- | --- | --- | --- | --- | --- | --- |
| A | off | stock | dad1, male | comfortable | on | 0 / 64 / 131 / 212 / 255 | stock |
| B | on | stock | dad1, male | comfortable | on | 0 / 0 / 0 / 0 / 0 | fixed |
| C | off | stock | dad1, male | Hotness 200 | on | 200 / 243 / 248 / 255 / 255 | stock |
| D | on | stock | dad1, male | Hotness 200 | on | 200 / 94 / 0 / 0 / 0 | fixed |
| E | on | stock | dad1, male | Hotness 200 | off | 200 / 164 / 147 / 143 / 131 | fixed |
| F | off | saved by D | dad1, male | Hotness 200 | on | 200 / 102 / 10 / 0 / 0 | fixed |
| G1 | off | stock, then a changed timer script injected: `21 20` in place of `21 10` | dad1, male | comfortable | on | 0 / 138 / 250 / 255 / 255 | changed |
| G2 | on | saved by G1 | dad1, male | comfortable | on | 0 / 138 / 250 / 255 / 255 | changed |
| H1 | off | stock | mum1, female | comfortable | on | 0 / 70 / 144 / 224 / 255 | stock |
| H2 | on | stock | mum1, female | Hotness 200 | on | 200 / 102 / 10 / 0 / 0 | fixed |
| I1 | off | stock | dad1, male | Coldness 200 | on | 0 / 69 / 147 / 227 / 255 | stock |
| I2 | on | stock | dad1, male | Coldness 200 | on | 0 / 0 / 0 / 0 / 0 | fixed |

Coldness in runs I1 and I2, at the same times: 200 / 92 / 0 / 0 / 0 with
the stock shower and 200 / 98 / 6 / 0 / 0 with row 92.

- The stock shower heats every creature to 255: a comfortable or cold one
  in 68 to 76 seconds (A, H1, I1), a hot one in 26 seconds (C).
- With row 92 a comfortable or cold creature stays at 0 (B, I2), and a
  hot one is at 0 within 42 seconds (D, F, H2). Without the shower a hot
  creature fell only to 131 in 90 seconds (E).
- Coldness falls under either shower (I1, I2).
- A world saved with row 92 on kept the fixed script, and with the row off
  it still cooled (F).
- A changed timer script was kept with row 92 on: it ran as changed, the
  creature heating as in G1, and was saved unchanged (G2).
- A creature in the game does other things too, so its Reward and
  Punishment are not compared here; the test above measures them.

To repeat a run, start the game with `Row92` set in `librefixes.ini`, on
a fresh copy of `Eden.sfc` saved as `World.sfc` (runs F and G2: on the
world that run D or G1 saved), and send these CAOS commands one at a time
in the game's CAOS console (View > CAOS Console, Ctrl+Shift+C). The runs
above sent the same commands over the game's `\\.\pipe\SFC_OLE` pipe.

```
enum 2 12 1,dde: putv posl,dde: putv posr,dde: putv posb,next
enum 4 0 0,kill targ,next
inst,new: crea tokn dad1 1,mvto 1309 1093,slim,chem 5 200,chem 4 0
enum 2 12 1,bhvr 0 0,next
enum 2 12 1,anim [12R],tick 25,setv actv 1,next
enum 4 0 0,dde: putv chem 5,dde: putv chem 4,dde: putv posl,dde: putv posr,next
```

- The first command gives the shower's left, right and bottom edges, 1257,
  1361 and 1093 in the stock world. `mvto` takes the creature's middle and
  bottom, and is always followed by `slim`.
- The second removes the creature that a saved world holds (runs F and
  G2).
- The third makes the creature: `dad1 1` is a male from `dad1.gen`; runs H
  use `mum1 2`, a female from `mum1.gen`. `chem 5` sets its starting
  Hotness and `chem 4` its Coldness: 0 and 0 for a comfortable start, 200
  and 0 for a hot one, 0 and 200 for a cold one.
- The fifth switches the shower on, as its Activate 1 script does. Leave it
  out for a run with the shower off.
- The last reads Hotness, Coldness and the creature's left and right
  edges. Repeat it every 2 seconds, and when the creature has left the
  shower's span, send `enum 4 0 0,mvto 1309 1093,slim,next`.
- For run G1, send `scrx 2 12 1 9` and then
  `scrp 2 12 1 9 stim tact 0 255 0 0 21 20 36 10 38 10 34 10,endm` before
  making the creature.
- At the end, save the world (World > Save the world). Run with the game
  folder, the test then reports the shower's timer script in `World.sfc`
  as stock, fixed, or changed or absent. The runs above closed the game
  through its window, which also saves the world.

## 6. What is not known

- How 21 got into the script. 21 is 0x15 and 37 is 0x25, one hexadecimal
  digit apart, which would fit a slip, but nothing shows how it happened.
- Whether every release shipped this script. The world files read here
  are one installation's; the 1996 and 1997 retail worlds were not
  checked. The test reports what the world files it is given hold.
- The report's example also raises sleepiness. No shipped script gives
  it, and row 92 does not add it.

## 7. Sources

- S. Grand, D. Cliff and A. Malhotra, "Creatures: Artificial Life
  Autonomous Software Agents for Home Entertainment", Millennium Technical
  Report 9601 and University of Sussex CSRP 434, 1996, section 3.1.2,
  p. 6:
  <https://www.sussex.ac.uk/informatics/cogslib/reports/csrp/csrp434.pdf>.
  Also in the proceedings of Agents '97, pp. 22-29.
- O. E. Wood, "Autonomous characters in virtual environments: The
  technologies involved in artificial life and their affects on perceived
  intelligence and playability of computer games", MSc thesis, Durham
  University, 2005, section 2.2.6, p. 54:
  <https://etheses.durham.ac.uk/id/eprint/2374/1/2374_384.pdf>. It retells
  the report's shower example.
- The Creatures Development Guide, the Creatures 1 SDK document: the
  stimulus items (`STIM`) and the genera of simple objects.
- The game's files: the scripts in `Eden.sfc` and `World.sfc`, the genomes
  in `Genetics`, the chemical names in `allchemicals.str`, `tips.txt` and
  `CREATURES.HLP`.
- Code: `src/c1/scripting/stock_script_fixes.cpp` (the repairs and
  `repair_stock_scripts`), `C1WindowsDocument::repair_world_data` in
  `src/c1/platform/windows_document_host.cpp` (runs them when a world
  loads), and `Creature::apply_stimulus` in `src/c1/creatures/creature.cpp`
  (native @0040b8a0).
