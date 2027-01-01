# Creatures' turns

This page tells how a creature turns round, what goes wrong with it in the
original game, and what LibreFixes rows 131, 132 and 133 change. Informal
name: the turn fixes.

Rows 131 and 132 mend two defects of the executable's pose step. Row 133
mends one pose of the shipped genomes: it has nothing to do with turning,
and is on this page because it was found, tested and measured together
with the other two. With the three rows off LibreCreatures moves as the
original does, tick for tick (sections 4 and 5).

## 1. How a creature turns

A pose is fifteen characters: the facing, the head, the body, three for
each leg, two for each arm and two for the tail. A digit sets its part and
`X` leaves the part as it is. Each creature has a table of a hundred poses
from its genome. A script names one of them as the target pose (`pose`) or
plays a sequence of them (`anim`), and a gait is such a sequence too. Once
a tick `Creature::AdvancePoseAnimation` @0043bb20 moves the current pose
one step towards the target pose.

The facing, the first character, is one of:

| Character | Facing |
| --- | --- |
| `0` | the back view: the creature's back is to the camera |
| `1` | the front view: the creature faces the camera |
| `2` | east |
| `3` | west |
| `?` | towards the motion link, the thing the creature attends to (`_it_` in its scripts) |
| `!` | away from the motion link |
| `X` | as it is |

A turn from one side to the other takes three ticks:

| Tick | Facing | Head |
| --- | --- | --- |
| 1 | the old side | to the camera |
| 2 | the front view | to the camera |
| 3 | the new side | to that side |

For a pose that faces a link whose plane is behind the creature's, the head
turns away from the camera instead and the turn passes through the back
view.

Five rules of the original matter below.

- **The side is found anew every tick.** `?` and `!` take their side from
  one comparison, the link's aim point against the creature's standing
  foot, with no dead zone. The aim point of another creature is its head.
- **A step is taken only while the target pose names a side**: `2`, `3`,
  or `?` and `!` with a link. Under a pose that keeps the facing (`X`, or
  `?` and `!` without a link) a turn is left where it stands.
- **A `?` counts as reached.** `Skeleton::IsPoseAtTarget` @0043be70
  compares only the digits of the target pose. A gait or an `anim` goes on
  to its next pose, and a script goes on from its `pose`, when the pose is
  reached. For a pose that faces the link that can be in the middle of a
  turn.
- **In the front and back views nothing moves.** Each part shows one
  picture whatever its pose, and the standing foot does not step.
- **A creature sees to one side.** `Creature::CanPerceiveObject` @00409750
  hides a thing that lies wholly behind the standing foot of a creature
  that faces east or west. In the front and back views the creature sees
  both sides.

## 2. The three defects

### 2.1 A link at the creature's own place has no side (row 131)

A link at the creature's own place is east or west of the standing foot by
a few pixels, and the turn itself moves those pixels:

- An object the creature carries hangs on its hand and goes round with the
  creature. Under a pose that holds the hand behind the standing foot, or
  one that faces away from the link, it is on the wrong side again after
  every turn.
- A link that lies at the standing foot changes sides when the creature,
  turning, comes to stand on its other foot.
- Another creature on the same spot is aimed at by its head, which leans to
  the side that creature faces. When it turns, its head changes sides, and
  two creatures that attend to each other turn each other round.
- A lift or a vehicle holds a creature by its outline:
  `Skeleton::UpdateAnchorAndBounds` @0043b950 moves the standing foot until
  the outline is inside the cabin, into the middle of it when the cabin is
  the narrower of the two. The foot then stands east of the cabin's middle
  when the creature faces east and west of it when it faces west: up to 15
  pixels apart for a norn and about 50 for a grendel, whose tail is behind
  it. A link between the two places is behind the creature whichever way it
  faces.

The creature turns round and round for as long as the pose lasts, and a
script that waits for the pose does not go on. The sneeze and the cough
(creature scripts 66 and 67) wait for a pose that leans back with the hand
behind the foot: a creature that sneezes with something in its hand turns
to it, finds it behind again, and never gets its head up. An involuntary
action shuts the brain out until the creature's attention moves, so the
creature neither eats nor sleeps meanwhile.

In eight hands-off worlds of the original (section 5), 18 of 1,879
flinches, sneezes and coughs lasted longer than 30 ticks, 15,013 ticks
together; they take 13 or 14. In 12 of the 18 the link was the object in
the creature's own hand, in 6 another creature. The longest was a sneeze
with honey in the hand: 12,145 ticks, 20 minutes on the game's clock, and
3,035 turns, while the norn's hunger rose to its limit.

