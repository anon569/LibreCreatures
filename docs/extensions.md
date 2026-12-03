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

- **In the game:** Options > LibreExtensions lists every row with a
  checkbox and every setting with its values, while the game runs.  OK
  applies the changes at once and saves them to `libreextensions.ini`;
  Cancel changes nothing; "Reset to recommended" puts back the defaults
  below.
- **In the ini:** `libreextensions.ini` beside `Creatures.exe` holds one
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
| 1 | Speech: the urge to speak | Creatures | on | 2026-12 |
| 2 | Speech: sentences from the creature's state | Creatures | on | 2026-12 |
| 3 | Speech: answers to the player | Creatures | on | 2026-12 |
| 4 | Speech: words addressed to another creature | Creatures | on | 2026-12 |
| 5 | Speech: conversations between creatures | Creatures | on | 2026-12 |
| 6 | Speech: requests to other creatures | Creatures | on | 2026-12 |
| 7 | Speech: praise shapes pronunciation | Creatures | on | 2026-12 |
| 8 | Speech: parents teach their young | Creatures | on | 2026-12 |
| 9 | Speech: creatures learn each other's names | Creatures | on | 2026-12 |
| 10 | Speech: inherited talkativeness | Creatures | on | 2026-12 |
| 11 | Speech: a second page of words on the learning computer | Creatures | on | 2026-12 |
| 12 | Speech: memories told later | Creatures | off | 2026-12 |
| 13 | Speech: sleep talk in a thought bubble | Creatures | on | 2026-12 |
| 14 | Speech: bubbles stay up long enough to read, and clear of each other | Creatures | on | 2026-12 |

Settings (`[Settings]` in `libreextensions.ini`):

| Setting | Row | Values | Default |
| --- | --- | --- | --- |
| `SpeechTalkativeness` | 1 | 0 quiet, 1 normal, 2 chatty (each creature varies around it with row 10) | 1 |

### Row 1: the urge to speak

Besides the native occasions, a creature now also speaks when something
matters to it.  Every action-selection update (every fourth tick, while it
is awake and not dreaming) it builds an urge from:

- drives above the "pressing" level (0x40), more the stronger they are;
- a drive rising fast, pain most of all (a sudden blow makes it cry out at
  once);
- a rise in its reward or punishment input;
- a creature or the hand it newly attends to, and hearing its own name.

The urge decays a little every update.  Alone with no one in speech range
(and not lonely), it builds at half the rate.  When the urge passes the
threshold of the talkativeness setting, the creature says the best sentence
row 2 can plan for the moment, then pauses (40 updates at normal, 80 quiet,
20 chatty).  It does not repeat the same sentence within 150 updates unless
the matter has become clearly more pressing.  A content creature (no drive
above 0x40, nothing new happening) stays quiet.  Speaking on a native
occasion counts too: the urge starts over and waits the same pause.

The native 1-in-6 roll when the action changes is unchanged and draws the
same `rand()` values; the urge only adds sentences on top of it, so a
creature speaks at least as often as before.  The urge draws no `rand()`.
Asleep or dead, the urge is zero.

Its sentences teach listeners (event 7) only the words the speaker knows
for sure (reinforcement 0xa0 or more), so it does not spread words it has
half learned.

### Row 2: sentences from the creature's state

The native phrase sites (the spontaneous roll, `sayn`, "what") say a
sentence planned from the creature's snapshot instead of the fixed phrase.
Every word the native phrase would have said is kept, in the native order
(one exception below: on `sayn` a hungry creature may name the food it has
learned instead of the generic "food"); the plan only adds words, and only
words the creature knows (reinforcement 0x50 or more).  When the sentence is too long for the speech bubble
(24 characters), added words go first, native ones last.

- **Need** (the drive phrase): the native words, with the feeling word for
  the drive ("Fred hungry food"), repeated when the drive is urgent
  (0xa0 or more: "Fred angry angry").  A lonely or crowded creature says
  "come Norn"/"run Norn" with its feeling; a frightened one names what it
  attends to if that is a creature.  On `sayn`, the brain's own "express
  need" action, it names the kind of object that has relieved the drive
  before, from its goal-direction weights: added after the feeling, or in
  place of the generic "food" when hungry ("Fred hungry herb").
