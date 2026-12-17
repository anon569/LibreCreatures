# Our bugs

[`original-bugs.md`](original-bugs.md) lists the defects of the original
Creatures 1. This file lists the other kind: defects that LibreCreatures
added itself, in translation from the original executable, and that the
verification work found.

This work started because Altimor and Eem Foo told us, clearly and
correctly, that "it is a faithful port" is a claim that needs proof. They
were right. The function tests in [`tests/equivalence`](../tests/equivalence)
and the CAOS and COB replay tests in
[`tests/caos_conformance`](../tests/caos_conformance) are that proof, and
the table below is what they found on the way. Every row is fixed. A test
now runs the original code beside ours, so the same defect cannot come
back unnoticed.

How to read a row:

- **What we got wrong** is the technical description.
- **In plain words** is what a player could see.
- **Native** is the function of the original (CE 10.3) that the translation
  got wrong.
- **Fix** is the commit on `neorender`. The fixes are also on `main`, with
  other hashes.
- **Found by** is the test that found it.

A defect of the original goes in `original-bugs.md`, not here. A defect
here has no `LC_FIX` switch: LibreCreatures now does what the original
does.

## Creatures

| # | What we got wrong | In plain words | Native | Fix | Found by |
| --- | --- | --- | --- | --- | --- |
| L1 | `apply_stimulus` set the seen flag of the attention record of the stimulus source. The original sets the visible flag only. | A norn that a toy had poked acted as if it had already seen the toy, so the first real sight of it was less interesting than it should have been. | `ApplyStimulus` @0040b8a0 | b89bde1 | perception test |
| L2 | When an object came back into view, `update_perception` used the seen flag of that record. The original uses the flag of the slot for the object's current classifier. | After a script changed what an object was, norns remembered seeing the old thing instead of the new one. | `UpdatePerception` @0040bf10 | b89bde1 | perception test |
| L3 | The third row of the goal-direction interaction table was two places to the left. | When a lift's call button was lit, norns headed for the lift itself instead of pressing the button. | table @0045426c | 9dafe55 | goal-direction test |
| L4 | Four rows of the table that chooses a pose toward a target were one row out of place (a row was there twice). | A norn reaching for something a little below it reached one step too high. | table @00454690 | 621a1fa | skeleton test |
| L5 | `select_target_pose_for_motion` tested `motion_link == this`, which is never true. The original tests the link's bounds reference. | Norns reached out for the thing that was already in their hand. | `SelectTargetPoseForMotion` @0043bf40 | ce41488 | skeleton test |
| L6 | The baby-talk form of a heard word was repeated only when it was shorter than three letters. The original also repeats it when it is shorter than five and the word is longer than five. | A norn said "nri" for "friendly". The original norn says "nrinri". | `RegenerateLearnedWordResponse` @0040a1f0 | 9c5df3b | learned-word test |
| L7 | `process_heard_words` returned at once for a sleeping creature. The original has no sleep test there. | Norns went deaf while they slept. | `ProcessHeardWords` @0040a630 | 7d0e90c | heard-word test |
| L8 | "look" also set the verb neuron (0xff). The original sets only the attention. | "Look" also told the norn to do something. | `ProcessHeardWords` @0040aa51 | d3538c6 | heard-word test |
| L9 | The "look" search used the creature's own movement bounds. The original uses those of its bounds reference (the vehicle) when there is one. | A norn in a lift looked for things around itself, not around the lift. | "look" search @0040ac90 | 75f33e8 | heard-word test |
| L10 | The action-phrase word table had no word for action 11. | A norn walking east had nothing to say about it. | table, `kActionPhraseWordIndices` | c9dc60d | table check |
| L11 | A new skeleton started with drive expression 1. The original starts it at 0. | A newborn's face showed the wrong mood until its first drive update. | `InitializePoseAndMotionState` @0043ac70 | 8360812 | skeleton-gene test |
| L31 | A pose string loaded from a world kept 14 characters. The original keeps 15. | After every load, each norn forgot the last letter of all 101 of its poses. | `Skeleton::Serialize` @0043ade0 | b3bac6d | world test |
| L35 | A creature's learned words were loaded into the wrong fields. Each record is saved as the recognized word and then the response word; the load put the first into `response_word` and the second into `recognized_word`, and the save wrote them back the same crossed way. | A norn from a world the original saved answered to the word it was meant to say and said the word it was meant to hear, for every word it was still learning to say. The save put them back as they came, so the world file looked right. | `Creature::Serialize` @00407440 | d96b32b | load equivalence test |
| L36 | A loaded creature did not start from the constructor's state. The original's archive factory (`Creature::CreateObject`) sets the attention and learned-word record defaults and runs `InitializeRuntimeState` before the load; LC made a bare creature, and its load also reset each attention record before reading its position. | After a load, every one of a norn's 40 attention records said "neuron 0, not visible" where the original says "no neuron (255), visible", until perception rewrote that record. Its always-on and ambient-light signals were 0 instead of 255 and 128 until the first tick. | `Creature::CreateObject` @00406f40, `InitializeRuntimeState` @00408520, `Creature::Serialize` @00407440 (00407b47) | b1955ac | load equivalence test |
| L37 | The characters a player can type were wrong. The original allows letters, space, `?`, `!` and digits (0x2f at 0x466458, everywhere it is set). LC allowed letters, space, `?`, `!` and `.,:/\£$%&*` (0x1f), but no digits. | In LC you could not type a number to a norn, but you could type punctuation that the original refuses. | `Blackboard::SetEditMode` @0042ca90, `SFCDoc::UpdateWorld` @00432850 | aa1b7e4 | blackboard test |
| L38 | With no speech bubble up, an empty text made a bubble and put it away at once. The original keeps the empty bubble: Backspace with nothing typed shows an empty bubble over the hand. | Backspace on an empty line did nothing in LC; in the original it shows an empty speech bubble. | `PointerTool::SetPersistentBubbleText` @00429960 | aa1b7e4 | pointer-tool test |
| L39 | Shift-click chose the object to edit by the highest render plane. The original takes the first object of the object registry (the pointer excluded) whose bounds hold the point under the hotspot, then the first scenery object. | Shift-clicking cheese in the incubator chose the cheese in LC; the original chooses whichever of the two comes first in the world's object list. | `ProcessPendingInput` @00428898 | b1b48dd | pointer-tool test |
| L40 | Native mode reproduced row 15 wrongly. At gestation stage 0 the original prints the minutes of the creature's age (the last number it formatted, without its zero padding); LC native printed the whole age. | In native mode, a kit asking for a pregnant norn's status at the start of her pregnancy got "54:49" where the original says "49". | `Creature::FormatStatusForExternalQuery` @0040e520 | e0a191a | status test |
| L41 | The runtime reset left the classifier as it was. The original's sets it to 0x04000000 (family 4, a creature) before the load or the genome sets the rest. | A creature whose genome failed to load kept no family in LC; in the original it is still a creature. | `Creature::InitializeRuntimeState` @00408520 | 4890be9 | runtime-reset test |

