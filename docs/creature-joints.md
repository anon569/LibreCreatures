# The shipped creatures' joints and pictures

This page tells how the game puts a creature's body together, what is wrong
with the files it ships for that, how the faults were found, and what
LibreFixes rows 116, 117, 118, 120, 121, 122 and 123 change. It also lists what
was found and left as it is, and what the correction does to the walk.

The faults are in the shipped data, `Body Data/*.att` and `Images/*.spr`, not
in the executable. LibreCreatures corrects them in memory and never writes to
these files.

## 1. How a body is put together

A norn or a grendel has twelve body parts. Each has a sprite file with a
picture for each of ten views, and a joint table that says at which pixels of
each picture the part is joined to its neighbours. The game lays the joints
over each other: the body's hip on the upper end of the thigh, the thigh's
lower end on the upper end of the shin, and so on.

| Letter | Part | Joints in each line of the table |
| --- | --- | --- |
| A | Head | neck, mouth |
| B | Body | neck, left hip, right hip, left shoulder, right shoulder, tail (0, 0 in every shipped table: no shipped creature has one) |
| C, D, E | Left thigh, shin, foot | upper end, lower end |
| F, G, H | Right thigh, shin, foot | upper end, lower end |
| I, J | Left upper arm, forearm with the hand | upper end, lower end |
| K, L | Right upper arm, forearm with the hand | upper end, lower end |

The three digits after the letter are the kind and sex (0 male norn, 4 female
norn, 1 male grendel, 5 female grendel), the life stage from which the file is
used (0 baby, 1 child, 2 adolescent, 6 senile) and the breed slot (0 Banana, 1
Pixie, 2 Horse, 3 and 7 Santa, 4 Purple Mountain, 5 Forest, 6 the Ron Norns).
`B024` is the body of the Purple Mountain male from adolescence on. `?024` on
this page means all twelve parts.

Views 0 to 3 look to the right and 4 to 7 to the left, each from turned down to
turned up; 8 is seen from the front and 9 from behind. A head has sixteen more
pictures, which share the lines of the table with these ten (section 7).

The mouth cannot be seen, but it is the place where other creatures look and
reach (`Skeleton::get_part_center`).

The shipped norns and grendels have 558 sprite files, so 5,580 pictures that
need a line of a table. 3,286 of these lines are corrected.

## 2. How the faults were found

The pictures were made from few models. The same drawing is used for brother
and sister, at several ages, in several breeds and for the left limb and the
right one, recoloured and cut to another size, and a view to the left is the
mirror image of the one to the right. **The same drawing must be joined at the
same place, and the same two drawings must hang on each other in the same way,
wherever they are used.** Some parts that meet were even cut out of one
drawing, so that the same pixels stand in both pictures and fit at one place
only. And a creature that stands with both legs alike has both soles on the
ground. This needs no judgement by eye. Counted over all pictures:

| | Compared | Different, shipped tables | Different, corrected |
| --- | --- | --- | --- |
| Joints of the same drawing | about 3,000 | 1,275, by up to 34 pixels | 19, by up to 2 pixels (section 5) |
| The same two drawings joined, such as a shin and a foot | 5,167 | 1,011, by up to 19 pixels | none |
| Two parts cut out of one drawing | 66 | 22, by up to 21 pixels | none |
| The two soles, from the front and from behind | 92 | 24, by up to 4 pixels | none |

Where all files but one agree about a drawing, that one is wrong. Where a whole
table is off, its distances have a pattern, and the pattern shows the cause
(section 3); then every line of the table is known, to the pixel.

Drawings that are alike but not the same were laid over each other by their
outlines, those of the older ages made smaller for the younger ones. Every such
pair tells where the joint of one picture belongs in the other, with an error
of about half a pixel. All pairs of one part and view, over the sexes, ages and
breeds, both directions and the near and the far limb, were then solved
together, so that every joint gets the one place that fits all of them best.
The result was checked on 96 hips whose place the pixels of trunk and thigh
give exactly: it is off by 0.43 pixels (root mean square), and by more than 1.2
in one of the 96.

So a joint is corrected when

1. a cause explains the fault, however small it is; or
2. the pixels show it, however small it is: other files join the same drawing
   elsewhere, or the two parts were cut out of one drawing; or
3. the outlines of all its pictures together put it 1.25 pixels or more away,
   and the pixels do not say otherwise; or
4. it lies between two whole pixels, and what surrounds it decides for the
   other one: the same limb on the other side, the colours where two parts lie
   on each other, the edges of two parts that hang side by side, both soles on
   the ground, the length of the whole leg, so that the roundings of its six
   joints do not add up, or two equal steps (section 12).

Every correction by points 3 and 4 was then checked from the other side. What
can be seen is not where a joint is counted but how two parts hang on each
other. Where the shipped tables hang them as well as the corrected ones did,
the shipped value was put back. The check itself was tried on 42 pairs of limb
pictures that were cut out of one drawing and touched up later, so that what is
left of the common pixels still names one place. The shipped tables have that
place in 19 of them and the corrected ones in 36. The others stand one pixel
beside it, because the outlines, the other leg or the level soles speak against
it.