- **Intent** (the action phrase): the name, the verb and the attended
  object, from the native tables ("Fred look Norn").
- **Reaction** (only from the urge): "pain" or "no" after a sudden pain,
  "no" after a punishment, "yes" after a reward.

Teaching keeps the native rules at native occasions: the action phrase
teaches every word it says, as before.  The drive phrase taught nothing
natively; the planned one teaches the words the speaker knows for sure.
The action phrase site still draws the `rand()` values the native phrase
draws, so the world's random sequence stays the native one.  The planned
action phrase is said once (native says it twice: once with the voice and
once more as a plain bubble).

The `speech` trace marks the extension's lines with `frame=` (`need`, `address`,
`intent`, `reaction`, `content`), `drive=`, `object=` (attention category of
a named object), `experience=1` when that object came from the
goal-direction weights, `score=` and `taught=` (the word slots taught, hex).
Comparing `why=urge` lines with `why=spontaneous` lines from the same run
shows how much the urge adds.

### Row 3: answers to the player

When the hand says something to a creature, the creature answers, so a
player can see what it made of the words.  Native handling comes first and
is unchanged: the words are matched, unknown ones learnt, "yes" and "no"
reward and punish, "what" and "look" work as before, and the brain gets the
same goal direction.  The answer follows, and only when the creature said
nothing while hearing (native echoes a word it has just learnt and answers
"what" itself), so it never speaks twice.  Asleep or dead, it does not
answer.

- **A question.** One closing `?` is dropped from a heard word before it is
  matched, so "hungry?" is heard as "hungry" (natively it was an unknown
  word, and was learnt as the name of what the creature attended to).