## Genetics and the brain

| # | What we got wrong | In plain words | Native | Fix | Found by |
| --- | --- | --- | --- | --- | --- |
| L12 | A gait gene byte of 100 or 200 did not end the gait: LC tested for zero before it reduced the byte modulo 100. | A mutant norn could get a longer walk than the original gives it. | `Creature::LoadGenome` @00408960 | 8ab61a5 | gene-expression test |
| L13 | A gait gene cleared the bytes after the gait's end mark. The original keeps them. | Nothing a player can see. Nothing reads those bytes. We changed it to be exact. | `Creature::LoadGenome` @00408960 | 8ab61a5 | gene-expression test |
| L14 | A new lobe drew the two dendrite counts of each neuron in turn. The original draws the first count for all neurons, then the second. | Every new norn got a brain wired a little differently from the one the original would give it from the same random numbers. | `AllocateRuntimeState` @00402840 | 19b7fa6 | brain-gene test |
| L15 | Dendrite spreads 2 and 3 took \|a - b\| of the two draws. The original takes \|a + (b - range)\|. | The same as L14: the right spread of counts, the wrong count for each neuron. | `AllocateRuntimeState` @00402840 | 19b7fa6 | brain-gene test |
| L16 | A lobe size byte outside 1 to 63 became ((byte - 1) % 63) + 1. The original makes it (byte % 63) + 1. | A mutant lobe could come out one neuron row smaller than in the original. | `CLobe::LoadGenome` @004025d0 | 19b7fa6 | brain-gene test |
| L17 | Every lobe larger than 32 by 32 was made 32 by 32. The original does this only for lobes 1 to 7. | A mutant norn with a big perception or concept lobe had it cut down; the original lets it keep it. | `CLobe::LoadGenome` @004025d0 | 19b7fa6 | brain-gene test |
| L18 | `Genome::read_payload_byte` read past the end of its buffer when a gene ran past the last end mark. (The original does this too, and worse: row 81.) | A broken genome could make LC read memory that was not its own. | `CGenome` reader | 925e885 | biochemistry-gene test |
| L19 | The creature colour remap was not the original's: the swap control is measured from 127.5 and only its size counts, the hue factor is computed in double, and the rotated channels are cut to whole numbers before the swap mixes them. | Norns came out in slightly wrong colours, and a swap gene below the middle swapped the wrong way. | `BuildCreaturePaletteRemap` @00413d20 | 8060f25 | skeleton-gene test |
| L33 | Breeding crossed over where the next gene had the identity of the gene just copied. The original copies another run from the same parent there. | Where a parent carried a gene twice, a child could swap parents in the middle of the pair. Children came out a little longer than the original's. | `CGenome::RecombineGenomeStreams` @00418a20 | 3ca89ad | breeding test |
| L34 | A duplicated gene kept its generation number. The original adds one to it, in the parent too, before it copies it. | A gene copied twice in a child looked like the same gene both times; the original marks the copy as the next generation. | `CGenome::RecombineGenomeStreams` @00418a20 | 3ca89ad | breeding test |