Drawings that are all but equal give one more check. Two joined pictures and
their counterparts in the other sex, the other direction or the other limb
often differ in a few pixels of the edge only. Where both overlap by 95 % or
more at one shift, and clearly less at any other, they must hang alike. They do
in all 29 cases in which the common pixels name the place in both. There are
2,914 such cases in the views to the sides. The shipped tables hang 1,069 of
them differently, by up to 21 pixels; now it is 28, by one pixel (section 5).
Nothing hangs on the toes, so their point is compared on the foot alone. Of 925
pairs of such feet the shipped tables have it at another place of the drawing
in 499; now it is 8.

The edges decided for the arms of the grown Purple Mountain Norns from behind.
The inner edge of the arm runs along the trunk and the thigh there for ten
rows, and the two follow each other without a gap only with the arm 1 pixel
higher. The same edges keep the left arm of the grown Ron Norns where it was
corrected: the thigh beside it moved with the hip, and with the shipped
shoulder a slit six rows long would open between them.

The grendels have one set of pictures for each sex, so that a limb has four
drawings in a view: the near and the far one of both. These were laid over each
other by their outlines round the joint. In seven of them one joint lay 1 or 2
pixels beside the place that the other three agree on, and was moved there.

Without the Forest breed (section 5) there are 2,323 knees, ankles and elbows
that can be compared with the middle of their kind, the other pictures of that
breed and age and the other breeds. The lower part hung 1.11 pixels beside it
on average, in 232 pictures by 2 pixels or more and in 11 of them by 10 to 21.
It is 0.63 now, in 55 pictures by 2 pixels or more, but never by 4.

## 3. What is wrong with the tables

### Whole tables

| Cause | Tables | Distance |
| --- | --- | --- |
| **Measured on the drawing alone.** A picture has an empty border round its drawing. In these tables every joint is short by the empty columns on the left and the empty rows at the top: the drawing was measured cut tight, and the sprite file was cut with a border. 1,183 of the 1,301 lines agree to the pixel; in the others a joint is a pixel or two off besides. | `?001`, `?021`, `?400` (all but the head), `?401` (all but the head), `?404`, `?414`, `?424`, `?464`, `?422` (all but the head), `F421` to `L421`, `H022`, `?500`, `C100` to `L100`. In heads only views 0 to 7; in `B021` the rows are short in views 8 and 9 only. | 1 to 14 |
| **Another file's numbers.** The drawings are the other file's, but cut differently, and the table was copied with its faults. | `?003` and `?007` from `?022`, `?000` from `?400` (all but the head), `A421` and `B421` from `A021` and `B021`, `I402` and `J402` from `I002` and `J002`, `J412` from `J012`. The senile Pixies and the senile Horse female (`A061`, `A461`, `A462`) have no table at all and get `A021`, `A421` and `A422`. | 1 to 13 |
| **The left leg is not the right leg's mirror image.** The pictures are, pixel for pixel; the right leg's table fits. | `C011`, `C421`, `D421`, `E421` | 1 to 5 |
| **About the same distance in all views to the sides.** | `A000`, `A010`, `A032`, `A410`, `A420`, `A100`, `B100` | 1 to 4 |

A table holds no negative numbers. Where a joint lies one pixel outside the
tightly cut drawing, the makers moved the whole line by that pixel, so that its
smallest number became 0: `B021`, `B404`, `B422` and `B424` in view 9, `B400`
and `B422` in views 3 and 7.

### The senile heads' tables

A part's sprite file and its table are looked up separately, and each falls
back to a younger life stage. The tables of three senile heads, `A060`, `A062`
and `A460`, are named for stage 3: `A030`, `A032` and `A430`. So from stage 3
to 5 the adolescent's head hangs by the senile one's neck: seen from the front
the Banana male's sits 12 pixels too low from youth on. The head now keeps the
table of the stage its pictures are from.

### Single views

| Fault | Tables and views |
| --- | --- |
| The neck and the mouth are exchanged in the views looking up, so the head hangs by its mouth. | `A004`, `A014`, `A024`, `A064` and `A430` 3 and 7, `A030` 3, `A000`, `A400` and `A420` 7 |
| The same, and the mouth is about 10 pixels short; in view 7 it is where view 3 has it, not mirrored. | `A002`, `A003`, `A007`, `A012`, `A020`, `A022`, `A032`, `A402`, `A412` and `A422` 3 and 7 |
| The line of view 3, not mirrored. | `A010` and `A410` 7 |
| The mouth of view 2, not mirrored. | `A020` 6 |
| The line fits no view of the head. | `A030` 4 |
| The upper and the lower end are exchanged, so a foot hangs from its toes or an arm from its hand. | `E411` 3, `H014` 7, `H003`, `H007` and `H022` 3 and 7, `I402`, `I420`, `K404`, `K420` and `L404` 3 and 7, `I500` 6, `E500` 0, 3, 4 and 7 |
| The hips and the shoulders are exchanged. | `B010` 3 and 7, `B410` 4 |
| The Purple Mountain male falls apart seen from behind: one joint is written for both hips and one for both shoulders. | `B024` 9 |
| The trunk of the other Purple Mountain Norns stands 4 to 7 pixels too high on the legs seen from behind, and each leg 1 to 3 pixels too far out. Trunk and thigh share up to 277 pixels there, which fit at one place only. | `B004`, `B014`, `B064`, `B404`, `B414`, `B424` and `B464` 9 |
| The left leg is joined outside the picture. | `B011` 8 |
| Both ends are at the top of the thigh. | `F002` 0 |
| x and y of the ankle are exchanged. | `E021` 7 |
| The toes are outside the foot. | `H402` 6 |
| The lines of views 4 to 7 are in reverse order. | `G500` |