- **A feeling** ("hungry", "Fred scared?"): "yes hungry" when that drive is
  pressing (0x40 or more), the feeling repeated when urgent ("yes hungry
  hungry"), "no" when it is not, and "what" when the creature hardly knows
  the feeling word (reinforcement below 0x50).  A player can tell whether
  the word has been taught and how the creature feels.
- **A command** ("push toy", "Fred come hand"): "what" when it understood
  none of the command words (unknown, or hardly known), the words it did
  understand followed by "what" when it understood part ("push what").
  When it understood all of it, it says nothing: what its brain does with
  the command shows that.
- **Only its name:** "yes".
- "yes", "no", "what" and "why" get no answer: they are rewards and
  punishments, native's own "what" answer, and the Say Need script.

Answers draw no random numbers and teach listeners only the words the
speaker knows for sure.  The trace marks them `why=answer` and `frame=answer`.

### Row 4: words addressed to another creature

A sentence that names another creature in the world (the name the player
gave it) and does not name this creature is meant for the other one.  A
creature in earshot hears someone speak (the native hearing stimulus: 10
from the hand, 11 from a creature) but neither obeys it nor learns a word
from it.  Natively it took the other creature's name as an unknown word and
learnt it as the name of whatever it attended to, wearing down a word it
had been taught ("Bob" in place of "Norn").

A sentence that names both creatures is heard by both.  Inside a sentence
for this creature, another creature's name is skipped rather than learnt:
"Fred come Bob" is heard by Fred as "come".  Names are compared as native
compares words (without regard to case).

### Row 5: conversations between creatures

Creatures in earshot of each other (the native speech range) take turns,
ask each other what they are doing, and help each other say words well.
It works on top of rows 1 and 2: the urge decides when a creature speaks.

Everything a creature says through the speech rows goes on a board of the
running world: who said it, where, when, and each word with the speaker's
reinforcement and recognized text.  The board is kept in memory only, for
about 9 seconds of world time (96 ticks); it is never saved, and loading a
world empties it.

- **One speaker at a time.** When the urge would speak while another
  creature in earshot has spoken in the last 24 ticks (about 2 seconds),
  it waits (the urge halves, as when it has nothing worth saying).  Native
  occasions are not held back.
- **"what".** When the urge fires while the creature attends an awake
  creature in earshot, and nothing more pressing is on its mind (it would
  say nothing, or that it is content, bored or lonely), it asks that
  creature "what".  It does not ask the same creature again for 150
  updates (about 54 seconds).
- **The answer.** The creature asked answers once, between 8 and 48 ticks
  later, with what it is doing (row 2's action sentence: "Bob push toy"),
  or with how it is when its action has no word.  It answers even if it
  spoke a moment ago, as a creature always answers the hand's "what".
- **Corrections.** When a creature hears another one babble a word (the
  speaker's reinforcement below 0x50) that it knows for sure itself
  (0xa0 or more) as the very same word, it says that word clearly.  Saying
  it teaches the word (event 7), so the speaker's reinforcement of it rises
  and its pronunciation improves, as when the hand repeats a word.  A
  creature corrects only when it is not pausing after its own speech, a
  word whose meaning differs is never "corrected", and the creature's own
  name is never corrected.
- **No chains.** A sentence gets at most one reply (an answer or a
  correction), and nothing replies to a reply.  Asking, answering and
  correcting all spend the urge, as any sentence of the urge does, so
  conversations do not add chatter.  Creatures say nothing about each
  other.

Replies teach listeners only the words the speaker knows for sure.  The
`speech` trace marks them `why=conversation`, with `frame=question`,
`frame=correction`, or the frame of the answer.

### Row 6: requests to other creatures

A sentence that addresses others with a verb and an object (row 2's
address frame: a lonely creature's "come Norn", a crowded one's "run
Norn") is a request.  A creature in earshot that knows the verb (and the
object, if it is to hear it) as the same words, at reinforcement 0x50 or
more, hears the request in its own words through the native word handler,
as it hears words from a creature (native event 6): the hearing stimulus,
and the verb and object steering its decision as words from the hand do.
Words it does not know are left out rather than learnt, and "yes" and "no"
never pass (they would reward or punish the listener).  Each listener
hears a request once, and following one never makes a request of its own.

This changes how creatures behave.  It was off by default until lab runs
(tended and hands-off worlds, compared with the row off) showed no change
in survival or breeding beyond the run-to-run spread; it is now on.  An
existing `libreextensions.ini` keeps its own `Row6` value.  It works on
top of rows 1 and 2.

### Row 7: praise shapes pronunciation

A creature learns to say its words better when it is rewarded for saying
them.  After each sentence of the speech rows, a window of 10 updates
(about 3.5 seconds) stays open.  If the decision lobe's reward input rises
in it (by 0x18 or more, to at least 0x30, the rise row 2 reacts to with
"yes"), each word of the sentence gains 0x18 reinforcement, by the native
rules of hearing a word: from 0x50 the creature pronounces it, from 0xa0
it says it exactly as it was taught.  A pat on a creature that just
babbled a word is a new, visible way to teach.  The window starts one
update after the sentence, so the reward a creature is reacting to does
not count; a reward from something else in the window (eating) counts, as
the native brain also shares reward among what it just did.

Punishment in the window never weakens a word: the urge only pauses twice
as long.  Reward and punishment are the inputs the genome's own rules name
(row 2, `speech/reinforcement_signal.hpp`); when a genome does not say,
nothing changes.  It works on top of rows 1 and 2.

### Row 8: parents teach their young

A creature hears its words from its mother or father in larger steps: the
same word gains 0x5a (native 0x3c, as from anyone), a different word
wears the old one down by 0x44 (native 0x2d).  A parent is the creature
whose moniker is the hearer's mother's or father's (an unknown parent
counts for no one).  So words the player taught pass from one generation
to the next through ordinary speech, with no new genes, and the learning
computer is needed less often.  Words from anyone else, the hand and the
learning computer are learnt as before, and an untaught creature's babble
follows the native rules.

### Row 9: creatures learn each other's names

A creature that opens a sentence with its own name, said exactly (0xa0 or
more, the native point from which a word is said as taught), tells every
creature in earshot what it is called.  Each listener keeps that name for
that creature's moniker and learns it by the native rules of a heard word:
the same name again adds 0x3c, a different one takes 0x2d away and
replaces the old one when nothing is left; the first hearing starts at
0x3c.  A name is used once it reaches 0x50, so after it was heard twice.
A creature keeps up to 32 names; a new one pushes out the weakest.

On the extension's own occasions (the urge and conversations), a creature
calls the creature it attends to by name when it knows it, in place of
its kind's word: "Bob what" instead of "what" (row 5), "Fred scared run
Bob" instead of "... Norn".  A lonely or crowded creature still calls its
kind ("come Norn"): that call is for anyone.  The native phrase sites keep
their native words.  A name said this way teaches nothing (the slot's own
word was not said), and a request (row 6) that names a creature is for
that creature alone.  The 80 native words never change; the names are kept
in the speech store (below).  Row 9 reads the board of row 5, so with row
9 on, sentences go on the board even when row 5 is off.

### Row 10: inherited talkativeness

Each creature speaks a little more or less readily than the world's
`SpeechTalkativeness` setting: a trait from -30 to +30 percent that scales
the urge's threshold and its pause (+20 speaks at 80% of both, -20 at
120%).  A creature with known parents gets the mean of theirs, nudged by 2
or 5 either way six times in sixteen; one without (the starting eggs, a
creature from another world) gets a value from -10 to +10.  Both chances
come from a hash of the moniker, never from `rand()`, so the same egg
always hatches the same creature and the native simulation is untouched.
A child's trait is settled at conception, from both parents as they are
then, and kept in the speech store; any other creature's is worked out the
first time it speaks.  A dead creature's trait is kept too, so its
descendants inherit it.
With row 10 off, every creature uses the setting as it is.

### Row 11: a second page of words on the learning computer

The learning computer teaches fourteen native words (sleep .. right).  A
"1|2" key on the stone under its lamps turns it to a second page of
fourteen more: want, more, very, like, hate, happy, help, hello, thanks,
buddy, who, where, play and baby.  The lit number shows the page.  A turn
gives the computer's own short feedback: its click, and the sparkle on its
screen before the word, as when a word is chosen.  While the computer
is still showing a word (after an arrow, a click on its screen or a
creature), the sparkle plays too and that word then comes back from the
new page, animated or held as it was.  Each word has a picture
of four frames in the style of the native ones, drawn over poses of the
computer's own sprite file (`comp.spr`), which is read from the game's
files at run time; the repository holds only what is drawn over it
([`brain/word_page_pictures.cpp`](../src/c1/brain/word_page_pictures.cpp)).
The player can type over a page-2 word as over a native one.

The words go into records of their own after the native 80 (0x50..0x5d),
taught, praised (row 7), passed on by parents (row 8) and corrected (row
5) as the native words are.  As in the later Creatures games, a creature
knows every new word from birth as a babbled sound: a word of the native
vocabulary banks for its sex and the word's class, at a newborn's
strength, chosen from its moniker, so each creature has its own and the
same each time.  Teaching clears the pronunciation as for native words.

Sentences use the words when the creature has them:

| Word | Used |
| --- | --- |
| very | before an urgent feeling, in place of saying it twice ("Fred very hungry food", not "Fred hungry hungry food") |
| want | before what would help the strongest drive ("want food") |
| help | with fear and urgent pain |
| play | bored with a toy at hand: "want play" |
| like, hate | in place of "yes" and "no" once the creature says them right (never beside them): rewarded by something that did not help a drive, "like ball"; punished beside something, "hate hand" |
| more | after a reward from something that helped the drive before: "yes more food" |
| thanks | after a reward when it attends the hand or another creature |
| happy | after a reward with nothing pressing: "yes Fred happy" |
| hello | the first time in a while it attends a creature or the hand: "hello Norn" |
| buddy, baby | after "hello" for the creature it has talked with most, or its own child |
| who | asked of a creature whose name it does not know; the other answers with its name (row 9 learns it) |
| where | asked when hungry: "where food"; the other answers only when it is looking at food itself, with the way to that food from the one who asked ("food left"); otherwise it says nothing |

The world file holds the first page only, whichever page is shown, so it
loads in the original game and in stock LibreCreatures unchanged.  The
page shown, the words typed over the page's own, and each creature's
records of the new words are kept in the speech store.  "like" and "hate"
were first "good" and "bad", which read too much like "yes" and "no"; a
store that names them so still loads, and words taught as "good" and "bad"
are said as "like" and "hate".
With row 11 off, the computer has one page, no key, and sentences are as
before.

### Row 12: memories told later

A creature remembers what strongly happened to it, and now and then tells
it ([`speech/memories.hpp`](../src/c1/creatures/speech/memories.hpp)).
Off by default until it has been tried in play.

| Remembered | When | Told as |
| --- | --- | --- |
| hurt | pain rises suddenly (as for the "pain" reaction, row 2) while it attends something | "Fred pain Bob" |
| praised | the reward signal rises while it attends something | "Fred yes ball" ("Fred like ball" with row 11) |
| scolded | the punishment signal rises while it attends something | "Fred no hand" ("Fred hate hand" with row 11) |
| frightened | fear rises suddenly while it attends a creature | "Fred scared Bob" |
| learned | a word reaches the strength at which it is said exactly (0xa0) | "Fred ball yes" (not for "like" and "hate") |
| baby | it first attends its own child while the child is a baby | "Fred baby Bob" (only with row 11) |

A creature is named by the name the teller knows for it (row 9), or by
its kind's word.  The memory's strength is the size of the signal (0x80
for a word, 0xc0 for a child).  A creature keeps at most 8; a new one
takes the place of the faintest when it is stronger, and the same event
again refreshes the old memory.  Every 200 updates (about 70 s at 1x)
each memory loses a point of strength, so a strong one lasts a few hours
of play.

It tells one only when it is calm (awake, no drive at 0x40 or more),
someone can hear it (another creature in earshot, or the hand it attends
to), nobody near is speaking (row 5), and at least ten times the urge's
pause has passed since the last one (two to three minutes at normal
talkativeness), never in the first such pause after a world is loaded.
It tells the strongest; each telling wears it down by 0x20, and none is
told more than twice.  Told sentences teach only words the creature knows
for sure, as the urge's sentences do.  The lab trace marks them
`why=recall`.

Memories are kept in the speech store, so they survive saving and go with
an exported creature (except those about the creature itself under its new
moniker).  They are forgotten when the creature dies.
With row 12 off nothing is remembered or told; memories already in the
file are kept as they are.

### Row 13: sleep talk in a thought bubble

A sleeping creature now and then thinks a word or two about its day
([`speech/sleep_talk.hpp`](../src/c1/creatures/speech/sleep_talk.hpp)).
The words appear in the cloud-shaped bubble the hand types into
(`syst.spr` images 11 and 12, placement mode 1), over the creature where
a speech bubble would be.  Nothing is heard: no voice, no speech event,
nothing on the conversation board, nothing taught, and the urge (row 1)
does not count it as speech.  Sleep and dreaming run exactly as natively.

| Thought of | From | Example |
| --- | --- | --- |
| an instinct it is dreaming | the instinct's action, and "yes" or "no" when its dream chemical feeds the decision lobe's reward or punishment input (read from the creature's own receptors); a drive it reads when the action has no word | "push yes", "bored no" |
| a moment of its day | the strongest feeling that rose while it attended something: a drive at 0x60 or more that rose by 0x20 or more since it began to attend the thing (not tired or sleepy, and not the drives without a real word), or a reward ("happy", a row 11 word); a feeling it already had is not about what it looked at | "food hungry", "Bob scared", "toy happy" |
| a memory (row 12) | the memory's subject and what happened | "Bob pain", "toy yes" |

While awake, a creature keeps the 4 strongest moments since it last
woke (a moment is what it attended to, the creature by moniker, and the
feeling); they are not saved, and waking forgets them.  Asleep, the first
thought comes one and a half urge pauses after it fell asleep (about
20 s at normal talkativeness), the next six and a half pauses later, a
quarter either way (about 90 s); at most two in one sleep.  Each thinks
of the strongest moment or memory left; a moment is used up by it, and a
memory is thought of once a sleep without wearing it down for telling.
Creature updates stop while a creature dreams its instincts, so an
instinct is thought of from the dreaming phase, after the first step that
gives its chemical, once a sleep.  A newborn dreams its first instincts
awake, and thinks nothing of them.  Words are the creature's own, babbled
until learned, and creatures by the name it knows (row 9).  The lab trace
marks the thoughts `why=dream`.

### Row 14: bubbles stay up long enough to read, and clear of each other

Natively a creature's spoken bubble lives as long as its voice plus 5
ticks (`SpeakTextWithVoice` @0040b560), and the voice is only measured
while creature voices play: with Options > Mute Creature Voices every
such bubble is gone after 5 ticks (0.45 s), and even with voices on a
short word is gone in about a second.  `Speak` gives a fixed 20 ticks.
With row 14 a creature's speech or thought bubble stays up at least
its reading time: 20 ticks (1.8 s) plus 2 ticks a character, at most
70 ticks (6.3 s); a bubble whose own time is longer keeps it
([`creatures/speech/bubble_time.hpp`](../src/c1/creatures/speech/bubble_time.hpp)).
Bubbles that stay up longer meet more often, so row 14 also places
them.  A creature's new bubble ends its own older one (which would
otherwise come back with stale words when the new one ends first).  And
where a bubble would cover another creature's bubble that is up, as a
reply does when two creatures stand close, it goes to the creature's
other side, if that side is free and inside the view; otherwise it stays
on the native side, toward the middle of the view.  Only the bubbles
change: the voice, and when the words are heard by other creatures, stay
as they were.  Bubbles that are not a creature's (the learning
computer's word) are unchanged.

## Speech store

Rows 9 to 12 keep what they learn about each creature, by moniker, in
`speech::SpeechStore` ([`speech_store.hpp`](../src/c1/creatures/speech/speech_store.hpp)),
which is written to its own file and never to the world file:

| When | What happens |
| --- | --- |
| A world is opened | `<world>.lcx` beside it (`World.sfc` → `World.lcx`) is read if it is there. Missing or unreadable: the store starts empty. |
| A world is saved (Save, Save As, autosave) | The file is written beside the world, through `<file>.tmp`, so a save that stops halfway leaves the old file. Nothing is written while rows 9 to 12 are all off. |
| A new world | The store starts empty. |
| A creature is exported | `<name>.exp.lcx` beside the export holds that creature's record, and the talkativeness of the child it carries, if it is pregnant. |
| A creature is imported | The `.exp.lcx` beside it is read into the creature's record (and its child's), under the monikers they have after the import, and is deleted with the `.exp`. |
| A creature dies | Its names, words and memories are no longer written; its talkativeness is, for its descendants. Records of creatures not in the world (dead, exported, not hatched yet) are written as `absent`; the 1024 most recent are kept. |