## World and objects

| # | What we got wrong | In plain words | Native | Fix | Found by |
| --- | --- | --- | --- | --- | --- |
| L20 | The game's host started the nearest-room function from an empty rectangle. The original changes the caller's rectangle in place, so an object outside every room keeps the sides of its last room. | An object that left every room lost its walls; the original lets it keep the old ones. | `FindNearestMapRoomBoundsAtPoint` @00422d70 | 9ef59da | geometry test |
| L21 | The overlap test of the creature fan-out counted a rectangle with no area as touching. The original uses IntersectRect. | Things with no size could still bump into things. | fan-out @00423090, @004231f0, @00423470 | 6f31fff | fan-out test |
| L22 | One unused byte of ambient environment record 9 was wrong. | Nothing a player can see. | ambient table | 165ef7f | table check |
| L25 | A world load did not send event 7 to the loaded objects. The original sends it to every object after it updates the object's bounds. | A saved world woke up with its load scripts asleep. Things that set themselves going at load stood still until something poked them. | `SFCDoc::Serialize` @004311a0 (00431a12), `DispatchEvent7AfterBoundsUpdate` @00425c00 | cb549ba | world test |
| L26 | Clearing the map made a new Bacterium, which takes five `rand()` draws. The original only frees the map. | The dice were rolled five more times than in the original before the world even started. | `~MapData_Deleting` @00422950 | cb549ba | world test |
| L29 | `pose` deleted the object's animation buffer. The original keeps the buffer and only sets its first byte to 0. | Nothing a player can see. A saved world lost an empty animation record that the original keeps. | `SetRelativeImageIndexAndRedraw` @00415850 | cb549ba | world test |
| L30 | The two saved words of the event bar were kept only for one load or save. The original keeps them on the event bar, so a save writes back what the load read. | Two numbers in every saved world, with no known meaning, came back as 0. Now they come back as they went in. Their meaning is still unknown. | `CEventBar::Serialize` @00416fe0 | cb549ba | world test |
| L43 | The view's scroll anchors the hand and what it holds to the mouse, and skips the hand in the list of renderable objects by comparing pointers. The document wrapped each renderable and the hand in separate objects, so the comparison never matched: the empty hand, which follows the mouse, was taken for a held object, moved to the mouse and then 16 pixels above it. | At every scroll by the arrow keys, the scroll bars or a drag of the view, the empty hand jumped up and came back at its next tick; with the world paused it stayed up. | `UpdateViewAnchoredObjects` @00413950 | 0fded90 | lab (scroll-bar click, world paused, against CE) |
| L44 | Row 91 centres a held object in the hand's grip in the object's own unbounded step, but the view's scroll still put the object's top-left corner at the mouse. | With row 91 on, a held object jumped sideways out of the grip at every scroll and back at its next tick. | `UpdateViewAnchoredObjects` @00413950, `SimpleObject::UpdateUnboundedPositionAndRedraw` @00427fd0 | f0f5b27 | lab, view anchor test |