### The rest

Of the corrected lines 1,941 move by one pixel and 741 by two. About half of
these belong to the causes above. The others are single joints, most of them
knees, ankles and elbows in the views to the sides: brother and sister, both
directions, the near and the far limb show the same drawing, and each table had
its own pixel for it. A leg has six joints from the hip to the toes, so one
pixel at each of them can add up. In the ten poses of the creatures' genes in
which both legs take the same views, the two soles were level in 201 of 720
cases and up to 6 pixels apart; now they are in 602, and never more than 2
apart. `src/c1/creatures/joint_tables.cpp` lists every table with its cause,
its lines' distances and every single joint.

## 4. Creature by creature

The largest distance, in pixels, by which a joint is moved, and why. **B**:
measured without the border; **C**: another file's numbers; **M**: the left leg
not mirrored; **D**: one distance for the views to the sides; **s**: single
views or joints. An empty cell means that the shipped table is right in all ten
views.

| Creature | Files | neck | mouth | body | left leg | right leg | left arm | right arm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Banana male, baby | `?000` | 5 Ds | 19 Ds | 6 Cs | 4 Cs | 4 Cs | 3 Cs | 4 Cs |
| Banana female, baby | `?400` | 8 s | 16 s | 3 Bs | 4 Bs | 4 Bs | 2 Bs | 2 Bs |
| Banana male, child | `?010` | 9 Ds | 31 Ds | 15 s | 2 s | 2 s | 1 s | 1 s |
| Banana female, child | `?410` | 6 Ds | 32 Ds | 17 s | 1 s | 2 s | 1 s | 1 s |
| Banana male, grown | `?020` | 12 s | 42 s | 1 s | 2 s | 1 s | 3 s | 2 s |
| Banana female, grown | `?420` | 10 Ds | 20 Ds | 1 s | 1 s | 1 s | 10 s | 10 s |
| Banana male, senile | `?060` | 24 s | 24 s |  |  |  |  |  |
| Banana female, senile | `?460` | 23 s | 23 s |  |  |  |  |  |
| Pixie male, baby | `?001` | 3 B | 3 Bs | 4 Bs | 3 Bs | 2 Bs | 3 Bs | 3 Bs |
| Pixie female, baby | `?401` | 5 s | 3 s | 4 Bs | 2 Bs | 2 Bs | 2 Bs | 2 Bs |
| Pixie male, child | `?011` |  |  | 9 s | 5 Ms | 4 s | 2 s | 2 s |
| Pixie female, child | `?411` |  |  | 2 s | 13 s | 2 s | 2 s | 2 s |
| Pixie male, grown | `?021` | 2 B | 4 Bs | 2 Bs | 12 Bs | 5 Bs | 3 Bs | 4 Bs |
| Pixie female, grown | `?421` | 12 Cs | 12 Cs | 2 Cs | 4 Ms | 3 Bs | 4 Bs | 5 Bs |
| Pixie male, senile | `?061` | 10 C | 10 Cs |  |  |  |  |  |
| Pixie female, senile | `?461` | 13 Cs | 13 Cs |  |  |  |  |  |
| Horse male, baby | `?002` | 6 s | 17 s | 2 s | 1 s | 16 s | 1 s | 1 s |
| Horse female, baby | `?402` | 6 s | 36 s | 2 s | 1 s | 18 s | 7 Cs | 1 s |
| Horse male, child | `?012` | 11 s | 21 s | 2 s | 2 s | 2 s | 1 s | 1 s |
| Horse female, child | `?412` | 12 s | 22 s | 2 s | 2 s | 2 s | 1 Cs | 1 s |
| Horse male, grown | `?022` | 14 s | 24 s | 1 s | 2 s | 22 Bs | 2 s | 2 s |
| Horse female, grown | `?422` | 8 s | 27 s | 14 Bs | 6 Bs | 6 Bs | 6 Bs | 7 Bs |
| Horse male, senile | `?062` | 13 Ds | 25 Ds |  |  |  |  |  |
| Horse female, senile | `?462` | 9 Cs | 26 Cs |  |  |  |  |  |
| Santa (slot 3) male, baby | `?003` | 16 Cs | 22 Cs | 6 Cs | 5 Cs | 19 Cs | 4 Cs | 4 Cs |
| Purple Mountain male, baby | `?004` | 18 s | 16 s | 5 s | 1 s | 3 s | 1 s | 1 s |
| Purple Mountain female, baby | `?404` | 1 B | 1 B | 4 Bs | 2 Bs | 2 Bs | 3 Bs | 14 Bs |
| Purple Mountain male, child | `?014` | 21 s | 21 s | 6 s | 2 s | 14 s | 2 s | 2 s |
| Purple Mountain female, child | `?414` | 1 B | 1 B | 5 Bs | 2 Bs | 3 Bs | 2 Bs | 3 Bs |
| Purple Mountain male, grown | `?024` | 25 s | 23 s | 23 s | 2 s | 2 s | 2 s | 2 s |
| Purple Mountain female, grown | `?424` | 1 Bs | 1 B | 5 Bs | 3 Bs | 2 Bs | 3 Bs | 3 Bs |
| Purple Mountain male, senile | `?064` | 21 s | 21 s | 6 s | 2 s | 2 s | 2 s | 2 s |
| Purple Mountain female, senile | `?464` | 3 Bs | 1 B | 5 Bs | 2 Bs | 3 Bs | 2 Bs | 3 Bs |
| Forest male, baby | `?005` |  |  | 1 s | 2 s | 2 s | 1 s | 1 s |
| Forest female, baby | `?405` | 1 s | 1 s | 1 s | 2 s | 2 s | 1 s | 1 s |
| Forest male, child | `?015` |  |  | 1 s | 2 s | 2 s | 1 s | 2 s |
| Forest female, child | `?415` | 1 s | 1 s | 1 s | 2 s | 2 s | 1 s | 2 s |
| Forest male, grown | `?025` |  |  | 1 s | 2 s | 1 s | 1 s | 1 s |
| Forest female, grown | `?425` |  |  | 1 s | 2 s | 1 s | 1 s | 1 s |
| Forest male, senile | `?065` |  |  | 1 s | 2 s | 2 s | 1 s | 2 s |
| Forest female, senile | `?465` |  |  | 1 s | 2 s | 2 s | 1 s | 2 s |
| Ron Norn male, baby | `?006` |  |  | 1 s | 1 s | 1 s | 1 s | 1 s |
| Ron Norn female, baby | `?406` | 1 s | 1 s | 1 s | 1 s | 1 s | 1 s | 1 s |
| Ron Norn male, child | `?016` |  |  | 1 s | 2 s | 2 s | 1 s | 1 s |
| Ron Norn female, child | `?416` |  |  | 1 s | 2 s | 2 s | 1 s | 1 s |
| Ron Norn male, grown | `?026` |  |  | 1 s | 1 s | 1 s | 1 s | 1 s |
| Ron Norn female, grown | `?426` |  |  | 1 s | 1 s | 1 s | 1 s | 1 s |
| Ron Norn male, senile | `?066` |  |  | 1 s | 1 s | 1 s | 1 s | 1 s |
| Ron Norn female, senile | `?466` |  |  | 1 s | 2 s | 2 s | 1 s | 1 s |
| Santa (slot 7) male, baby | `?007` | 18 Cs | 22 Cs | 8 Cs | 6 Cs | 17 Cs | 5 Cs | 5 Cs |
| Grendel, male | `?100` | 3 Ds | 3 D | 4 Ds | 3 Bs | 3 Bs | 3 Bs | 3 Bs |
| Grendel, female | `?500` | 2 B | 2 B | 1 B | 21 Bs | 10 Bs | 15 Bs | 2 Bs |