Creatures 2 has the same two poses, and there the turn is gone from them.
They are poses 71 and 72, `?332222221100XX` and `?122222121112XX`; the
norn of Creatures 2 has `X33222222110010` and `X12222212111201`. Every
digit from the head to the arms is kept, the last two places now drive
the tail, and the facing is `X`, keep, instead of `?`. The poses that
Creatures 2 adds for the cough (98 to 101) and for the end of the sneeze
(106) begin with `X` as well, while its flinch (pose 75) still begins with
`?`. Of the 86 poses that a newborn norn of the original has, the norn of
Creatures 2 keeps 44 as they are and only adds the tail to 7; 33 differ
in other digits; these two are the only ones whose facing was changed
and whose other digits, the tail aside, were not. A norn of Creatures 2
sneezes and coughs the way it stands. Its grendel and its ettin still
carry the two poses with the `?`.

### 2.2 A turn that the pose stops asking for (row 132)

By the second and third rules a walk or a script goes on to its next pose
in the middle of a turn, and most poses keep the facing. What then shows
depends on how far the turn had come.

- **After the first step** the head comes back and the creature goes on
  facing the old side. The normal walk of the grown creatures faces the
  link only in its first pose (13; poses 14 to 16 keep the facing). A walk
  that starts with the link behind the creature goes a whole cycle away
  from it, turns into the front view at the cycle's second start, plays
  the three other poses there without moving, and faces the link at its
  sixteenth tick.
- **After the second step** the creature stays in the front or back view
  until a pose names a side again. A creature that comes to rest or falls
  asleep in that tick stays in the view for as long as it rests.

In the same eight worlds there were 737 stays of three ticks or more in
the front or back view, 16,769 ticks together, 0.75% of all creature time:
6,597 ticks at rest, 5,506 while pushing something, 3,100 asleep. The
longest was 687 ticks.

### 2.3 The reaching pose that lost a character (row 133)

Poses 4 to 7 are the poses for reaching a link 18 to 35 pixels from the
standing foot, from foot height up (`Skeleton::SelectTargetPoseForMotion`
@0043bf40). Pose 6, for a link 36 to 53 pixels above the foot, is one
character short in every shipped genome: `?12112110123XXX`, fourteen
characters and a fill. The last digit of the second leg is missing and the
digits after it sit one place early. That leg's foot takes the first digit
of the arms, the first arm the next two, and the forearm of the reaching
arm is not driven at all: the creature reaches with one foot on tiptoe and
its other arm a step out of place. Pose 6 is the only one of the hundred
poses with an undriven part other than the tail.

With the digit back, `?121121120123XX`, every part lies between the
reaching poses for lower and for higher links (5 and 7).

## 3. What the rows change

**Row 131.** A creature that faces a side does not begin a turn while its
link is at its own place:

- in its own hand (the test `SelectTargetPoseForMotion` makes at 0043bf73),
  or
- less than 16 pixels from its standing foot. This is the distance within
  which the head rule of the same pose step already looks at the camera or
  away instead of to a side.

Another creature counts by its standing foot, not by its aim point. A
creature aboard a lift or a vehicle counts by the middle of its outline,
as a link and for its own side, and its own place reaches from its
standing foot to that middle and 16 pixels beyond either. The foot alone
would not do there, as section 2.1 tells; the middle alone would not do
either, because in a cabin with room to spare the creature turns on its
foot and the middle swings forward. A turn that has begun for the link's
side goes on though the link has come to the creature's own place
meanwhile, as in the original: the place only keeps a turn from beginning.
In the front or back view there is no side to keep, and the original's
comparison runs on these places.

**Row 132.** The creature remembers the side it is turning to, and under a
pose that keeps the facing the turn goes on to that side:

- always, once the body is in the front or back view;
- after the first step, while the creature plays a sequence of poses, a
  gait or an `anim`: the pose that began the turn is one of the sequence,
  and the poses after it keep the facing it asked for.

Under a single pose, as the rest and sleep scripts set, a turn is given up
after its first step, as in the original: the head comes back and the
creature goes on seeing the side it saw. Section 6 tells why. A turn that
began with the head turned away goes on through the back view. A creature
that is in the front or back view with no turn to go on with, as one
loaded from a world saved in that tick, turns to the side of its link, and
east without one. A creature one of whose own poses asks for the front or
back view is left in that view and its target obeyed: there the view may
be meant. None of the shipped genomes has such a pose.

