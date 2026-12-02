# Extensions

This is the list of LibreCreatures' own extensions: behaviour that the
original game never had.  They are kept apart from the fixes of original
defects ([original-bugs.md](original-bugs.md)), and every one can be
switched back to stock LibreCreatures behaviour.

## Rules for an extension

1. **Switchable.** Each row below has a switch, `LC_EXT_<row>` in
   [`src/c1/common/extensions.hpp`](../src/c1/common/extensions.hpp), and
   the code keeps the stock behaviour beside the extension:

   ```cpp
   if (LC_EXT(1)) {
       ... the extension ...
   } else {
       ... stock LibreCreatures, unchanged ...
   }
   ```

   With a row off, the game behaves exactly as without it, including the
   order of the C runtime's `rand()` draws.  An extension that needs random
   numbers uses its own generator.
2. **Saves stay compatible.** No extension changes the world file.  State
   an extension keeps lives in memory, or in its own file beside the world,
   so a world saved with any set of rows opens in stock LibreCreatures and
   in the original game.
3. **No step back.** An extension adds to what the native game does; it
   never takes away something a player could do or see before.
4. **Tested.** New logic is written as plain functions or classes with
   test hosts, and has a portable test that the Linux CI runs
   (`scripts/run-portable-tests.sh`).
5. **Documented.** The row below, and the system's own page (for example
   [creatures.md](creatures.md)), are updated with the code.

To add an extension: take the next free row number (numbers never change),
add `LC_EXT_<row>` to `extensions.hpp`, an entry to the catalog in
[`extensions.cpp`](../src/c1/common/extensions.cpp), and a row to the table
below.

## Switching rows

- **In the game:** `libreextensions.ini` beside `Creatures.exe` holds one
  `Row<N>=0|1` line per row (section `[Extensions]`) and the extensions'
  settings (section `[Settings]`).  The game writes it with every row at
  its recommended default on first start, and adds back any row or setting
  that is missing or invalid.  A row this build does not know is ignored.
- **For the lab:** the environment variable `C1_EXT_ROWS` is applied after
  the ini: a comma list, in order, where `none` turns every row off, `all`
  every row on, `<row>` one row on and `-<row>` one row off.  `none` runs
  stock LibreCreatures; `none,2` runs row 2 alone.
- **At build time:** `-DLC_EXT_<row>=0` compiles a row out.  The native
  build (`LC_NATIVE_MODE`) compiles every row out.

## Rows

| Row | Extension | System | Default | Since |
| --- | --- | --- | --- | --- |
| | *(none yet)* | | | |

## Speech extension foundations

The speech extension (rows to come) is built on these pieces.  They are in
place now and change nothing on their own.

- **Module.** [`src/c1/creatures/speech/`](../src/c1/creatures/speech/).
  `creature.cpp` keeps the native phrase code; the extension's rows branch
  from it at the native call sites.
- **Occasions.** Each phrase is said for a reason: a script's `sayn`
  (`script`), the native 1-in-6 roll when the action changes
  (`spontaneous`), hearing "what" (`what`), repeating a word just taught
  (`echo`), or, later, the extension's own urge to speak (`urge`).  The
  native call sites mark theirs with `speech::OccasionScope`.
- **Own random numbers.** `speech::SpeechRandom` (SplitMix64), so the
  extension never draws from `rand()`.
- **Snapshot.** `speech::SpeechSnapshot` copies what the planner may read:
  drives, the chosen action, the attention category of what the creature
  attends to, each word's reinforcement, the goal-direction weights (which
  kinds of object relieved which drives), sleep and death, and the
  reward and punishment inputs.  The planner sees only this plain data, so
  a test case is a table.
- **Reward and punishment.** Read from the genome's decision lobe, not from
  fixed chemical numbers (`speech/reinforcement_signal.hpp`).  The lobe's
  state rule adds one dendrite type's sum and subtracts the other's; the
  chemical input in the added type's reinforcement rule is reward, the one
  in the subtracted type's is punishment.  In the stock genome that is
  Reward (chem0) and Punishment (chem1), as `scripts/brain_concepts.py`
  reads them too.  When a genome's rules do not say, the snapshot marks the
  signal unknown and no extension uses it.
- **Lab trace.** `C1_LAB_TRACE_CATEGORIES=speech` writes one line for every
  phrase a creature says, native ones included:

  ```
  moniker=<hex> why=<occasion> said="<phrase>" act=<action>
      target=<classifier attended, 0 for none> att=<attention category or -1>
      drives=<drive>:<level>,... native=drive|action
  ```

  `drives` lists the three strongest drives.  The native lines give the
  baseline that the speech rows are measured against.

The plan for the speech rows: the creature speaks when something matters
to it (an urge built from its drives, pain, reward and what it attends
to), says what is actually happening to it in the native word order, and
asks for what has helped it before (from its own goal-direction weights)
only when its brain chooses to express a need.  Native occasions keep
teaching listeners every word exactly as they do today.
