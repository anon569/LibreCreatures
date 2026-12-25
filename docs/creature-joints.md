# The shipped creatures' joints and pictures

This page tells how the game puts a creature's body together, what is wrong
with the files it ships for that, how the faults were found, and what
LibreFixes rows 116, 117, 118, 120 and 121 change. It also lists what was found
and left as it is.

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
need a line of a table. 2,237 of these lines are corrected.

## 2. How the faults were found

The pictures were made from few models. The same drawing is used for brother
and sister, at several ages, in several breeds and for the left limb and the
right one, recoloured and cut to another size, and a view to the left is the
mirror image of the one to the right. **The same drawing must be joined at the
same place, and the same two drawings must hang on each other in the same way,
wherever they are used.** This needs no judgement by eye. Counted over all
pictures whose outline occurs more than once:

| | Compared | Different, shipped tables | Different, corrected |
| --- | --- | --- | --- |
| Joints of the same drawing | about 3,000 | 1,269, by up to 34 pixels | 124, by up to 2 pixels (section 5) |
| The same two drawings joined, such as a shin and a foot | 5,134 | 1,011, by up to 19 pixels | none |

Where all files but one agree about a drawing, that one is wrong. Where a whole
table is off, its distances have a pattern, and the pattern shows the cause
(section 3); then every line of the table is known, to the pixel.

Drawings that are alike but not the same were laid over each other by their
outlines. That gives a joint's place with an error of about half a pixel, so
one measurement does not prove a fault. A knee, an ankle or an elbow can be
measured twice: how the lower part hangs on the upper one in the other pictures
of that breed and age, and how it hangs in the other breeds and at the other
ages. An end is moved only where both call it off in the same direction by a
pixel or more, and only if all its pictures come closer by half a pixel on
average. A neck, a hip, a shoulder, the toes and the fingers have no such pair
of parts. They were compared with the other pictures of the same model in that
pose, the left and the right limb, both directions, brother and sister, and
with the other breeds, and were moved from 1.5 pixels on.

So a joint is corrected when

1. a cause explains the fault, however small it is; or
2. other files join the same drawing elsewhere, however small the difference
   is; or
3. two independent measurements agree that it is off.

Without the Forest breed (section 5) there are 2,323 knees, ankles and elbows
that can be compared with the middle of their kind. The lower part hung 1.08
pixels beside it on average, in 218 pictures by 2 pixels or more and in 13 of
them by 10 to 21. It is 0.70 now, in 65 pictures by 2 pixels or more, but never
by 4.

## 3. What is wrong with the tables

### Whole tables

| Cause | Tables | Distance |
| --- | --- | --- |
| **Measured on the drawing alone.** A picture has an empty border round its drawing. In these tables every joint is short by the empty columns on the left and the empty rows at the top: the drawing was measured cut tight, and the sprite file was cut with a border. 1,257 of the 1,301 lines agree to the pixel. | `?001`, `?021`, `?400` (all but the head), `?401` (all but the head), `?404`, `?414`, `?424`, `?464`, `?422` (all but the head), `F421` to `L421`, `H022`, `?500`, `C100` to `L100`. In heads only views 0 to 7; in `B021` the rows are short in views 8 and 9 only. | 1 to 14 |
| **Another file's numbers.** The drawings are the other file's, but cut differently, and the table was copied with its faults. | `?003` and `?007` from `?022`, `?000` from `?400` (all but the head), `A421` and `B421` from `A021` and `B021`, `I402` and `J402` from `I002` and `J002`, `J412` from `J012`. The senile Pixies and the senile Horse female (`A061`, `A461`, `A462`) have no table at all and get `A021`, `A421` and `A422`. | 1 to 13 |
| **The left leg is not the right leg's mirror image.** The pictures are, pixel for pixel; the right leg's table fits. | `C011`, `C421`, `D421`, `E421` | 1 to 5 |
| **About the same distance in all views to the sides.** | `A000`, `A010`, `A032`, `A410`, `A420`, `A100`, `B100` | 1 to 4 |

A table holds no negative numbers. Where a joint lies one pixel outside the
tightly cut drawing, the makers moved the whole line by that pixel, so that its
smallest number became 0: `B021`, `B404`, `B422` and `B424` in view 9, `B400`
and `B422` in views 3 and 7.

### The old heads' tables