**Row 133.** Wherever a target pose is read from the pose table (the
reach, `pose`, gaits and `anim`), a pose 6 whose text is exactly the
shipped one is played with the digit back. The table, the genome and saved
worlds keep the shipped text, and a pose 6 that differs from it, as a
mutation or an edited genome makes it, is played as it is.

For all three rows:

- They are on by default. Switch them in Options > LibreFixes ("Creatures:
  a creature does not keep turning round at a thing at its own place",
  "Creatures: a creature finishes the turn it has begun", "Creatures: the
  reaching pose that lost a character is whole again"), or in
  `librefixes.ini` beside the game:

  ```
  [Fixes]
  Row131=0
  Row132=0
  Row133=0
  ```

- A switch takes effect at the creature's next pose step. Nothing of the
  rows is saved with a world: the side a creature is turning to is kept
  only while the game runs.
- Each row works without the others.
- `anim` and everything else about poses is as in the original (section 7).

## 4. The tests

### 4.1 Portable tests

Three tests need no game files. `scripts/run-portable-tests.sh` builds and
runs them with the other portable tests. The default build checks the
fixed behaviour. Each of the three also builds with `-DLC_NATIVE_MODE`,
where it checks the original's behaviour, and with `-DLC_COMPAT_RUNTIME`,
where it checks both, switching the row.

`tests/c1_creature_link_facing_test.cpp` (row 131) steps a creature
without a body, and one with a body of one picture for each view, through
its poses:

- a link far off is turned to in three ticks, through the back view when
  its plane is behind, and turned away from through the front view
  whatever its plane, with the row on or off;
- just inside, on and just outside the 16 pixels, on both sides, for `?`
  and for `!`;
- a link the creature carries, one that something else carries and one
  that carries the creature;
- another creature as the link, counted by its standing foot;
- from the front or back view the creature goes to the side its link's
  place is on, a link at its own place included, for `?` and for `!`;
- the sneeze with the link in the hand: endless with the row off, over in
  its time with the row on;
- a turn that has begun goes on; a link that changes sides, or that the
  creature takes into its hand, calls it off;
- a rider in a cabin narrower than itself, a rider with room to turn,
  another rider as the link, and a rider at the seam of the world.

`tests/c1_creature_turn_test.cpp` (row 132):

- one step into a turn and then a pose that keeps the facing, in a
  sequence and under a single pose;
- two steps into a turn;
- nothing is added to a turn that is over, given up or never began;
- the start of a walk towards a link behind the creature: the creature
  faces the link at tick 16 with the row off and at tick 3 with it on;
- a creature loaded in the front or back view, also one with the kinds of
  poses the shipped genomes have;
- a creature one of whose poses names the front or the back view.

`tests/c1_creature_reach_pose_test.cpp` (row 133):

- only the shipped text of pose 6 is changed, and only with the row on;
- the restored pose lies between poses 5 and 7 in every part, and the
  shipped one does not;
- the reach chooses pose 6 for a link 18 to 35 pixels away and 36 to 53
  pixels up, on either side;
- the other readers: the table index, `pose`, a gait and `anim`;
- what the creature shows when it steps from pose 5 into pose 6.

The tests were also run against the rules broken on purpose, one change
at a time: a limit moved by a pixel, a condition left out or turned
round, a reader of the pose table left as it was, the first form of row
132 (section 6). Of 48 such changes 47 fail the test of their row. The
48th, which takes a side the creature already faces for a turn in
progress, gives the creature the facing it has and changes no pose.

### 4.2 The original's own functions

`tests/equivalence/skeleton_equivalence.cpp` runs the original's functions
and LibreCreatures' side by side on random cases
(`tests/equivalence/README.md`, "Skeleton: body layout, stepping, poses
and movement"). For these rows its cases
also have another creature as the motion link, riders, sequences of poses
in play, pose tables that name only east and west, and the shipped pose 6.
Run of 2027-01-01: 20,000 cases, 320,000 operations, 25,115 pose steps.

| Build | Cases that differ from the original |
| --- | --- |
| LC native | 0 |
| only row 131 fixed | 396, each first in AdvancePoseAnimation |
| only row 132 fixed | 2,252, each first in AdvancePoseAnimation |
| only row 133 fixed | 414, each at its first reading of the shipped pose 6 |
| LC as shipped | 12,032, the same cases as a build with only rows 22, 88, 93, 109, 117, 118, 121 and 131 to 133 fixed |

The cases held 845 poses facing a link at the creature's own place (219 of
them aboard a vehicle), 2,510 keeping a front or back view that no pose of
the creature names, 547 keeping a side with the head to the camera or away
(293 of them with a sequence of poses in play) and 550 readings of the
shipped pose 6.

### 4.3 Scans with the shipped creatures

The same pose code was also stepped outside the game with the shipped
genomes and body data, which are not in this repository: 56 kinds of
creature (the six norn breeds and the grendel, both sexes, as baby, child,
adult and old), a link at every second pixel from 96 pixels west of the
standing foot to 96 east, both facings, 100 steps a case.

| Scan | Cases | Still turning at the end: original | Rows on |
| --- | --- | --- | --- |
| On the ground, every pose that faces the link or away from it | 618,472 | 163 | 0 |
| In a cabin 30 to 400 pixels wide, five poses (stand, reach, sneeze, cough, flinch) | 869,120 | 37,237 | 0 |
| In a cabin, every pose that faces the link or away from it | 4,998,784 | not run | 0 |

Two creatures on one spot that attend to each other, in a cabin, each of
the 56 kinds with its like (17,920 cases) and in mixed pairs (10,752
cases): with the original's rule 1,756 of 4,480 and 1,408 of 2,688 pairs
that stand turn for ever, and 2,490 and 1,580 sneezes do not end; with the
rows on none turns for ever, and every sneeze, cough and flinch ends
within 11 steps.

## 5. In the game

### 5.1 The set-up

- The game is the x86 runtime build (`LC_COMPAT_RUNTIME`, the kind that is
  released) of the fix, made by the project's Windows workflow, under Wine
  9.0 on Linux. The world test hook runs it with no window
  (`tests/equivalence/README.md`, "Long unattended runs"):
  `C1_HEADLESS_SEED`, `C1_HEADLESS_REPAIR=1`, `C1_HEADLESS_SWEEP=3600`,
  `C1_HEADLESS_PIN=1`, `C1_HEADLESS_SCRIPT`, `C1_HEADLESS_EVENTS` and
  `C1_HEADLESS_POSELOG=2`, which writes a line per creature and tick with
  its poses, facing, standing foot, action and motion link. The trace
  categories `lifecycle` and `actions` give the stimuli and their
  chemicals (`C1_LAB_TRACE`, [neorender.md](neorender.md)).
- A world is a fresh copy of the stock `Eden.sfc`. The script makes four
  eggs at tick 0 with the Hatchery's own commands, from `mum1`/`dad1` to
  `mum4`/`dad4`, which hatch at tick 2,400; the world's grendel hatches by
  itself. Nothing touches the creatures. One script line stands for a
  carer who feeds: once a game minute a hungry norn gets starch
  (`600+600 enum 4 1 0,doif chem 3 gt 160,chem 57 120,endi,next`). Worlds
  differ in their random seed alone.
- A run is 60,000 ticks, 100 minutes on the game's clock: the norns are
  children and youths. The long runs of section 5.3 are 240,000 ticks, in
  which they grow up and breed.
- "Rows on" is the game as shipped. "Rows off" has
  `C1_NATIVE_ROWS=131,132,133`; a row alone has the two others in that
  list.
- "The original" is the 1996 executable, driven tick by tick by a
  native-side runner with the same seed, script and pinned addresses,
  which writes the same line per creature from the original's memory. The
  runner is not in this repository. On the eight worlds of section 5.2
  LibreCreatures' native build and the original wrote the same event file,
  byte for byte: 274,247 to 279,848 creature lines a world.

### 5.2 The defects: eight worlds of 60,000 ticks

Seeds 1 to 8; four norns and a grendel in each world.

- An involuntary action is counted from its first tick to its last.
- A stay is a run of ticks in the front view or in the back view. The
  dying sequence is left out.
- A turn starts at the first tick in the front or back view after a side
  view. It is called spontaneous when the creature went on doing the same
  thing through the five ticks before it (the same action, involuntary
  action, sequence and kind of link, carried or not) under a pose that
  faces the link or away from it: then only the link's side can have
  started it. A spin is three or more spontaneous turns, each within 12
  ticks of the last.

| | Original | Rows off | Rows on |
| --- | --- | --- | --- |
| Creature-ticks | 2,227,839 | 2,237,053 | 2,230,020 |
| Flinches, sneezes and coughs | 1,879 | 1,277 | 1,794 |
| of them longer than 30 ticks | 18, 15,013 ticks together | 3, 386 ticks | 0 |
| the longest, ticks | 12,145 | 309 | 17 |
| Stays of 3 ticks or more in the front or back view | 737, 16,769 ticks together | 1,250, 18,517 ticks | 0 |
| the longest, ticks | 687 | 569 | 1 |
| Turns | 35,345 | 40,123 | 24,413 |
| of them spontaneous | 14,895 | 7,395 | 1,376 |
| Ticks with the link in the creature's own hand | 66,570 | 96,086 | 108,390 |
| spontaneous turns in them | 5,430 | 2,907 | 0 |
| Spins | 836, 8,544 turns | 494, 3,417 turns | 7, 23 turns |
| Ticks with pose 6 as the target pose | 19,621, as shipped | 21,218, as shipped | 19,448, restored |

- "Rows off" differs from the original by LibreCreatures' other fixes
  (rows 69 and 70 change the creatures' scripts, for one), so its numbers
  are its own; the defects are the same.
- With the rows on no flinch, sneeze or cough is longer than 17 ticks and
  no stay longer than one tick: every turn passes through the front or
  back view and goes on.
- In each of the 7 spins left the link moves from one side of the
  creature to the other and back: twice the bouncing ball, five times
  another creature. They are 3 to 5 turns long.
- The reach is pose 6 for 0.9% of all creature time, about 600 times a
  world.

The table was measured before the shipped creatures' joints were corrected
(rows 116 to 118 and 121), which moves the standing foot of some creatures
by a few pixels. The same eight worlds were run again with those rows in:

| | Rows off | Rows on |
| --- | --- | --- |
| Flinches, sneezes and coughs | 2,177 | 1,885 |
| of them longer than 30 ticks | 21, 24,688 ticks together | 0 |
| the longest, ticks | 21,966 | 19 |
| Stays of 3 ticks or more in the front or back view | 1,211, 18,406 ticks together | 0 |
| Spontaneous turns with the link in the creature's own hand | 9,940 | 0 |

The longest is a cough of the grendel with a carried object, 6,275 turns
long, which lasted until the run ended. In four of the worlds
the native build and the original were run again, too, and wrote the same
event file, byte for byte.

### 5.3 The creatures' life

From the first turn that a row changes, two runs of one seed are two
different histories. The rows on are therefore compared with the rows off
over many worlds, world by world. p is the probability of a mean
difference that far from zero when the sign of each world's difference is
random (20,000 draws). A drive is 0 to 255, and its mean is taken over the
norn-ticks of a world.

**Hands-off, 60,000 ticks, 128 worlds.** Seeds 1 to 64 were run first.
Seeds 65 to 128 were run afterwards, to see on worlds of their own what the
first 64 had shown.

| Per world | Rows off | Rows on | p |
| --- | --- | --- | --- |
| Norns alive at the end, of 4 | 3.99 | 3.99 | |
| Time asleep | 5.17% | 5.31% | 0.56 |
| Meals | 67.9 | 68.0 | 0.95 |
| Punches the norns took from the grendel | 66.9 | 65.9 | 0.88 |
| Pixels walked per 1,000 ticks | 2,191 | 2,194 | 0.93 |
| Mean pain | 28.6 | 29.4 | 0.42 |
| Mean hunger | 216.4 | 217.2 | 0.51 |
| Mean fear | 38.2 | 40.2 | 0.19 |
| Mean anger | 47.5 | 47.1 | 0.71 |
| Mean sleepiness | 63.1 | 63.9 | 0.55 |
| Mean tiredness | 96.7 | 102.7 | 0.023 |
| Mean boredom | 148.5 | 140.9 | 0.008 |
| The world's longest flinch, ticks | 40.8 | 16.4 | < 0.001 |
| The world's longest sneeze, ticks | 65.5 | 13.9 | < 0.001 |
| The world's longest cough, ticks | 186.9 | 8.7 | < 0.001 |

- One norn died in each arm: the same newborn of seed 98, 160 ticks after
  it hatched. Grendels died 10 times with the rows off and 19 times with
  them on (in 10 and 17 worlds, p 0.17); in the long runs below, 30 and 23
  times.
- Tiredness and boredom differ, and in both halves of the worlds:
  tiredness by +6.7 and +5.4, boredom by -7.9 and -7.2.
- Fear differed in the first 64 worlds (41.1 against 36.1, p 0.022) and
  not in the second 64 (39.3 against 40.3, p 0.66).

**Where the tiredness comes from.** Per norn and 10,000 ticks:

| | Rows off | Rows on | p |
| --- | --- | --- | --- |
| Ticks in the front or back view | 301 | 128 | < 0.001 |
| Ticks in the push action | 2,951 | 2,840 | 0.012 |
| of them in the front or back view | 74 | 18 | < 0.001 |
| Decisions for an action | 457.6 | 446.6 | 0.042 |
| Stimuli of acts carried out (pushed, pulled, stopped, approached, got, walked on, played) | 97.7 | 100.5 | 0.019 |
| of them "I have got" | 7.91 | 8.81 | 0.0003 |
| Tiredness that stimuli brought (chemical 22) | 334.5 | 352.4 | 0.0066 |
| Tiredness that stimuli took (chemical 38) | 644.8 | 649.8 | 0.83 |
| Rests | 18.5 | 18.2 | 0.52 |
| Mean length of a rest, ticks | 82.2 | 81.8 | 0.80 |
| Ticks asleep | 517 | 531 | 0.56 |
| Ticks with tiredness over 174 | 2,477 | 2,795 | 0.0054 |

A norn's tiredness rises by the stimuli of its own acts and falls by those
of rest and sleep. With the rows on a norn loses less time to turning: it
is in the front or back view for 1.3% of its time instead of 3.0%, and its
pushes take less of it. It decides less often and carries out more of what
it decides, and it rests and sleeps as much. So it stands a little higher
in tiredness, and lower in boredom, which most of the same stimuli take
down. The shipped genomes' receptor for the tired walk answers tiredness
over 174: the norns are there for 27.9% of the time against 24.8%.

Two things about this are not settled.

- The largest part of the extra tiredness, 12 of the 18 units, is the
  stimulus of walking on, which the scripts of the "west" and "east"
  actions (creature scripts 26, 27, 42 and 43) give every 20 ticks once a
  walk has lasted 50: 8.1 against 6.6 times, p 0.11. The surplus is
  carried by a few worlds in which a norn aboard a lift or a vehicle stays
  in the "west" action for hundreds of ticks: the mean of that time is 94
  ticks against 61, its median 35 against 34. Without the 40 worlds that
  have more than 100 such ticks, west or east, in either arm, the stimulus
  is given 5.2 against 4.9 times (p 0.18), and tiredness still differs by
  +5.8 (p 0.062), boredom by -10.2 (p 0.0035) and the tiredness brought by
  +13.9 (p 0.0042).
- The norns are in the "west" action for 382 ticks against 332 (p 0.016)
  and in "east" for 304 against 297 (p 0.51). Why the two differ is not
  known. Neither row acts in the walks of those scripts: with a motion
  link their poses keep the facing, and without one a `?` keeps it.

Run with each row alone (section 6), the first 64 worlds do not tell which
row the tiredness belongs to: the effect on its mean is +3.2 for row 131
(p 0.17), +4.6 for row 132 (p 0.060) and +1.2 for row 133 (p 0.68).

**Hands-off, 240,000 ticks, 32 worlds** (seeds 1 to 32):

| Per world | Rows off | Rows on | p |
| --- | --- | --- | --- |
| Norns alive at the end | 6.09 | 5.75 | 0.45 |
| Founders alive at the end, of 4 | 3.97 | 3.97 | |
| Norns born | 2.16 | 1.78 | 0.40 |
| Eggs laid | 2.25 | 1.91 | 0.48 |
| Grendel deaths | 0.94 | 0.72 | 0.45 |
| Meals | 136.7 | 130.1 | 0.56 |
| Punches the norns took from the grendel | 328 | 355 | 0.53 |
| Mean pain | 37.2 | 40.7 | 0.23 |
| Mean hunger | 237.8 | 240.1 | 0.015 |
| Mean fear | 42.2 | 45.1 | 0.37 |
| Mean tiredness | 100.5 | 104.1 | 0.60 |

Two norns died with the rows off and one with them on, all in the world
of seed 7. Hunger is the one measure here under p 0.05: higher by 0.9%
with the rows on, in 24 of the 32 worlds. The 128 shorter worlds do not
show it (p 0.51).

**Tended, 240,000 ticks, 16 worlds** (seeds 1 to 16). The script stands
for a player who tends the norns closely: it injects the 32 object packs
that come with the game, feeds the norns, brings them food and toys,
teaches them words, pats and moves them, sends them to sleep and wakes
them, and works the machines. The norns are fed and kept together, so
their drives are other than in the hands-off worlds (mean hunger 7).

| Per world | Rows off | Rows on | p |
| --- | --- | --- | --- |
| Norns alive at the end | 4.25 | 4.31 | 1.0 |
| Founders alive at the end, of 64 in all | 64 | 63 | |
| Norns born, in all | 4, in one world | 6, in two worlds | |
| Meals | 49.9 | 49.4 | 0.88 |
| Punches the norns took from the grendel | 14.3 | 0.6 | 0.027 |
| Mean fear | 6.2 | 4.1 | 0.054 |
| Mean tiredness | 4.9 | 5.6 | 0.61 |

The founder that died with the rows on (seed 7) died of an infection.
The grendel hit the tended norns in 8 worlds with the rows off and in one
with them on; the hands-off worlds show no difference in the punches
either way, and no cause was looked for.

**A difference that did not repeat.** With the first form of row 132
(section 6) the norns of the first 32 worlds took more punches from the
grendel with the rows on than with them off (68.0 against 48.8, p 0.026).
Seeds 33 to 64 were run to see it again and did not show it (69.9 against
69.2). The fear of the first 64 worlds above went the same way. A
difference found among some thirty measures is believed here when worlds
of their own show it again: of those above, only tiredness and boredom
did.

## 6. The first form of row 132, and rest

Row 132 was first written to carry on every turn that had begun, also
after its first step under a single pose. In that form it passed the tests
of section 4 and cured the stays of section 5.2 alike. The comparison of
section 5.3 then showed that with it the norns rested less.

Five arms were run on the same 64 worlds, seeds 1 to 64, 60,000 ticks:
rows off, rows on, and each row alone. The effect of a row is the mean of
the arms that have it minus the mean of the arms that do not, world by
world; p is as in section 5.3.

| Per norn and 10,000 ticks | Rows off | First form: rows on; row 132 alone | Effect of row 132 | As narrowed: rows on; row 132 alone | Effect of row 132 |
| --- | --- | --- | --- | --- | --- |
| Mean length of a rest, ticks | 83.6 | 79.0; 73.1 | -6.9, p 0.0003 | 83.3; 84.0 | +0.7, p 0.77 |
| Ticks at rest | 1,524 | 1,476; 1,403 | -69, p 0.031 | 1,489; 1,470 | -29, p 0.38 |
| Rests that began one step into a turn: mean length, ticks | 86.3 | 65.5; 60.6 | | 84.9; 81.5 | |
| Rests that ended as a thing came back into sight | 1.64 | 2.55; 2.67 | +0.98, p < 0.0001 | 1.60; 1.53 | -0.07, p 0.32 |
| Rests that ended as another creature came into sight | 6.40 | 7.08; 7.91 | +1.18, p < 0.0001 | 6.35; 6.22 | -0.03, p 0.90 |
| Mean tiredness, 0 to 255 | 95.1 | 103.8; 107.1 | +9.5, p 0.0005 | 101.8; 99.3 | +4.6, p 0.060 |

Rows 131 and 133 had no such effect in either form. The effect of the
first form was the same in both halves of the worlds: on mean tiredness
+9.2 in seeds 1 to 32 and +9.9 in seeds 33 to 64.

The cause:

- The rest script (creature script 41) sets a single pose, waits 50 ticks,
  or 120 when the creature is tired, and only then gives the stimulus that
  takes tiredness down. Tiredness falls by stimuli alone, so a rest that is
  broken off before the wait is over rests nobody.
- A creature often decides to rest one step into a turn: its head has
  turned, its body has not. The original gives the turn up there, and the
  creature lies down facing as it stood, seeing the side it saw (rule 5 of
  section 1).
- In its first form the row turned that creature round. A thing on the new
  side came into sight, `Creature::UpdatePerception` @0040bf10 gave the
  creature the stimulus of a thing seen again, its attention moved, and
  with it its action. The rests in which the creature was turned round
  lasted 32 to 36 ticks on average.

Nothing that shows is cured by that turn: one step into a turn only the
head has moved, and it comes back. The row was therefore narrowed to the
two cases of section 2.2, which do show: the body left in the front or
back view, and the walk that goes on the wrong way. The arms with row 132
were then run again on the same 64 worlds, 128 runs; the three other arms
run the same in the narrowed build, byte for byte, which was checked on
one world for each. The rests are as long as with the rows off again, and
the stimuli that ended them are as few.

Tiredness did not come all the way down: in the last column the effect
of row 132 on it is +4.6 (p 0.060), and in the 128 worlds of section 5.3
it is 6.0 higher with the three rows on than with them off. That
remainder is not a matter of rest. In those 128 worlds the norns rest as
often with the rows on as with them off (18.2 against 18.5 rests per norn
and 10,000 ticks, p 0.52) and as long (81.8 against 82.2 ticks, p 0.80),
the rests of 55 ticks or more, which reach the script's stimulus, are as
many (6.24 against 6.35, p 0.41), and they sleep as much (p 0.56). It
comes with the acts the norns carry out, as section 5.3 tells.

## 7. What is not known, and what is left as it is

- **How pose 6 lost its character.** The fourteen shipped genomes all
  hold the same text, so the loss is older than they are; nothing shows
  how it happened. Creatures 2 did not mend it: its norns, its grendel and
  its ettin carry the pose unchanged.
- **Other genomes and other worlds.** The game runs use the stock world
  and the first generation of Hatchery norns, with the mutations a
  hatching brings. Creatures of other breeds, and worlds with other lifts
  and vehicles, are covered only as far as the scans of section 4.3 go:
  the six shipped norn breeds and the grendel.
- **The first step of a turn under a single pose** is given up, as in the
  original (section 6): the head turns to the camera and back.
- **The norns' higher tiredness with the rows on** (section 5.3). Its
  largest part rests on a few worlds, the walks west and east differ for
  no known reason, and the runs with each row alone do not tell which row
  it belongs to. What it does to a population over many generations was
  not run: the longest runs are 240,000 ticks.
- **`anim` plays a creature's sequence from its second entry.**
  `Creature::Update` @00408fe0 moves to the next entry when the pose in
  play is reached, and after a new `anim` that pose is still the one from
  before, so the first entry is passed over; a sequence that loops comes
  to it when it wraps. The shipped scripts are written for this: the
  sneeze and the cough name their first pose twice. It is left as it is.
- **A head that flickers in a narrow cabin.** A pose whose head follows the
  link looks at the camera when the link is less than 16 pixels from the
  standing foot. In a cabin narrower than the creature the head's picture
  changes the outline, the cabin moves the foot by a pixel or two, and a
  link at that distance is on the other side of the limit again: the head
  changes every tick. The scans of section 4.3 find it in the original in
  227 of 31,040 cases of two kinds of creature, and the rows neither cure
  it nor add to it. No turn comes of it and no script waits for it.
- **The seam of the world.** The original compares the link's place with
  the creature's as plain numbers, so across the seam a link 15 pixels
  away counts as a world's width away on the other side. Row 131 takes
  the middle of a rider's outline on the foot's side of the seam, and
  leaves the comparison as it is.
- **A thing that passes the creature.** A creature that turns after a thing
  moving past it comes to stand on its other foot in the front view, about
  25 pixels nearer the thing; a thing that comes back the same way turns
  it again. The spins left in section 5.2 are of this kind. Each is a real
  change of sides, and the rule is the original's.

## 8. Sources

- The executable's functions, by their names in this repository:
  `Creature::AdvancePoseAnimation` @0043bb20 (the pose step and the turn),
  `Skeleton::IsPoseAtTarget` @0043be70, `Skeleton::SelectTargetPoseForMotion`
  @0043bf40 (the reach; the own-hand test at 0043bf73),
  `Skeleton::UpdateAnchorAndBounds` @0043b950 (the cabin),
  `Creature::CanPerceiveObject` @00409750 and `Creature::UpdatePerception`
  @0040bf10 (sight), `Creature::SelectWalkGait` @004082c0 and
  `Creature::Update` @00408fe0 (gaits and sequences).
- The game's files: the pose and gait genes of the 14 genomes in
  `Genetics`, and the creature scripts in `Eden.sfc` (41 rest, 66 sneeze,
  67 cough).
- Creatures 2 (the GOG release), for the end of section 2.1 and the first
  point of section 7: the pose tables of its norns, its grendel and its
  ettin in a saved world, and its creature scripts 64 (flinch), 66 and 67.
- Code: `Creature::advance_pose_animation` in
  `src/c1/creatures/creature.cpp` (rows 131 and 132),
  `Skeleton::pose_from_table` in `src/c1/creatures/skeleton.cpp` (row 133),
  and the three tests of section 4.1.