## Scripts and kits

| # | What we got wrong | In plain words | Native | Fix | Found by |
| --- | --- | --- | --- | --- | --- |
| L23 | `room` with an index past the 40 room records skipped its last operand. The original reads it and discards it. | One COB ("Creatures Update 2") stopped reading its script half way, like a recipe with the last page torn out. | `room` @004202fa | b56a5c5 | COB replay |
| L24 | The host copied at most 4,095 bytes of a kit's macro reply. The original returns up to 16 KiB. | A kit that asked about a big world got the first 4 KB of the answer and nothing more. | `ExecuteAndPublishMacroOutput` @00419340 | 8016615 | COB replay |
| L27 | A saved script cursor below 0 or past the script's capacity was moved to the end of the script. The original sets it to 0. The value-stack cursor had the same fault. | A script saved with a broken bookmark jumped to its last page instead of going back to the start. | `Macro::Serialize` @004195f0 | cb549ba | world test |
| L28 | A completed `wait` let the script go on to its next command in the same tick. In the original, a completed `wait` ends the script's turn. | After every `wait`, a script did its next thing one tick too soon. Objects were a little too keen. | `wait` (ExecuteInterpreter, 004202ac) | cb549ba | world test |
| L32 | The commands that end a script's turn were the wrong way round. In the original, `mvby`, `mvto`, `exec`, `cdie`, `edit`, `room`, `tool`, `walk`, `dbug`, `kill`, `over`, `APPR` and `prld` without a target end the turn, and loops (`repe`, `ever`, `untl`, `next`, `enum`, `gsub`, `retn`) go on. LibreCreatures did the opposite for most of them. `appr` without a creature target also rewrote itself and stepped back; the original goes on. | A walking toy ended its turn at the end of the loop instead of after each step. The two mistakes cancelled out, so the pace looked right, which is why it hid for so long. Two earlier repairs fixed one half each and made things worse. | `ExecuteInterpreter` @0041dc40, joins 00420c6f and 00420c74 | b3bac6d | world test |

## The view

| # | What we got wrong | In plain words | Native | Fix | Found by |
| --- | --- | --- | --- | --- | --- |
| L42 | The view mapped the end of the middle-button drag to the left and right button releases and nothing to the middle button, so the drag could not start. The original maps `WM_MBUTTONDOWN` and `WM_MBUTTONUP` and no left or right release. The press point was also stored in a field no move read: the original keeps the press point and the last move's position in one field. Each drag step then invalidated the whole view, which repaints it from black; the original only moves the hand (`SimpleObject::UpdateUnboundedPositionAndRedraw` @00427fd0). | Holding the middle button and moving the mouse drags the world in the original. LibreCreatures did nothing, and once the drag worked, the view flickered dark during it in the GDI renderer. | `SFCView::OnBeginDragResize` @00436ad0, @00436b10, `SFCView::OnMouseMove` @00436b30, message map @0045a798 | dd1ae79, b54c708 | message map, view test, lab |

## Windows and menus