A part's sprite file and its table are looked up separately, and each falls
back to a younger life stage. The tables of three senile heads, `A060`, `A062`
and `A460`, are named for stage 3: `A030`, `A032` and `A430`. So from stage 3
to 5 the adolescent's head hangs by the old one's neck: seen from the front the
Banana male's sits 12 pixels too low from youth on. The head now keeps the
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
| The left leg is joined outside the picture. | `B011` 8 |
| Both ends are at the top of the thigh. | `F002` 0 |
| x and y of the ankle are exchanged. | `E021` 7 |
| The toes are outside the foot. | `H402` 6 |
| The lines of views 4 to 7 are in reverse order. | `G500` |

### The rest

Of the corrected lines 1,145 move by one pixel and 540 by two. Most of these
belong to the causes above; the others are the same drawing with two places.
`src/c1/creatures/joint_tables.cpp` lists every table with its cause, its
lines' distances and every single joint.

## 4. Creature by creature

The largest distance, in pixels, by which a joint is moved, and why. **B**:
measured without the border; **C**: another file's numbers; **M**: the left leg
not mirrored; **D**: one distance for the views to the sides; **s**: single
views or joints. An empty cell means that the shipped table is right in all ten
views.

| Creature | Files | neck | mouth | body | left leg | right leg | left arm | right arm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Banana male, baby | `?000` | 5 Ds | 19 Ds | 4 C | 3 Cs | 4 Cs | 2 Cs | 4 Cs |
| Banana female, baby | `?400` | 8 s | 16 s | 1 B | 3 B | 3 Bs | 2 Bs | 2 Bs |
| Banana male, child | `?010` | 9 Ds | 31 Ds | 15 s | 2 s | 2 s |  |  |
| Banana female, child | `?410` | 6 Ds | 32 Ds | 17 s | 1 s | 2 s | 1 s | 1 s |
| Banana male, grown | `?020` | 12 s | 42 s | 1 s | 1 s | 1 s | 3 s | 2 s |
| Banana female, grown | `?420` | 10 Ds | 20 Ds | 1 s | 2 s | 2 s | 9 s | 9 s |
| Banana male, old | `?060` | 24 s | 24 s |  |  |  |  |  |
| Banana female, old | `?460` | 23 s | 23 s |  |  |  |  |  |
| Pixie male, baby | `?001` | 3 B | 3 Bs | 4 Bs | 2 Bs | 2 Bs | 3 Bs | 2 Bs |
| Pixie female, baby | `?401` | 5 s | 3 s | 4 Bs | 2 Bs | 2 Bs | 1 B | 2 B |
| Pixie male, child | `?011` |  |  | 9 s | 5 Ms | 3 s | 2 s | 2 s |
| Pixie female, child | `?411` |  |  |  | 13 s | 2 s | 2 s | 2 s |
| Pixie male, grown | `?021` | 2 B | 4 Bs | 1 B | 13 Bs | 5 Bs | 3 Bs | 4 Bs |
| Pixie female, grown | `?421` | 12 Cs | 12 Cs | 2 C | 3 Ms | 3 B | 4 Bs | 5 Bs |
| Pixie male, old | `?061` | 10 C | 10 Cs |  |  |  |  |  |
| Pixie female, old | `?461` | 13 Cs | 13 Cs |  |  |  |  |  |
| Horse male, baby | `?002` | 6 s | 17 s |  | 1 s | 16 s |  |  |
| Horse female, baby | `?402` | 6 s | 36 s |  | 1 s | 18 s | 7 Cs |  |
| Horse male, child | `?012` | 11 s | 21 s |  |  |  |  |  |
| Horse female, child | `?412` | 12 s | 22 s |  |  |  | 1 C |  |
| Horse male, grown | `?022` | 14 s | 24 s |  |  | 22 Bs | 2 s | 2 s |
| Horse female, grown | `?422` | 8 s | 27 s | 14 B | 4 B | 5 B | 6 Bs | 7 Bs |
| Horse male, old | `?062` | 13 Ds | 25 Ds |  |  |  |  |  |
| Horse female, old | `?462` | 9 Cs | 26 Cs |  |  |  |  |  |
| Santa (slot 3) male, baby | `?003` | 16 Cs | 22 Cs | 6 C | 4 C | 19 Cs | 4 Cs | 4 Cs |
| Purple Mountain male, baby | `?004` | 18 s | 16 s |  | 1 s | 3 s | 1 s | 1 s |
| Purple Mountain female, baby | `?404` | 1 B | 1 B | 2 Bs | 2 Bs | 2 Bs | 3 Bs | 14 Bs |
| Purple Mountain male, child | `?014` | 21 s | 21 s |  | 1 s | 14 s | 2 s | 2 s |
| Purple Mountain female, child | `?414` | 1 B | 1 B | 3 Bs | 1 Bs | 2 Bs | 2 Bs | 3 Bs |
| Purple Mountain male, grown | `?024` | 25 s | 23 s | 23 s | 1 s |  | 2 s | 2 s |
| Purple Mountain female, grown | `?424` | 1 Bs | 1 B | 4 Bs | 1 Bs | 2 B | 3 Bs | 3 Bs |
| Purple Mountain male, old | `?064` | 21 s | 21 s |  | 1 s | 1 s | 2 s | 2 s |
| Purple Mountain female, old | `?464` | 3 Bs | 1 B | 3 Bs | 2 Bs | 2 Bs | 2 Bs | 3 Bs |
| Forest male, baby | `?005` |  |  |  | 1 s |  |  | 1 s |
| Forest female, baby | `?405` | 1 s | 1 s |  | 1 s |  |  | 1 s |
| Forest male, child | `?015` |  |  | 1 s | 2 s | 1 s | 1 s | 2 s |
| Forest female, child | `?415` | 1 s | 1 s | 1 s | 2 s | 1 s | 1 s | 2 s |
| Forest male, grown | `?025` |  |  |  | 2 s | 1 s | 1 s | 1 s |
| Forest female, grown | `?425` |  |  |  | 2 s | 1 s | 1 s | 1 s |
| Forest male, old | `?065` |  |  | 1 s | 2 s | 1 s | 1 s | 2 s |
| Forest female, old | `?465` |  |  | 1 s | 2 s | 1 s | 1 s | 2 s |
| Ron Norn male, baby | `?006` |  |  |  | 1 s | 1 s | 2 s |  |
| Ron Norn female, baby | `?406` | 1 s | 1 s |  | 1 s | 2 s | 1 s | 1 s |
| Ron Norn male, child | `?016` |  |  |  | 2 s | 2 s | 1 s |  |
| Ron Norn female, child | `?416` |  |  |  | 2 s | 2 s | 1 s | 1 s |
| Ron Norn male, grown | `?026` |  |  |  |  |  | 1 s | 1 s |
| Ron Norn female, grown | `?426` |  |  |  |  |  | 1 s | 1 s |
| Ron Norn male, old | `?066` |  |  |  | 1 s | 1 s | 1 s | 1 s |
| Ron Norn female, old | `?466` |  |  |  | 2 s | 2 s | 1 s | 1 s |
| Santa (slot 7) male, baby | `?007` | 18 Cs | 22 Cs | 8 C | 5 C | 17 Cs | 5 Cs | 5 Cs |
| Grendel, male | `?100` | 3 Ds | 3 D | 4 Ds | 3 Bs | 3 Bs | 3 Bs | 3 Bs |
| Grendel, female | `?500` | 2 B | 2 B | 1 B | 21 Bs | 10 Bs | 15 Bs | 2 Bs |