## 5. What was left as it is

- **The same outline, but not the same drawing.** In 18 pictures a joint is
  still counted 1 or 2 pixels beside the one of the same outline. In 11 of them
  it is counted beside on both of the joined parts, so the pair hangs as it
  does elsewhere. The others are joined to a part that has a drawing of its own
  there. The last one that section 2 counts is `I000` 9, which shows another
  picture (section 6).
- **Where something else decides against the outlines.** 77 joints stand 1.25
  pixels or more beside the place that the outlines give them, 53 of them in
  the views from the front and from behind. There the pixels or the colours of
  two parts fit at one place only, or the two soles would not be level. The
  largest case is the hips of the Purple Mountain Norns from behind, 5 to 6
  pixels from there (section 3). At the knees of the Forest children from
  behind the length of the leg decides: their thigh is drawn two rows longer at
  the trunk than the grown one's, so the outlines ask for a knee that lies too
  low. In the views to the sides both parts stand beside it by nearly the same,
  so they hang right. Only at three ankles of the grown Forest Norns they do
  not; equal pixels decide there, too.
- **Nearly equal drawings one pixel apart.** The 28 cases that section 2 counts
  are hips of the baby Horse, Forest and Ron Norns, of the child Forest Norns
  and of the grown Banana male, and the knee of the child Forest Norns. Brought
  together, they would leave the two soles less level. The knee of the grown
  Banana female is one, too; there the common pixels keep the place. The 8
  pairs of feet belong to the baby Forest and Ron Norns: each toe lies at the
  tip of its own drawing, as in the shipped tables, and one of the two drawings
  is a pixel shorter there.
- **The Forest Norns' ankles.** The grown Forest Norns have the outlines of the
  other breeds' shins and feet, but are joined elsewhere in the views to the
  sides: by up to 4 pixels across and 3 down on the shin and as much on the
  foot. So the foot sits up to 5 pixels lower or 4 further back. It is so for
  both sexes, in both directions and much the same at the younger ages, and the
  drawings fit together without a gap. The counts in section 2 compare the
  breed with itself.
- **Between two pixels.** 15 of the knees, ankles and elbows are still 1 to 2
  pixels off, both from the other pictures of the breed and from the other
  breeds, but whichever end is moved, its pictures come closer by less than
  half a pixel on average. Eight pictures with the eyes shut, six of `A020` and
  two of `A060`, lie between two whole pixels as well. They get the nearer one
  and keep a rest of up to half a pixel.
- **Different drawings.** Where two ages or two breeds have drawings of their
  own, the lower part can hang up to 4 pixels from the middle of its kind, the
  most in the right arm of `?414` and `?464` from the front and from behind.
  These drawings are longer or shorter than the others. Moved to the middle,
  they would come apart.
