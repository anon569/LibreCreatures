# Changes from Creatures 1 Community Edition

This is every way LibreCreatures behaves differently from the Creatures 1
Community Edition (CE) executable and the 1996 kits: defects fixed,
features added, and deliberate changes of behaviour.  Where an item is a
defect of the original, the row number in
[original-bugs.md](original-bugs.md) gives the native function and the
evidence.

Not listed: fixes to LibreCreatures' own translation of the game, which only
make it match CE again.

In the source, each change is marked where it is made: `LibreCreatures
deviation` (a native defect changed on purpose), `Not native` (something
added), or `Fix (bug N)` in the kits (that kit's `ORIGINAL.md`).

## What does not change

- The world file format.  A world saved by LibreCreatures opens in CE, and
  the other way round.
- The kit protocol (DDE, SFC.OLE and the Wine pipe), its message codes and
  the Tools menu slots.  The 1996 kits work with LibreCreatures, and the
  LibreCreatures kits work with CE.
- CAOS.  No command was removed or given a new meaning.  Additions are
  marked below.
- Tick order, the 90 ms world tick, and what a tick does, except where an
  item below says so.

## Both builds

### Creatures: brain

- Every creature updates once every five ticks.  CE stepped by four through
  five cohorts, so every fourth creature got a second brain, chemistry and
  action pass every fifth tick.  LC steps by five, so the other creatures
  keep CE's pace.  (row 1)
- Connection rules are evaluated for every rule, with fresh registers for
  each neuron.  (row 2)
- A lobe with no neurons no longer divides by zero.  (row 3)
- Dendrite migration moves the dendrites instead of zeroing the neuron's
  weights.  (rows 4, 5)
- A loose dendrite can re-attach to its own previous target.  (row 6)
- The attended object's sense reaches the brain.  CE read it as a signed
  byte, so every sense value of 128 or more arrived as 0.  (row 8)
- Optional, off by default: the **ExtendedBrainGrid** setting lets genomes
  place lobes on a 208 x 208 grid instead of 64 x 64.  Lobe sizes keep
  their limits.  Brains built before the setting changes keep their layout.
  A lobe off the standard grid is left out of brain reports to kits, and
  reported as parked in the corner of the grid, so the 1996 Science and
  Health Kits cannot write outside their arrays.

### Creatures: chemistry, genetics and disease

- A reaction adds its whole yield; CE kept only the low byte, so 1 A -> 2 B
  with 128 A made no B.  (row 50)
- A reaction with the same chemical in both reactant slots shares its
  supply between them instead of counting it twice.  (row 51)
- Mutation no longer damages the `gext` pigment tag.  (row 7)
- A mutated bacterium still makes a disease chemical (232-235), not
  chemical 0-3.  (row 42)
- Bacterial threshold mutations clamp instead of wrapping.  (row 44)
- A creature with no gestation chemical reports its pregnancy correctly.
  (row 15)
- An imported creature whose genome is renamed breeds with its own genome,
  not with whichever creature now has its old name.  (row 49)
- A creature whose generated body sprite file is missing is made visible
  again.  (row 16)

### Creatures: perception, attention and action

- Killed objects are forgotten.  `kill` parks an object off the world; CE
  left creatures remembering it there, so norns kept going "down" through
  lifts to find it (issue #11).  A killed object is dropped from every
  creature's attention, and a record keeps the last real position.  Worlds
  that already hold such a memory are repaired on load.  (row 9)
- The perception filter.  A norn riding a vehicle outside every room
  still sees the whole world, but not an object `new:` has just made,
  still waiting at the world origin for its script (the egg in the sky),
  and a creature parked outside the world sees nothing.  See
  [Perception filter](perception-filter.md).  (row 73)
- An object whose kind has no attention slot no longer overwrites other
  creature memory, and is not adopted as a fallback target.  (row 10)
- A creature whose involuntary action has no script goes back to using its
  brain.  (row 11)
- A creature only chooses a gait that has an animation.  (row 12)
- A creature with a target can always choose its gait for walking to a
  target (gait 7).
  CE tested one byte of the target's address, so for some objects, by
  where they sat in memory, it did not.  (row 99)
- A creature does not keep turning round at a thing at its own place.  A
  pose that faces the creature's target, or away from it, takes its side
  from the target's aim point against the standing foot, tick by tick.
  With the target in the creature's own hand, under its foot or, for
  another creature, on the same spot, that side changes with the turn
  itself: CE's creature turns round and round, and its sneeze or cough,
  which waits for such a pose, can go on for minutes.  The creature now
  keeps its side while the target is in its hand or less than 16 pixels
  from its standing foot, and another creature counts by its standing
  foot.  (row 131)
- A creature finishes the turn it has begun.  A turn takes three ticks,
  and CE takes the next step only while the pose in play names a side.  A
  walk or a script goes on to its next pose in the middle of a turn, and
  most poses keep the facing: CE's creature then turns its head back and
  walks a cycle the wrong way, or stays in the front or back view, where
  its limbs do not move and its foot does not step, until a pose names a
  side again; at rest or asleep that can take minutes.  The turn now goes
  on under such a pose.  A creature loaded in the front or back view
  turns to the side of its target, east without one, unless one of its
  own poses asks for that view.  (row 132)
- The pose for reaching a thing 18 to 35 pixels ahead and 36 to 53 pixels
  above the foot (pose 6) is one character short in every shipped genome,
  so the digits after the gap sit one place early: CE's creature reaches
  with one foot on tiptoe, its other arm a step out of place, and the
  forearm of the reaching arm left as it was.  The pose is now played with
  the missing digit back, which puts every part between the reaching
  poses for lower and for higher things.  The genome, the pose table and
  saved worlds keep the shipped text, and a pose 6 that differs from it
  is played as it is.  (row 133)
- Eating no longer disappoints a norn.  Food, drink, herb and weed scripts
  start with `drop`, and CE gave a creature Disappointment for every empty
  `drop`.  The creature's own drop still disappoints.  In A/B tests with the
  same founders, starvation went down in every world.  (row 13)
- Lonely and crowded norns say "come Norn" and "run Norn", not "comeNorn"
  and "runNorn".  (row 14)
- `stm# tact` stimulates only the creatures the source touches, not every
  creature in the world.  (row 17)
- Two creatures are siblings only if they share a known parent.  (row 38)
- A command whose noun is "rest" is delivered when attention clears.
  (row 40)
- The status report names the room the creature is in where rooms are
  stacked.  (row 43)
- With LibreFixes row 88 on (it is off by default), a norn whose strongest
  drive is Anger, past its upper threshold, shows the head's angry face,
  which CE never shows.  The world saves the face as sad, so CE loads it
  unchanged.  (row 88)
- With LibreFixes row 93 on (it is off by default), a creature gets,
  pushes or eats only what it can reach.  It still walks under an object
  above it and reaches up, but gives up when the object is more than 18
  pixels above its stretched hands, as Creatures 2 does; CE let it take
  the object from any height.  The same goes for toys, other creatures
  and anything else it reaches for; a toy flying or bouncing high above it
  is out of reach until it comes down, and food held in the hand is taken
  out of it only when held low enough.  The reach is measured from the
  creature's own body, so a baby reaches less high than an adult: in the
  stock world only the hootch on top of the pianola is out of reach for
  babies and children.  Options > LibreFixes can make the margin none
  (strict) or 36 pixels (generous) instead.  (row 93)
- The shipped norns and grendels are joined where their pictures need it.
  In three of five pictures the game's joint tables (`Body Data/*.att`) do
  not fit, mostly by 1 or 2 pixels, in places by more than 20.  The male
  Banana Norn's head no longer sinks into its chest from youth on, the
  Purple Mountain Norns' trunks no longer stand too high on the legs seen
  from behind, where the grown male even fell apart, and 20 heads no longer
  hang by the mouth when they look up.  The walk changes with it: those that
  limped, such as the child Horse Norns and the grown Pixie female, now take
  two equal steps, and the children and the grown norns of all breeds get
  about equally far with each.
  The tables are corrected in memory when a body is built, at birth and at
  each new life stage; the files are not changed, and other breeds and
  edited tables or pictures are left as they are.  See
  [creature-joints.md](creature-joints.md).  (row 116)
- Three creatures show the picture that belongs to the view.  To the left
  the senile male Banana Norn looked up when it should look down, and down when
  it should look up; seen from behind the baby's left arm stuck out beside
  its shoulder, and the male grendel's right hand was turned back to front.
  (row 117)
- A creature's head stays in place when it blinks, sleeps or changes its
  face.  In 45 of the 52 shipped heads some of those pictures are cut
  differently from the others they share their joints with: the senile female
  Banana Norn's head jumped by up to 10 pixels at every blink.  (row 118)
- The child male Pixie Norn no longer has purple lines beside its hand and
  under its heel.  They were remains of the frame the pictures were cut out
  with; ten pictures of three norns had such marks.  Seven pictures of heads
  had single stray pixels beside them, and 22 pictures of limbs and a body had
  pink or green ones.  The grown Horse Norns no longer have white dots at the
  edge of the hair, nor the senile ones magenta ones, nor the child female Pixie
  Norn a magenta edge at the right shin and upper arm: 91 pictures kept some of
  the sheet they were drawn on there.  (row 120)
- A face that is wider than the head is drawn whole.  CE cut the ears of a
  sad Ron Norn off at the side, because it draws anew only the area of the
  norn's usual pictures.  The SDL view draws whole frames and never showed
  this; the GDI renderer did.  (row 121)
- Norns are drawn whole where their pictures are cut off.  113 pictures lack the
  last column or row of the drawing, so in some views the heads, bodies and
  limbs of the Ron Norns and the Forest Norns and a body and a foot of the
  Purple Mountain Norns ended in a straight line.  The missing pixels come from
  the picture of the same view to the other side or, for a head, the one with
  the eyes open or shut, and for 37 pictures of limbs from the same drawing of
  the other sex or of another age.  They are only drawn: the pictures' sizes,
  the creature's file and the saved world stay CE's.  (row 122)
- The eyes of the Santa Norn in breed slot 3 have no holes any more.  Two of the
  greens of the iris are missing from the pictures of its head, so the
  background showed through.  They come from the pictures that the head was made
  from, the grown male Horse Norn's.  (row 123)
- The grown female Purple Mountain Norn has no gap beside her right hand when
  she is seen from behind.  Her thigh is drawn narrower there than the male's,
  and with the joints of row 116 the background showed between it and the hand.
  It gets nine pixels of the male's outline.  Nothing proves that they were
  lost, so this is a choice.  (row 124)
- The left forearm of the child and the senile female Forest Norn has no bright
  blue patch when she is seen from behind.  No other picture of the breed has
  this blue.  Its six pixels take the colours of the grown female's arm.  This
  is a choice, too.  (row 125)
- When a norn blinks, sleeps or is dead, no pixels of the open eye are left on
  its eyelids.  34 pictures of heads with the eyes shut had some, most of them
  the Ron Norns'.  They take the lid's pixels out of another picture that shows
  them or, where none does, the ones beside them.  (row 126)
- With LibreFixes row 88 on (it is off by default), an angry senile female Ron
  Norn keeps her greyed ears when she blinks.  Her picture with the eyes shut is
  the child's, whose ears are bright orange.  All of it but the eyelids now
  comes from her own angry face with the eyes open.  (row 127)
- The blue eyes of the female Ron Norns have no green pixels any more.  Their
  heads are the males' in other colours, and in eight pictures ten pixels of the
  males' green eyes were left.  Eight take the colour of a pixel close by.  No
  picture shows what was meant there, so this is a choice.  The other two, at
  the edge of the eye, are gone, as in the child's pictures.  (row 128)
- A birth or a new life stage no longer hangs the game once about 223
  creatures fill every drawing plane: after 1000 draws the creature keeps
  the last plane drawn.  From LibreC2e, by Jeff Dehut.  (row 89)

### Creatures: speech and learning

- Every creature that hears speech hears all of it.  CE split the words in
  the shared buffer, so after the first listener "push food" became "push".
  (row 37)
- A double or trailing space in speech no longer makes an empty word that
  erases the attended object's name.  (row 39)
- Pressing Enter with nothing typed says nothing.  (row 32)
- What the player is typing to the creatures is kept when the learning
  computer is pushed.  CE emptied the typed text on every push, by a
  creature too, while the hand's bubble still showed it, so Enter said
  nothing or only what was typed after the push.  (row 96)
- A creature that says what it is doing ("push toy") is voiced once.  CE
  played every syllable of such a phrase twice at the same moment, so it
  was twice as loud as any other speech and its loud syllables clipped.
  The speech bubbles are as in CE.  (row 129)

### Scripts (CAOS)

- **The egg in the sky is gone.**  `new:` no longer ends a script's turn,
  so a laid egg is classified and moved off the world origin in the same
  turn that makes it.  Before that change, three others each closed one way
  an egg could be left there: an event for a paused script waits until the
  script has finished its turn; a script's owner dying or being removed
  lets the script finish its turn first; and a script saved mid-lay keeps
  that hold when loaded.  (row 18)
- A script that ends no longer costs the next script its turn.  (row 61)
- `enum .. kill targ .. next` visits every creature.  (row 53)
- An `enum` with no match skips its whole body, nested enums included.
  (row 54)
- `doif`, `enum` and `gsub` skip bracketed text when they scan, so text
  such as `[else]` or `[subr x]` no longer steers the script.  (rows 55, 56)
- `divv` and `modv` of -2147483648 by -1 no longer stop the game.  (row 60)
- `ltcy` and `rndv` no longer divide by zero over an empty or whole range.
  (rows 20, 58)
- `evnt` with no object, and a bad value used as an object, no longer crash
  the game.  (rows 19, 21)
- `bbd:` acts only on a learning computer; on another family-3 object it
  does nothing.  CE took any compound object for one and wrote into its
  memory.  (row 100)
- `say#` with an index of 80 or more says nothing.  CE read past the
  creature's learned words.  (row 101)
- `new: part` with no target, a part index of 10 or more, or a target that
  is not a compound object does nothing.  CE wrote the part where it
  pointed, and crashed or corrupted the target.  (row 102)
- `scor` with an index other than 0 to 4 gives 0.  CE read the memory
  around the score record.  (row 104)
- A command for one class of object does nothing on an object of another
  class that `setv clas` has put into that class's family.  CE used it as
  that class and wrote into, or past, its memory.  (row 106)
- A syntax error is written to the debug log and the script carries on.
  CE showed a modal "OK / Cancel" box from inside the running script, and
  Cancel on a script a kit had sent ended the game.  (row 65)
- A script goes on after `scrx`, so removing a COB takes out all of its
  scripts and objects.  CE stopped a kit's script at the first `scrx`.
  (row 112)
- `dde: died` also writes the time of death to `Funeral Kit Deaths` in the
  world folder, for the Funeral Kit.

### Objects, lifts and vehicles

- An object let go of above its floor falls to it instead of appearing
  there, and plays its landing sound when it lands.
- An object let go of in the upper half of a room lands on that room's
  floor, not the floor of the room above.  (row 27)
- With LibreFixes row 90 on (it is off by default), a creature the hand
  lets go of in the upper half of a room lands on that room's floor, not
  the floor of the room above.  Only a privileged hand picks up
  creatures.  (row 90)
- An object in a gap between rooms no longer falls out of the world (the
  Black Hole).  (row 22)
- A vehicle no longer drags objects that a script has moved away from it
  (the Flying Lemon).  (row 23)
- Norns no longer get stuck in a lift called to its own floor.  (row 24)
- A lift moving at a fractional speed stops at its floor.  (row 41)
- A lift answers calls from more than four buttons.  (row 45)
- A deleted call button or lift no longer leaves the other pointing at
  freed memory, and a ninth button or a button outside every room is
  ignored instead of corrupting the lift.  (rows 46, 47)
- A vehicle that keeps circling the world stays on it.  (row 52)
- `mvto`, `mvby` and `mcrt` move a vehicle for good; it no longer jumps
  back.  (row 57)
- A creature that leaves a teleporter is drawn on its own plane again, as
  after a lift or a boat, so toys and food no longer cover it.  A creature
  saved on a teleporter's plane gets its own back when the world loads.
  (row 105)
- A moving vehicle shows lowercase animation frames correctly.  (row 59)
- A tall object on a moving vehicle is drawn whole; its upper part no
  longer stays behind on the screen.  (row 110)
- A carried object's drawing plane no longer depends on memory addresses.
  (row 25)
- The spinning top is drawn with even pixels, at the same size.  Its
  pictures were enlarged by one and a half by repeating every second row and
  column; the shipped `stop.spr` is repaired in memory when it is read.  The
  file is not changed, and any other `stop.spr` is left as it is.  (row 107)

### The hand

- A click goes to the creature or object under the hand, not to a lift,
  incubator or pianola drawn over it.  (row 28)
- A click acts where it was made, even right after moving the mouse.
  (row 29)
- The hand is drawn over everything, including objects made after it.
- The hand lets go of an object that is killed or deleted while carried,
  instead of freezing.  (row 31)
- The hand keeps a creature it lifts off a vehicle at the moment the
  vehicle lets its passengers out, instead of freezing.  (row 109)
- The hand lets go of an object or creature that a script moves with
  `mcrt` while it is carried, instead of freezing.  What `mcrt` takes from
  the hand or off a vehicle is drawn on its own plane again.  (row 111)
- The game window no longer takes files dropped on it.  The original opened
  any dropped file as a world: anything else crashed it, and a world was
  saved over the one being played.  (row 115)
- A held object hangs in the hand's grip, centred between the fingers
  and the thumb, not off to one side; it drops where it is drawn.  From
  LibreC2e, by Jeff Dehut.  (row 91)
- A shift + right-click pickup applies to that one pickup only.

### Selection, camera and event bar

- Deleting a creature deselects it only if it was the selected creature,
  so the player's norn stays selected and its kits stay open.  (row 30)
- Clicking an object on the event bar scrolls to it even with Smooth
  Scrolling on.  (row 68)
- The status bar shows a change of the life force, the score or the world
  clock at the next world step.  CE updates the three every hundredth step.
- A middle-button drag of the view ends when the middle button is no
  longer held, even if its release went to another window (a menu opened
  from the keyboard during the drag); it no longer follows the mouse with
  no button held.  (row 94)
- While the world view is dragged with the middle button, a held object
  keeps the hand's grip: the original moves the hand alone at each drag
  step, so it jumps down over the object and back up at the next tick.
  (row 95)
- Save, Save As and a speed change no longer restart a paused world.
  (row 33)

### Sound

- The sound cache is large enough for the world's sounds; CE dropped
  sounds without an error.  (row 36)
- Looping sounds come back after Mute is turned off and after the game
  window gets focus again.  (row 62)
- A female norn says "boh" where a male does.  The game's female "boh"
  file is a copy of the female "beh", so females began "come", "cold" and
  many other words with another syllable than males.  The missing syllable
  is made in memory from the male one, half an octave higher like every
  other female syllable.  No file is changed, and a `boh1.wav` that is not
  that copy is played as it is.  (row 130)

### World data

- Ocean Dome Sound is hidden from creatures when a world loads, so hungry
  norns no longer go into the dome looking for a vendor (issue #10).  The
  world file is only changed when it is next saved.  (row 26)
- Two creature scripts in the stock world are corrected when a world loads,
  if they are still the shipped text: Retreat now plays its plain retreat
  animation, and Say Need gives sleepiness the tired pose.  (rows 69, 70)
- Norns can play the drum: it no longer loads stuck in the active state,
  and playing it clears that state again.  (row 71)
- A spinning top picked up while it spins can be played with again: the
  pick-up script now clears the active state of the spin it stops, if it is
  still the shipped text.  (row 108)
- The island boat runs on a working timer, as the rafts and the cart do:
  the timer docks it at each end and sends it back.  (row 72)
- With LibreFixes row 92 on (it is off by default), the shower can cool a
  creature: its touch stimulus gives Hotness Decrease in place of Hotness
  Increase, if the script is still the shipped text.  It takes effect when
  a world loads, and a world saved with the row on keeps the changed
  script after the row is switched off.  See [shower.md](shower.md).
  (row 92)
- A lemon let go of lands just below the carrot's plane, so a lemon
  dropped in front of a plant, a mushroom or the scenery under the
  distillery stays in sight instead of landing behind it, while the
  carrots still draw in front of it.  A lemon on the tree draws as
  before: it keeps plane 0 until it is first dropped, and the timer that
  puts a bitten lemon back on the tree puts it back on plane 0.  It
  takes effect when a world loads, for every lemon whose drop would put
  it back on plane 0; a world saved with the row on keeps the new plane
  after the row is switched off.  (row 97)
- With LibreFixes row 98 on (it is off by default), a laid egg gets its
  timer in the same turn that places it: the Lay Egg script starts the
  timer before its `mvto` and sets the egg's pose after it, if the script
  is still the shipped text.  An egg the stock script left without a
  timer (pose 0, never picked up, no timer, no script running) gets the
  script's 900 ticks when a world loads, and grows and hatches as usual.
  With row 18 on, the shipped script still ended a turn at the `pose 0`
  after `new: simp`, with the egg unclassified at the world origin; with
  row 98 also on, the egg is made, timed and placed in one turn.
  (row 98)

### Files and windows

- **File > Export Held Egg... and Import Egg...** move an egg between worlds
  as a file.
- Exporting a creature deletes it only after the file is written, so a
  full disk no longer loses the norn.  (row 48)
- A failed save is reported with its reason, in a window whose text can be
  copied.  World.sfc is left as it was.
- One copy of the game per world: a world already open in another copy is
  refused with the reason, instead of the two saving over each other.
- A maximised window is restored maximised.
- The game no longer keeps a processor core busy while it waits for the
  world's next step, the mouse or a key, nor while the world is paused.
  (row 114)
- Above 100% display scaling, the toolbar's pictures and buttons are
  enlarged by the whole multiple nearest the display scale (doubled from
  150%, tripled from 250%), with every pixel kept sharp, and the speech
  box (the combo where words are typed for the hand to say), its arrow and
  its text grow with them.  CE left the toolbar at its 96 DPI size
  while the menus and status bar grew.  View > Toolbar size (automatic,
  normal, double) chooses the size instead.
- A toolbar at twice its size shows more detailed icons, 32 pixels wide and
  high.  Six kits have one from 1996 in their program (Owner's, Science,
  Breeder's, Observation, Score and Funeral); the other buttons have new
  drawings of what their picture shows.  On a disabled button they keep
  their light and dark, in shades of grey.  View > Toolbar size > Detailed
  icons turns them off, and the enlarged pictures come back.
- In a window too narrow for the toolbar, the speech box gets shorter and
  the buttons move closer together; CE cut the last buttons off, as a still
  narrower window does here.  With the ten standard kits the bar fits from
  486 pixels inside the window's frame instead of 636, and at double size
  from 888 instead of 1260.
- The speech box takes all of the 24 characters that the hand can say: a
  text wider than the box scrolls in it.  CE took only what fitted.

### Kit protocol (in the game)

- A brain report measures what the kit asks for over SFC.OLE too.  CE
  always sent firing strength.  (row 35)
- A brain report is not limited by the kit's buffer.  CE wrote past it
  with more than about 1,365 active neurons.  (row 63)
- A slow kit command no longer reads freed memory.  (row 34)
- Under Wine, the Injector waits as long as the question about replacing a
  script is open.  CE gave up after 30 s and left the COB half installed.
  (row 113)
- Under Wine, a kit that crashes or is killed has its slot closed, and the
  game no longer waits on it.  (row 64)
- A snapshot (`dde: pict`, the Owner's Kit photograph) copies the right
  rows.  (row 66)
- `dde: cell` with a lobe, neuron or rule that does not exist answers
  nothing.  CE crashed on a lobe past the ninth and summed other memory
  for the rest.  (row 103)
- Kit toolbar buttons show the kit's name as their tooltip.  (row 67)
- The Tools menu lists each kit once, also after a kit has registered
  itself while the game runs.  (row 119)
- The toolbar and the Tools menu show the kits in the order of the 1996
  kits, with the Biochemistry Kit after the Observation Kit.  CE showed them
  in slot order, which put it second.  A slot without a kit leaves no gap
  between the buttons.  Each kit keeps its slot and command, and other kits
  follow in slot order.
- A kit that cannot be started is reported with its ProgID and the COM
  error code when Windows has no text for the error.  CE said only "No
  error message is available".
- New DDE queries (LibreCreatures only; CE ignores them): `dde: dcap`
  (which additions the game has), `dde: dend` (a neuron's dendrites) and
  `dde: ecol` (rooms and creatures, for the Ecology Kit).

## The kits

All ten 1996 kits are rebuilt, under the original file names, ProgIDs and
Tools slots.  Each kit's `ORIGINAL.md` lists the 1996 kit's defects; 62
are fixed.

### All kits

- Most kit windows can be resized, and an Options menu holds Always on
  top, Mute sounds and Skin.  (The 1996 kits had Always on top only in the
  registry.)
- **Classic skin:** with the player's own 1996 kit renamed to `<kit>.old`
  beside the new one, a kit shows the 1996 pictures and layouts.  None of
  the 1996 art is copied into LibreCreatures.
- The modern look has no cover pages and no continuous sound.
- A kit that crashes shows a report and saves it, with a minidump, in
  `%LOCALAPPDATA%\LibreCreatures\Crash Reports`.
- Kits always run DPI-unaware, GDI-scaled where Windows offers it, as
  the 1996 kits did.  Above 100% display scaling Windows enlarges each page
  as a whole, so the pictures stay on their printed spots; DPI-aware, the
  controls grew and the pictures did not.  Under Wine before 10.0, which
  draws DPI-unaware windows unscaled while scaling the mouse, the kits
  leave their DPI awareness as it was; Wine 10.0 and later scale them
  like Windows.  A kit whose window size was saved while it ran DPI-aware
  (for example under the GOG install's compatibility setting) opens
  larger once; resizing it saves the new size.
- Settings and files are saved as they change, not only when the kit
  closes.  Under Wine the game ends a kit's process when it closes it, so
  the 1996 kits lost them there.

### Each kit

- **Hatchery:** refills the nest when it is empty instead of asking for an
  Egg Disk, and stays open after an egg.  New options: Scramble Eggs (each
  egg crosses a random pair) and Make My Creatures Colourful.  The Designer
  shows each parent's face, drawn from its own genes, and offers every
  mum1-mum9 and dad1-dad9 in the Genetics folder (the 1996 kit only used
  the six stock pairs); Scramble Eggs picks from them too.
- **Owner's Kit:** the register and albums are saved as they change; the
  tabs fit; errors name the file.  (9 fixes)
- **Health Kit and Breeder's Kit:** shop stock is saved at once; "no
  subject" no longer loops.  (3 fixes each)  Options > Refill Dispensary
  puts every item back to 12, the stock the game ships.
- **Science Kit:** the genome's species and the brain scanner's measure are
  right, and dendrite ranges and totals are read as the game reads them.
  (5 fixes)  The modern look's Injections page has the 1996 syringe and
  its injection, and shows the medicine's level now and after the dose.
- **Biochemistry Kit:** a 33rd graph channel no longer writes past the
  32, and the history keeps recording after 2048 samples.  (2 fixes)  The
  modern look's Injections page has the 1996 syringe and its injection,
  and shows the chemical's level now and after the dose.
- **Object Injector:** a failed inject does not use up the COB, a COB with
  none left cannot be injected, and long scripts are sent whole.  (3 fixes)
- **Observation Kit:** lists every creature (CE stopped at 13), sorts by
  any column, and raises alerts without blocking.  A double-click on a
  creature selects it, turns Track Creature on and runs "Which is my
  creature?".  (17 fixes)
- **Funeral Kit:** each grave is dated when the creature died, Make
  Headstone works, the life span keeps the birth year, and its files survive
  the kit being closed by the game.  (6 fixes)  In the modern look the
  Graveyard tab puts the headstone in the middle with a note on how stones
  are made, and the Deaths tab says what it shows until a creature dies.
- **Score Kit:** larger counters, more icons, labels that fit, settings
  kept.  (12 fixes)
- **Ecology Kit (new, Tools slot 10):** a map of the world, with rooms
  coloured by temperature, crowding, food, toys or disease, every creature
  and every egg.  A click on a creature selects it and tracks it.  Its
  toolbar button shows a flower.

## neorender build only

- **Art tiers:** galleries draw from `.spr`, `.s32` or `@2x.s32` files.
  Game logic always uses the `.spr` frame sizes; a tier only changes what is
  drawn.  Art that ships only as `.s32` works, and the kits read it too.
  Creature body parts can have tiers too (`a006@2x.s32`); they are
  recoloured by each creature's pigment genes, as the 1x art is.
- **SDL3 drawing** in the world view and the creature's view.  The
  `Renderer` setting (or `C1_RENDERER=gdi`) goes back to the 8-bit GDI
  drawing.
- **View menu:** Zoom (1x, 2x, scale world height to window), Maximum
  detail (SPR, S32, @2x S32) and Creature's view size (automatic, normal,
  double; automatic is the whole multiple nearest the display scale, as
  the toolbar's is).
- **Smooth motion:** the world is drawn every frame and the hand moves
  with the mouse; the world tick stays at 90 ms and is drawn one tick
  behind.  The camera's moves are eased on real time.
- **View > Keep display awake** (off by default): the display stays on and
  the screen saver does not start while the game is open.
- **World speed:** 1x, 2x, 5x and 10x.  The world clock, ages and timers
  run that much faster.
- **Developer view > Show rooms:** room outlines, with room numbers on
  hover.
- Speech and blackboard text is drawn over S32 art instead of forcing 1x.

## New settings

In `HKCU\Software\Gameware Development\Creatures 1\1.0`.  CE ignores them.

| Value | Build | Meaning |
| --- | --- | --- |
| `Maximised` | both | The game window was maximised when it closed. |
| `ExtendedBrainGrid` | both | 1: lobes may use the 208 x 208 grid.  Off by default. |
| `ToolbarSize` | both | View > Toolbar size: 0 automatic, 1 normal, 2 double. |
| `DetailedToolbar` | both | View > Toolbar size > Detailed icons: 1 on (the default), 0 off. |
| `Zoom` | neorender | View > Zoom. |
| `EyeViewZoom` | neorender | View > Creature's view size: 0 automatic, 1 normal, 2 double. |
| `MaxImageDetail` | neorender | View > Maximum detail. |
| `SmoothMotion` | neorender | View > Smooth motion. |
| `WorldSpeed` | neorender | View > World speed. |
| `ShowRooms` | neorender | View > Developer view > Show rooms. |
| `KeepDisplayAwake` | neorender | View > Keep display awake. |
| `Renderer` | neorender | `gdi` for the 8-bit GDI drawing. |

## For developers

Off unless set; none changes the game's behaviour.

| Environment variable | Build | Effect |
| --- | --- | --- |
| `C1_LAB_TRACE`, `C1_LAB_TRACE_CATEGORIES` | both | An event trace for the c1-lab harness: kits, kit pipe, selection, camera, scripts, sound, lifecycle, attention, rides, actions, goals, touch, lifts, sprites, dendrites, timing, parts. |
| `C1_BRAIN_RECORD`, `C1_BRAIN_RECORD_MONIKERS` | both | Records creatures' brains (every neuron and dendrite, with each frame's action and attention) to compressed files in a folder, for study with `scripts/brain_record.py`. |
| `C1_TRACE_TICK` | both | World tick timing to `Creatures.tick.log`. |
| `C1_TRACE_CREATURE` | both | Per-creature placement and movement probes. |
| `C1_KIT_TRAFFIC_LOG`, `C1_SOUND_LOG` | both | Kit traffic and sound manager logs. |
| `C1_FRAME_DUMP_DIR` | neorender | `sys: cmnd 32940` dumps the rendered view; 32941 reports drawing tiers. |
| `C1_HEADLESS_*` | both | Options of the `C1_WORLD_ROUNDTRIP` world test hook for long unattended runs (seed, sweep, snapshots, event log, digests, script, fixed hand and viewport, pinned neuron addresses); read only by that hook, except `C1_HEADLESS_PIN` (fixed neuron addresses, idle measure 0) and `C1_HEADLESS_SCRIPT` (the Duplicate Script question is answered Yes), which act wherever they are set. See [`tests/equivalence/README.md`](../tests/equivalence/README.md). |