## 5. What was left as it is

- **The far limb.** Where the near and the far limb have the same drawing, the
  far one is joined 1 pixel beside the near one, in a few views 2. This is no
  slip in one table: the breeds that have drawings of their own for the far
  limb show the same step, for both sexes and in both directions. 110 of the
  124 pictures of section 2 are of this kind.
- **Joints counted elsewhere on both parts.** The other 14 pictures of section
  2 are seen from the front or from behind. Their joint is counted 1 pixel
  beside on both of the joined parts, so nothing moves.
- **The Forest Norns' ankles.** The grown Forest Norns share the drawings of
  their shins and feet with other breeds, but have the ankle nearer to the
  heel: up to 7 pixels elsewhere on the shin and up to 5 on the foot. So the
  foot sits up to 5 pixels lower and the legs are longer. It is so for both
  sexes, in both directions and much the same at the younger ages, and the
  drawings fit together without a gap. The counts in section 2 compare the
  breed with itself.
- **Between two pixels.** 29 of the knees, ankles and elbows are still 1 to 2
  pixels off by both measurements, but whichever end is moved, its pictures
  come closer by less than half a pixel on average. Eight pictures with the
  eyes shut, six of `A020` and two of `A060`, lie between two whole pixels as
  well. They get the nearer one and keep a rest of up to half a pixel.
- **Different drawings.** Where two ages or two breeds have drawings of their
  own, the lower part can hang up to 4 pixels from the middle of its kind, the
  most in the right arm of `?414` and `?464` from the front and from behind.
  These drawings are longer or shorter than the others. Moved to the middle,
  they would come apart.
- **Heads that are not the same drawing.** The necks of brother and sister with
  different hair or ears can differ by 1 pixel.
- **The sad face.** With the skull in place it still hangs almost a pixel
  lower. That is the expression.