- **Arms from the front and from behind.** Of the 288 shoulders and elbows, 40
  lie 0.7 to 1.2 pixels beside the place that the outlines give them, the most
  at the shoulders of `B004` and `B404` 9. The edges of the arm and the trunk
  fit no better there, or the other sex speaks against it, or nothing else
  decides.
- **A thigh without a part of its outer edge.** Laid over the male's, `F024` 9,
  the right thigh of the grown Purple Mountain female from behind, `F424` 9,
  lacks 15 pixels at the outer edge, and two gaps of 2 and 4 pixels show between
  it and the hand. No joint can close them. The two drawings differ in other
  places, too, so nothing tells whether the pixels were lost. Drawings that are
  cut off at the edge of their picture are another matter (section 9).
- **Heads that are not the same drawing.** The necks of brother and sister with
  different hair or ears can differ by 1 pixel.
- **The sad face.** With the skull in place it still hangs almost a pixel
  lower. That is the expression.
- **Faces whose parts are drawn apart.** In the happy face of `A021`, the sad
  and the angry ones of `A064`, `A414` and `A464` and the angry one of `A425`
  the crown or the hair lies up to a pixel off the rest of the face, compared
  with the neutral one. No single shift holds both still. They stay where they
  were, except the angry face of `A064`, which is closer in every part one
  pixel away.
- **Purple pixels of a drawing.** The shin of `D011` 4 and `G011` 0 and the
  sole of `E011` 6 and `H011` 2 end in a few pixels of the purple of section 8.
  They are part of the drawing: other breeds have them in their own colours.
  Single pixels beside `A100` 6 and 19, `A500` 12 and 25, `I500` 8 and `J100`
  8 and the pair of them beside `A500` 10 and 23 are hair.
- **Magenta in the outline of other pictures.** The young Horse Norns' heads
  `A002`, `A402` and `A412`, the baby Banana female's `A400` and the child Pixie
  female's `A411` have magenta pixels at the edge, too. Here they are a part of
  the outline, and most of them are there with the eyes shut or to the other
  side as well. So they stay, and so do 17 single ones in six more heads,
  `A401`, `A406`, `A410`, `A414`, `A426` and `A464`, and 95 at the edge of
  bodies and limbs of the baby and child Banana and Pixie females.
- **More pixels at the edge.** In 33 more pictures there are some that may be
  marks like those of section 8. They are white, or another picture of the same
  drawing does not have them. But that can be a difference between the two
  drawings as well, and nothing in the files decides it, so they stay: white
  ones in `A000` 11 and 24 and `A422` 0 to 2, 4 to 6, 11 to 15, 17 to 19, 24 and
  25, one to three in `A002` 13, `A022` 12, `A401` 14, `A411` 18 and 20, `B401`
  0 and 3, `C401` 3, `H401` 7 and `I401` 2, and the magenta edge of the child
  Pixie female's right shin and upper arm, `G411` 2 and 3 and `K411` 5 to 7.
- **Colours in the wrong place.** On 32 pictures of heads with the eyes shut
  some pixels of the open eye show on the lid, up to 20 in each of 20 pictures
  of the Ron Norns and one in each of 12 others. The Ron females' heads are the
  males' in other colours, and in eight pictures ten pixels of their blue eyes
  are still green. The angry face of the senile Ron female with the eyes shut,
  `A466` 25, which only row 88 shows, is the child's, with its orange ears. The
  left forearm of the child and the senile Forest female from behind, `J415` and
  `J465` 9, has six pixels in a bright blue that the breed has nowhere else. The
  files do not have the same picture without the fault, so all these stay.
- **The mouth of the faces.** A face and a head with shut eyes keep the mouth
  and the bounds of the view they share the line with, as in the original.

## 6. Pictures stored in the wrong place: row 117

All 5,580 pictures were compared with those of the same view in the other
breeds, by outline and by colour. Three files do not hold what they should:

| File | Fault | What is shown instead |
| --- | --- | --- |
| `A060.spr`, the senile Banana male's head | The four views to the left, pictures 4 to 7 and 17 to 20 with the eyes shut, are in reverse order; they are the mirror images of 3, 2, 1 and 0. He looked up when he should look down. Its table (`A030`) has the lines in the same order. | View 4 shows picture 7, view 5 picture 6 and so on, each with its own line. |
| `I000.spr`, the baby Banana male's left upper arm | Picture 9, from behind, is the right arm's (`K000.spr` 9), pixel for pixel. The table has the left arm's joints, so the arm stuck out beside the shoulder. | Picture 8 of `K000.spr`: the right arm from the front has the outline of the left arm from behind. |
| `L100.spr`, the male grendel's right forearm and hand | Pictures 8 and 9, from the front and from behind, are exchanged, with their lines. | View 8 shows picture 9 and view 9 picture 8, each with its own line. |

## 7. Heads that jump and faces that are cut off: rows 118 and 121

A head has 26 pictures: the ten views, the happy, the sad and the angry face,
all from the front, and the same thirteen with the eyes shut. Its table has
only ten lines. The faces share the line of view 8, and a picture with the eyes
shut has the line of its open twin. But many of these pictures are cut
differently, so the head jumped aside when the creature blinked, slept or
changed its face.