The file is text, versioned by its first line; lines a version does not
know are skipped, so a later version's file still loads:

```
LibreCreatures extension data 1
computer page 2
computer word more again
creature 0000a1b2 alive
  talk -4
  name 0000c3d4 120 Bob
  word want 200 want want
  word baby 42 dub dub
  memory hurt 36 0000c3d4 0 96 0
creature 00001234 absent
  talk 6
```

`computer page 2` says the second page was shown; `computer word` names a
page-2 word the player typed over (by the page's word).  `word` gives a
creature's record of a page-2 word: its strength, the word it hears, and
what it says.  `memory` gives one of a creature's memories (row 12): its
kind, the attention category and moniker it is about (-1 and 0 for none),
the word for `learned`, its strength, and how many times it was told.

A world without the file (saved by the original game, or by stock
LibreCreatures) loads as one where nothing has been learnt yet.  The
original game never opens the file, so worlds stay compatible both ways.

## Speech extension foundations

The speech rows are built on these pieces, which change nothing on their
own.

- **Module.** [`src/c1/creatures/speech/`](../src/c1/creatures/speech/).
  `creature.cpp` keeps the native phrase code; the extension's rows branch
  from it at the native call sites.
- **Occasions.** Each phrase is said for a reason: a script's `sayn`
  (`script`), the native 1-in-6 roll when the action changes
  (`spontaneous`), hearing "what" (`what`), repeating a word just taught
  (`echo`), the extension's own urge to speak (`urge`, row 1), an
  answer to the hand (`answer`, row 3), talk with another creature
  (`conversation`, row 5), a memory told later (`recall`, row 12), or a
  thought in its sleep (`dream`, row 13).  The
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
      drives=<drive>:<level>,... native=drive|action | frame=... (rows 1-5)
  ```

  `drives` lists the three strongest drives.  The native lines give the
  baseline that the speech rows are measured against.