- **Purple pixels of a drawing.** The shin of `D011` 4 and `G011` 0 and the
  sole of `E011` 6 and `H011` 2 end in a few pixels of the purple of section 8.
  They are part of the drawing: other breeds have them in their own colours.
  Single pixels beside `A061`, `A100`, `A500`, `I500` and `J100` are hair.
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
was compared, not the brows or the mouth.

263 of the 1,352 pictures of 52 heads stand aside, 171 of them by one pixel.
The picture is moved back by that much; the list is in
`src/c1/creatures/part_pictures.cpp`. The largest:

| Head | Jump |
| --- | --- |
| `A460`, senile Banana female | 2 to 10 pixels at a blink in the views to the sides; 3 when sad or angry |
| `A061`, senile Pixie male | 8 when happy |
| `A416`, `A466`, female Ron Norns | 7 when sad, 3 when angry |
| `A016`, `A026`, `A066`, `A426`, Ron Norns | 5 or 6 when sad, 3 to 5 when angry |
| `A006`, `A406`, baby Ron Norns | 3 and 4 when sad, 5 and 4 when angry |
| `A020`, grown Banana male | 4 when happy, 3 when angry, 2 when sad |
| `A420`, grown Banana female | 2 to 4 at a blink in views 3, 4, 5 and 7; 2 when sad or angry |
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

They are left out when a creature's own sprite file is written. A picture is
known by its sizes and all its pixels.

## 9. What the rows do and do not do

- The files on disk stay as they are.
- A table is known by its numbers together with the sizes of its ten pictures,
  a head or an arm by the sizes of its pictures, not by the file's name. Other
  breeds, edited tables and replaced pictures are left alone; a copy of a
  shipped breed under another name is corrected too.
- A body keeps its joints in the saved world. So row 116 reaches a creature
  when its body is built: at birth, at each new life stage, and when the game
  builds it again as a world opens. Its pictures are in a sprite file of its
  own that is written at the same time, so this goes for row 120 too. Rows 117,
  118 and 121 work at once.
- The poses and the genes are not changed, but the walk depends on the joints
  (section 10).

## 10. The walk

A creature stands on the toes of one foot and changes to the other one when
that reaches lower, so how far it gets depends on the joints of its legs. The
game's own code was run through the ordinary walk (gait 0) for every breed, sex
and age in both directions. In 86 of 100 cases a creature gets as far as before
in one cycle of the gait, within 2 pixels; a cycle is 38 to 94 pixels long.
Most of the others did not walk like their brother or sister, because the foot
changed at another moment. In pixels a cycle, to the right and to the left
where the two differ:

| Creature | To the | Before | Now | Brother or sister now |
| --- | --- | --- | --- | --- |
| Grown Pixie male | both sides | 94 | 77 | 79 |
| Old Banana male | left | 80 | 55 | 56 |
| Old Pixie male | left | 78 | 55 | 57 |
| Old Pixie female | right | 78 | 57 | 57 |
| Baby Horse female | left | 24 | 46 | 46 |
| Child Banana female | both sides | 69 | 77 | 83 |
| Child Pixie male | both sides | 79 / 77 | 74 | 78 |
| Child Forest Norns | left | 88 | 84 | the same |
| Old Forest Norns | left | 74 | 71 | the same |

Brother and sister differed by up to 24 pixels in a cycle and by 3.4 on
average; now it is up to 6, and 0.9 on average. For the same reason the body
stands up to 5 pixels higher or lower.

Some creatures get further to one side than to the other, as before. The near
and the far leg are different pictures joined at whole pixels, and when both
feet reach about equally low, one pixel decides whether the foot changes now or
a step of the pose later. In the ordinary walk 15 of 50 creatures differed by
more than 2 pixels in a cycle, now 10 do: the old Banana, Forest and Ron Norns
and the baby Forest and Ron Norns, by up to 29 pixels. In all eight gaits it
was 181 of 400, and is 139. No single joint is at fault there: the two legs
differ by the pixel or two that section 5 describes, and that adds up from the
hip to the toes.

## 11. The tests

Without the game's files `tests/c1_joint_tables_test.cpp` and
`tests/c1_part_pictures_test.cpp` test the rules on made-up bodies. With a game
folder they test the shipped files:

```
scripts/run-portable-tests.sh build/portable-tests
build/portable-tests/c1_joint_tables_test <game folder>
build/portable-tests/c1_part_pictures_test <game folder>
```

The first builds every shipped norn and grendel at every life stage and makes
the comparison of section 2, and checks that the same pictures have the same
joints at any age and that every face is drawn anew whole. The second checks
what sections 6 and 8 say of the files, and that every picture with the eyes
shut has more pixels in common with its open twin where row 118 puts it than at
any other place, but for three of the eight that lie between two pixels.