With the eyes open and shut a head is the same drawing, so the difference can
be read off exactly: at one distance most of the drawing's pixels are equal, on
average 87 percent, at any other about a fifth. This holds for 668 of the 676
pairs; the other eight lie between two whole pixels. For the faces the skull
was compared, not the brows or the mouth: the outline of its upper two thirds,
the pixels above the eyes and the edge of the crown. A face is moved only where
the middle of these lies nearer to another whole pixel than to its place.

256 of the 1,352 pictures of 52 heads stand aside, 160 of them by one pixel.
The picture is moved back by that much; the list is in
`src/c1/creatures/part_pictures.cpp`. The largest:

| Head | Jump |
| --- | --- |
| `A460`, senile Banana female | 2 to 10 pixels at a blink in the views to the sides; 3 when sad or angry |
| `A061`, senile Pixie male | 8 when happy |
| `A416`, `A466`, female Ron Norns | 7 when sad, 3 when angry |
| `A016`, `A026`, `A066`, `A426`, Ron Norns | 5 or 6 when sad, 3 to 5 when angry |
| `A006`, `A406`, baby Ron Norns | 3 and 4 when sad, 4 and 3 when angry |
| `A020`, grown Banana male | 4 when happy, 5 with shut eyes as well, 3 when angry, 2 when sad |
| `A420`, grown Banana female | 2 to 4 at a blink in views 3, 4, 5 and 7; 2 when sad or angry, 3 when angry with shut eyes |
| `A003`, `A007`, `A062`: Santas, senile Horse male | 3 at a blink, looking to the left (view 6) |
| `A060`, senile Banana male | 3 when happy |

The angry face is shown with row 88 only.

Some faces are also wider than the head they take the place of, such as the sad
ones of the Ron Norns, whose ears hang to the side, or the happy one of `A061`.
When a creature moves or changes, the game draws only its bounds anew, and it
works these out from the pictures of the ten views. Of the 832 pictures of a
face or with the eyes shut, 19 reach out of the bounds, by up to 18 pixels;
with the heads back in place it is 59 pictures, by up to 11 pixels. What lay
outside was missing until something else drew there, and then stayed behind
when the creature went on. With row 121 the picture shown belongs to the area
drawn anew. The bounds themselves are not changed. The SDL view draws whole
frames, so the fault does not show there; with the GDI renderer it does.

## 8. Marks beside the drawing: row 120

The pictures were cut out of larger ones along a frame, and in ten of them some
of its pixels are left beside the drawing, 78 in all:

| Pictures | Marks |
| --- | --- |
| `L011.spr` 0 and `J011.spr` 4, the child Pixie male's near forearm, to the sides | A purple line of 19 pixels along the hand |
| `D011.spr` 3 and `G011.spr` 7, his far shin, looking up | 12 pixels of a purple line under the shin |
| `E004.spr` 8, the baby Purple Mountain male's left foot from the front | A line of 6 pixels at the edge of the picture |
| `C011.spr` 9, `F011.spr` 9, `G011.spr` 9, `I011.spr` 8 and `I400.spr` 0 | 1 to 3 pixels |

Twenty more have a few pixels beside the drawing, 44 in all:

| Pictures | Pixels |
| --- | --- |
| `A061` 14 and 18, the senile Pixie male's head with the eyes shut | One each, the end of a hair that only the grown norn has (`A021`) |
| `A500` 2, the female grendel's head in one of her four views to the right | A dark one beside the tip of the crest |
| `J414` and `J464` 4 and 6, `L414` and `L464` 0 and 2, the forearms of the child and the senile Purple Mountain female, to the sides | 24 pink ones, in each picture 2 beside the arm or a row of 4 above the elbow |
| `I004` 5 and `K004` 1, the baby Purple Mountain male's upper arms, to the sides | A pink one each |
| `D402` 0, `G402` 2, `J402` 6 and `L402` 7 and 8, the baby Horse female, `D412` 4, the child Horse female, and `J002` 6, the baby Horse male | 15 green ones, 1 or 3 in a picture |

The three at the heads touch nothing of the drawing, and the same view does not
have them when the eyes are open instead of shut or the other way round. No
other picture of the Purple Mountain Norns' bodies and limbs has that pink, and
none of the Horse Norns' has that green. Without these pixels each picture of a
limb is the mirror image of the same view to the other side, pixel for pixel,
and the one from the front, `L402` 8, is the same as the male's, `L002` 8.

And in 72 pictures of the Horse Norns' heads some of the sheet that they were
drawn on is left at the edge of the drawing, 137 pixels in all:

| Head | Pictures | Pixels |
| --- | --- | --- |
| `A022`, the grown male | all 26 | 52 |
| `A062`, the senile male | all 26 | 52 |
| `A422`, the grown female | 8 to 12 and 21 to 25, the faces and the back | 16 |
| `A462`, the senile female | the same ten | 17 |

The heads of the two ages are the same drawings, but the grown norns' were cut
out of a white sheet and the senile ones' out of a magenta one. In a notch of
the outline that touches the outside only at a corner, where the cutting did not
get, the one still shows the white and the other the magenta: at the same 50
places of the males' heads and the same 8 of the females'. So the grown male had
white dots at the edge of the hair, seen from every side, and the senile one
magenta dots. The other 21 pixels, magenta, pink or red, stand at the edge of
the hair and the ears, and another picture of the same drawing does not have
them: a face with another expression or, for the females' ears from behind, the
male's. At 17 more places the grown female's hair has a white pixel, but there
the senile one's is drawn in a shade of her grey hair, so these stay (section
5).