| # | What we got wrong | In plain words | Native | Fix | Found by |
| --- | --- | --- | --- | --- | --- |
| L45 | The debug console had no handler for "Next" (1023). The original's handler disables the button and arms the world timer once. | With the world stepped ("Step" ticked), "Next" did nothing: the world could not be stepped from the console. | `PauseWorldUpdate` @00410840 | 85ea0a9 | message-map parity test |
| L46 | The debug console had no handler for "Keep on top" (1028); the setting was applied only when the console opened. | Clicking the box ticked it, but the window stayed on top (or not) as it was. | `ToggleWindowAlwaysOnTop` @00410970 | 85ea0a9 | message-map parity test |
| L47 | The console's handler @00410bf0 is its WM_TIMER handler (timer 1, 500 ms, started while the log is mirrored to Log.txt); LC took it for WM_ACTIVATE. It flashed the window on activation, and the timer it started (id 2) had no handler. | While "To Log.txt" was on, the window did not flash to say so; it flashed when it was activated instead. | WM_TIMER @00410bf0, `ToggleLogFileMirroring` @00410a50 | 85ea0a9 | message-map parity test |
| L48 | The debug console took the filter text at each change of the box (EN_CHANGE); the original takes it when the box loses the focus (EN_KILLFOCUS). | The filter changed with each key, before the text was complete. | `CopyFilterControlTextToState` @004108e0 | 85ea0a9 | message-map parity test |
| L49 | Add to / Remove from favourite places had no command-update handlers, so both were always enabled. The original enables Add while fewer than six places are stored and Remove while more than one is, both only while the world runs. | A seventh place asked for a name and then dropped it, the last place could be removed, and both worked while the world was paused. | SFCDoc's update handlers @00435460, @00435be0 | 85ea0a9, 8c1b3f2 | message-map parity test |
| L50 | The view kept whether the world runs in its settings, filled when it loaded them and never after; the original reads g_world_update_timer_state live. | After a pause or resume, menu items that depend on it (Infinite world, Track creature and others) and the arrow cursor of a stopped world went by the state the view loaded with. | `SFCView::OnMouseMove` @00436b30, the frame's update handlers | 6d120dc | lab (found while testing L49) |
| L53 | The status bar's clock set the fill character but no field width; the original formats "%dh:%02dm". | For the first ten minutes of every hour the clock read "0h:7m" where the original reads "0h:07m". | `CEventBar::UpdateStatusPanes` @004168b0 | 6133045 | lab (the same scripted session against CE), status bar test, c1_event_bar_status_test |
| L54 | View > Show coordinates printed the mouse's client point; the original prints the world point, the renderer's viewport origin plus the client point with x wrapped at the world's width, as its classifier tip uses. | The status bar showed where the mouse was in the window ("X: 298  Y: 249"), not in the world ("X: 2494  Y: 712"). | `SFCView::OnMouseMove` @00436b30 | e933fcc | lab (the same mouse point against CE), view test, c1_view_navigation_test |
| L55 | The life force pane showed the event panes' death caption (0xef1b) for a dead creature; the original always formats the "Life Force" template, with 0 for a dead creature. | With a dead creature selected, the pane read "DEATH" where the original reads "Life Force: 0%". | `CEventBar::UpdateStatusPanes` @004168b0 | fd903c3 | status bar test, c1_event_bar_status_test |
| L57 | The CAOS console had no OnOK, OnCancel or WM_CLOSE handler. The original's OnOK sends the command (as Send does), its OnCancel clears the command line, and its WM_CLOSE destroys the console. | Enter closed the console without sending the command, and Escape closed it too; in the original Enter sends and Escape clears what was typed, and the console stays open. | `CAOSConsoleDlg` OnOK @0040f1e0, `ClearCommandInput` @0040f1c0, WM_CLOSE @0040f1b0 | ba0b232 | lab (UI comparison against CE), c1_caos_console_test |
| L58 | File > Import and File > Export hard-coded an English filter, set no title, started the export with no name, added OFN_FILEMUSTEXIST to the import and had no path check. The original takes the filter and titles from strings 0xef15-0xef17, starts the export at "Creature.exp", uses flags 0x2000e for both, refuses a path of 256 characters or more (0xef18) and drops the spaces before the last '.'. | The dialogs read "Open" and "Save As" in every language instead of "Import a creature/object" and "Export current creature", and the export started with an empty name. | `PromptForExpFilePath` @00417d70 | 577450c | lab (UI comparison against CE), c1_exp_file_path_test |
| L59 | The CAOS console echoed a submitted command as the bare command line; the original echoes it with "> %s\r\n". | The console read "dde: putv hour" above the result where the original reads "> dde: putv hour". | `CAOSConsoleDlg` SubmitCommandText @0040f1f0 | d63dc2a | lab (UI comparison against CE), c1_caos_console_test |
| L60 | Tip of the Day stored the tips file's modification time as FILETIME text ("high:low"); the original stores its _ctime64_s text trimmed on the right ("Wed Dec 16 18:12:50 2026"). | CE and LC share the registry key, so running them in turn on one install made each see a changed stamp, start the tips from the top and show the same first tips at every start. | `CTipDlg::CTipDlg` @00443620 | ffa3d35 | c1_tip_dialog_timestamp_test |