All these pixels are left out when a creature's own sprite file is written. A
picture is known by its sizes and all its pixels.

## 9. Drawings that are cut off: row 122

For other pictures the frame was too small. The last column or row of the
drawing is missing then, and it ends in a straight line there, without its
outline. 67 of these pictures, all of them of norns, get their pixels back, 381
in all. 64 lack the column on the left, 2 the one on the right and 1 the lowest
row:

| Drawings | Pictures | Pixels |
| --- | --- | --- |
| Heads of the Ron Norns | `A006` 11 and 12, `A016` 5, 6 and 23, `A026` 7, `A066` 5, `A416` and `A466` 5, 8, 10 and 24, `A426` 19 | 82 |
| Their bodies | `B016` and `B066` 4, `B026` and `B426` 2, 4 and 5 | 59 |
| Their limbs | `C026` and `C426` 6 and 7, `D026`, `D426`, `I026`, `I426` and `L026` 7, `F426` 0 and 5 | 56 |
| Heads of the Forest Norns | `A005` 8 and 24, `A015` 17, 21 and 25, `A025` 11, `A065` 21 and 25, `A405` 24 and 25, `A415` 3, 11 and 19, `A425` 5, 6 and 19, `A465` 11 | 87 |
| Their bodies | `B015` and `B065` 4, `B465` 4, 5 and 6 | 26 |
| Their limbs | `C415` 7, `C465` 8, `E465` 8, `F465` 7, `G465` 8, `J465` 8, `K465` 9 and `L415` 9 | 46 |
| Purple Mountain Norns | `B024` 7, `H004` 2 | 25 |

The files hold each of these drawings a second time, and there it is whole:

- 39 pictures have their mirror image, equal in every pixel, in the same view to
  the other side. For a limb it is in the file of the other limb: `F026` has it
  for `C026`.
- The eight limbs of the Forest Norns have it at the other age. The child's and
  the senile norn's are the same drawings there, equal in every pixel.
- 20 heads have it with the eyes open instead of shut or the other way round.
  The outline is the same in every pixel, and the colours differ only round the
  eyes and, in five of them, at one pixel of the chin.

What the whole drawing shows outside the picture lies in the one column or row
next to it, and these are the missing pixels. Each of them touches a pixel of
the drawing.

So the list holds no pixels, only which picture is cut off, which one is whole
and how the two lie on each other. Both are known by their sizes and all their
pixels; if one of them is another picture, or its file is not there, nothing is
added. The missing pixels are read from the whole one when a creature's body is
built, and get the creature's colours with the others.

The pictures do not grow. The saved world keeps their sizes, and the game works
out from them where a creature stops at a wall and where it can be clicked. The
missing column or row is kept beside the picture and only drawn with it, by
both renderers and in the creature's own view; the area drawn anew takes it in,
as the faces of row 121. So a creature's sprite file, the saved world and the
bounds are the same with the row on and off. Art from an `.s32` file is a
drawing of its own and gets nothing added.

Many other drawings reach the edge of their picture, too, as the frame was put
close round them. That alone does not tell that anything is missing, and neither
does a single other drawing that goes on there: that can be a difference between
the two. But 48 more pictures of the Ron and the Forest Norns are cut off as
well, as the view to the other side or the norns of the other sex and of other
ages show. No file has the same picture whole, so nothing tells for certain what
the missing pixels looked like, and the 48 are left as they are:

- For 17 of them the nearest whole one differs in 2 to 69 pixels: `A025` 4,
  `A026` 19, `C416` and `C466` 3, `F006` 6, `F416` and `F466` 4, `G026` and
  `G426` 7, `I416`, `I466`, `J416`, `J466`, `K016`, `K066` and `L006` 1 and
  `L426` 7.
- For 31, two limbs of the grown Ron male and 29 of the Forest Norns, only norns
  of the other sex or of another age have a drawing that goes on, in other
  colours or in another size: `C005` 1, `C405` 7 and 8, `C425` 8, `D026` 8,
  `D405` 6 and 7, `E015`, `E065` and `E405` 8, `F005` 9, `F405` 7, `G015` and
  `G065` 9, `H025` and `H026` 8, `H425` 9, `I015` and `I065` 8, `I405` 5, `J015`
  and `J065` 8 and 9, `J405` 6, 8 and 9 and `L005`, `L025`, `L415` and `L465` 8.

## 10. Holes in a Santa Norn's eyes: row 123

The head of the Santa Norn of slot 3, `A003.spr`, was made from that of the
grown Horse male, `A022.spr`: it is the same drawing in red, with a hat and a
beard. Two of the six greens of the iris, the ones in the middle, are missing
from the whole file. Where they belong the pictures are transparent, so the
background shows through the eyes. That makes 128 pixels in the eight views to
the sides, 13 to 18 in each.

The two heads were laid over each other where they have the most pixels in
common. There every pixel in one of the two greens lies over a hole of the Santa
Norn's eyes, and none of these holes is left over. The head of the other Santa
Norn, `A007.spr`, is the same drawing once more, and it has the same pixels at
all 128 places. Single transparent pixels in the fur of the hat and in the beard
are in its pictures, too. They stay.

Pictures 16 and 20, with the eyes shut, have a hole of one pixel each as well.
Both other heads have one of the greens there. But it is a pixel of the open eye
and does not belong on a lid (section 5), so these two holes stay, too.

So the list holds no pixels here either, only which picture has holes, which one
is whole, how the two lie on each other and the numbers of the two greens. Both
pictures are known by their sizes and all their pixels; if one of them is
another picture, or there is no `A022.spr`, nothing is filled. The pixels are
read when a creature's body is built and written into its own sprite file, in
the creature's colours. The picture keeps its size.

## 11. What the rows do and do not do

- The files on disk stay as they are.
- A table is known by its numbers together with the sizes of its ten pictures,
  a head or an arm by the sizes of its pictures, not by the file's name. Other
  breeds, edited tables and replaced pictures are left alone; a copy of a
  shipped breed under another name is corrected too.
- A body keeps its joints in the saved world. So row 116 reaches a creature
  when its body is built: at birth, at each new life stage, and each time a
  world opens. Its pictures are in a sprite file of its own that is written at
  the same time, so this goes for rows 120 and 123 too, and the pixels of row
  122 are read then as well. Rows 117, 118 and 121 work at once.
- The poses and the genes are not changed, but the walk depends on the joints
  (section 12).

## 12. The walk

A creature stands on the toes of one foot and changes to the other one as soon
as that reaches lower, so how far it gets depends on the joints of its legs. In
the pose in which the lifted foot comes down its toes should be lower than
those of the standing foot. Where wrong joints put them level, the foot changes
one pose later, and that step is shorter. When this happens to one of the two
feet only, the creature limps.

The game's own code was run through the gaits for every breed, sex and age in
both directions. In 376 of these walks the second half has the poses of the
first with the legs exchanged, so both steps should be equally long. With the
shipped tables they were, within 3 pixels, in 296, and 10 pixels or more apart
in 34: the child Horse Norns, the baby Banana and Horse Norns and the grown and
the senile Pixie female limped. Now the steps are equal in 374, and in the
others at most 4 pixels apart.

The male grendel takes steps of 40 and 41 pixels, as before. The female limped
from childhood on, with 20 and 71 pixels to the right and 31 and 64 to the
left: in four views her left foot hung from its toes (section 3), and her near
thigh was joined 1 pixel too high. Now her steps are 38 and 40 pixels long.

In the ordinary walk (gait 0) 52 of 100 cases get as far as before in one cycle
of the gait, within 2 pixels. The breeds now walk much alike at the same age.
In pixels a cycle, the shortest and the longest, without the Santas, whose one
set of pictures serves all ages:

| | Shipped | Now |
| --- | --- | --- |
| Babies | 24 to 60 | 41 to 57 |
| Children | 53 to 88 | 73 to 81 |
| Grown | 79 to 94 | 86 to 95 |
| Senile | 38 to 81 | 38 to 80 |

The largest changes, to the right and to the left where the two differ:

| Creature | Before | Now |
| --- | --- | --- |
| Baby Horse female | 47 / 24 | 43 |
| Baby Purple Mountain Norns | 41 | 52 |
| Baby Ron male | 49 / 38 | 50 / 48 |
| Baby Ron female | 50 / 38 | 52 / 49 |
| Child Horse Norns | 65 | 78 |
| Child Purple Mountain Norns | 53 | 79 |
| Grown Pixie female | 79 | 95 |
| Senile Banana female | 79 / 56 | 80 |
| Senile Pixie male | 56 / 78 | 56 |
| Senile Pixie female | 78 / 57 | 56 |
| Senile Purple Mountain Norns | 46 / 44 | 71 / 69 |
| Senile Forest Norns | 43 / 74 | 70 / 68 |
| Senile Ron male | 61 / 38 | 38 |
| Senile Ron female | 61 / 38 | 39 / 62 |

Brother and sister differed by 3.4 pixels in a cycle on average and by up to
24; now by 1.4 and, but for the senile Ron Norns, by up to 9. In 15 of 50
creatures the way to the right differed from the way to the left by more than 2
pixels, now in 4. The body stands up to 5 pixels higher or lower than before.

The senile Pixie and Ron Norns still take shorter steps than the other senile
ones, but for the Ron female to the left. Their lifted foot comes down level
with the standing one or a pixel above it. That is the sum of twelve joints of
two legs, which the outlines tell only to a pixel or two, and moving a joint
for it would bring other poses' soles out of level. So their joints stay.

## 13. The tests

Without the game's files `tests/c1_joint_tables_test.cpp`,
`tests/c1_part_pictures_test.cpp` and `tests/c1_picture_edges_test.cpp` test the
rules on made-up bodies. With a game folder they test the shipped files:

```
scripts/run-portable-tests.sh build/portable-tests
build/portable-tests/c1_joint_tables_test <game folder>
build/portable-tests/c1_part_pictures_test <game folder>
build/portable-tests/c1_picture_edges_test <game folder>
```

The first builds every shipped norn and grendel at every life stage and makes
the four comparisons of section 2, and checks that the same pictures have the
same joints at any age and that every face is drawn anew whole. The second
checks what sections 6 and 8 say of the files, and that every picture with the
eyes shut has more pixels in common with its open twin where row 118 puts it
than at any other place, but for three of the eight that lie between two
pixels. The third finds the 67 pictures of section 9 and the eight of section 10
among all of them, compares each with the whole one, and for the eyes with the
other Santa Norn's as well, and counts what it gets back.
