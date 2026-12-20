# ZANM and ACTN: the mission scripts

FTB2. Static: `tools/re/check_gameplay_script.py`, all 241 ZANM and 55 ACTN entries, no exceptions. Live:
`tools/harness/watch_gameplay_script.py`, 19 of 19 claims, `watch_gameplay_operands.py`, 51 of 51, and `watch_gameplay_calls.py`, 16 of 16, in one mission. The
second writes short programs of its own over a wait of a running script and sees which of their calls the game makes. Little-endian, offsets from the start of the entry. The
container is in [zdb.md](zdb.md). **ZANM is the script language**: it holds mission logic, AI orders, effects and camera work.
Nothing of the scripts' own text is given here.

## ZANM layout

An entry holds animations (scripts that can run at the same time), each of blocks (sequences) of commands.

| Header word | Meaning | Confidence |
|---|---|---|
| 0 | 10 | confirmed |
| 4 | 14, or 18 in 64 entries; those have one more word here and the rest of the header shifted by 4 | confirmed for the parser |
| 20 | Symbols: offset of {offset of the list (next), number}, then the hashes | confirmed |
| 24 | End of the symbols | confirmed |
| 40, 44 | List of offsets of animations: begin, end | confirmed |
| 48 | The first animation | confirmed |
| others | Unknown. Loading turns offsets into addresses (word 0 becomes base + 10) | unknown; confirmed for word 0 |

A symbol is the CRC-32 of a name. 6,278 of 43,317 are found among strings on the disc, 4 if each is off by one (one-off).
Of the 241 entries 167 have animations, 12,963 in all.

| Offset in an animation | Meaning | Confidence |
|---|---|---|
| 28, 2C | 16-bit numbers of its symbols in the entry's list: offset, count. All different | confirmed |
| 60, 64 | Code: offset, length | confirmed |
| others | Unknown | unknown |

The code is used up by blocks: 1C bytes of header, the first word the number of a symbol of the animation (its name,
`likely`), word 4 seen as 102, 104 and 2 (unknown), word C the length with the header, 8 and 10 to 18 zero. A block is used
up by commands (25,354 blocks, confirmed):

| Offset in a command | Meaning |
|---|---|
| 00 | Command number, 16 bits; the high byte is a bank (always 0 on the disc) |
| 02 | Bits 4 to 15: length in words, with this one. Bits 0 to 3: flags, the same for every use of a command |
| 04 | Operands |

117,218 commands, 89 of 172 numbers. Controls: other widths of the length field match 4 and 386 blocks of 25,354, other
headers 418 and 0. A copy with one length changed fails.

IF, ELSEIF, WHILE and WAIT_UNTIL hold their conditions as commands inside themselves, from 8 (WAIT_UNTIL: 12). IF to
ENDIF and WHILE to END_WHILE nest properly in every block (confirmed). Word 4 of IF is its nesting depth in IFs, from 1; ELSE
and ENDIF carry the same (confirmed for IF). The high half of word 4 of WHILE is the offset in the block of its END_WHILE, and that of
END_WHILE of its WHILE (confirmed); the low half of WHILE is 0 with conditions and 1 without any (one-off).

### All of an entry

`tools/re/check_dsl_zanm.py` reads every byte of all 241 entries into the parts below, writes each anew with every place, length, count, IF depth and WHILE
jump worked out again, and gets the same bytes; written again with one symbol more in the entry's list and two more in each animation's, everything after
moves, and it reads back the same but for that (all 167 with animations). So the places listed here are all that those parts need, and the order is:
header, symbols, a part after them, the list of animations, then each animation (record, its symbols, lists, code), then a tail.

| Where | Meaning | Confidence |
|---|---|---|
| Header word C | The entry's size less 10, in both forms; 14 in the longer form is where its tail begins (to the end, 876 to 888 bytes in the 16 entries) | confirmed |
| Words 24 to 2C | Between the symbols and the list of animations a part of the size in 30, which 28 and 2C point into, at the same place; with no such part (87 entries) all three are where the list begins. It is the tracks of things that move ([scenes.md](scenes.md)): from its start to 28 the list of their places, and at 24 of each track the place of its keys. Those are places in the entry, all 2,038 tracks and their keys inside the part, the keys at a multiple of 16; they move with it. Its other words are kept as they are: none of them is a place of a part, an animation, a block or a command | confirmed: the move test of `check_dsl_zanm.py` (four symbols more, so that the keys stay at a multiple of 16) and the engine's reader of scripts, which follows the tracks, on all 167 |
| Word 48 | The first animation; between the list's end and it a part that is kept (in some) | confirmed |
| Word 4C | Unknown. Not a place: its values fall in records, code and lists alike, and in 40 entries before any animation | likely |
| Entries without animations (74) | Word 20 is 0 and there is no list of symbols | confirmed |

An animation's record is 70 bytes, or 88 in the 328 whose word 4 has 3 in its low half byte (all of them, [story.md](story.md); there 34 is the place of its last 18 bytes). After its symbols come lists, then its code:

| Offset in the record | Meaning | Confidence |
|---|---|---|
| 38 to 3F | Bytes; 3A is the number of objects (8 bytes each, at the place in 44), 3B that of a list of 8 bytes each at 48 (3,516 of 3,516); 3D most often goes with the list at 54 of 16 bytes each (3,087 of 5,248), 3C and 3F with 50 and 58, whose items are not of one size | confirmed for 3A and 3B; the rest a guess |
| 44, 48, 50, 54, 58 | Places of those lists, or 0; they lie between the end of the symbols (not always aligned to 4) and the code, not in their order | confirmed that they are places |
| 60, 64 | Code: both 0 in two animations that have none | confirmed |

## Objects of an animation

An animation has a list of objects: their number is the byte at 3A, the list is at the place in 44, 8 bytes each (confirmed, all 12,963 animations).
The second byte of an object is the number of the animation's symbol it stands for; the rest is unknown. Object 0 is empty in those read, 1 is
the animation itself. 3,022 uses of OBJECT_ACTIVE_STATE name an object of the list (1,564), or F9 or FA (1,458); the state is always 0 or 1.

## Commands

The game has a table of 172 rows of 5 words at 09B94640: the CRC-32 of the name, its number, and three routines (start,
every frame, end; 0 for none). Any name can be checked by hashing. All 172 names were found among strings on the disc
(one-off); 13 are tried by the script (confirmed). The numbers are 1 to 1 with the names.

| Number | Name | Meaning | Confidence |
|---|---|---|---|
| 04-07 | IF ELSEIF ELSE ENDIF | As named: the first arm that holds | confirmed |
| 0C | RANDOM_WEIGHT | A condition, true with the probability in its float | confirmed, 400 tries each |
| 10 | LOOP | Operand -1 in most: repeat for ever | guess |
| 11 | WAIT | Operands: a kind, then one value, or three for kind 29 (table below) | confirmed |
| 12 | WAIT_UNTIL | Until the conditions hold. Operands: the second byte of the first is how often it looks, in frames; the first byte counts; then 0 | confirmed |
| 2C, 2D | WHILE END_WHILE | As named; a WHILE with no condition is for ever | structure confirmed, rest likely |
| 30 | EXPRESSION | Joins conditions (below) | confirmed |
| 32 | CALL_ANIMATION | Byte 3 of word 4 is the symbol of a script, which starts on the next frame. Flag 200 in that word makes the caller wait until it is over; without it (0 and 4 seen) both go on | confirmed |
| 31 | BREAK | Leaves the WHILE it is in, also out of an IF in it | confirmed |
| 33 | STOP_ANIMATION | Operand: a symbol. Ends the script of that name that runs; a later call starts it again. FEEE8227, the CRC-32 of `this`, in 309 of 509 in the missions, is the script itself, with all its blocks, also one that loops for ever | confirmed; `this` one-off, the script of an air strike: 5 in its word and those of its blocks 16.5 s after, 4 before |
| 36 | INVALIDATE_ANIMATION | Operand: a symbol. The script does not start when called; one that runs goes on | confirmed |
| 14 | OBJECT_ACTIVE_STATE | Operand: an object of the animation in the high half (below; F9 and FA are the animation itself), in the low half 0 to hide it and 1 to show it | confirmed for one object |
| 37, 38 | CALL_SEQUENCE, STOP_SEQUENCE | Operand: a symbol that names a block of the same animation: 2,008 of 2,011 calls and all 129 stops | confirmed for calls by the checker, the 3 exceptions are unexplained |
| 63 | VALVE | Operands: a symbol, a value, a kind (below) | confirmed |
| 03 | FALSE | No operands; a condition, by its name | name one-off; that it is never true, likely by its name |

Others among the most used, by the name in the game's table (read from RAM in a state of the first mission and matched to the disc's strings by CRC-32, one-off), with how many uses: 1E PARTICLE_SOURCE (7,000 or so, 58 to 82 operands), 21 SOUND (9,653, [sound-list.md](sound-list.md)), 18 OBJECT_MOTION (848), 3C MESSAGE (1,508), 24 BLUR3D (756), 26 IRIS_EFFECT, 27 SCALE_COLOR, 40 FIRE_WEAPON (610). What their operands are is not known but where a document says it.

WAIT ends at the first frame in which the time is up, within a frame either way (confirmed):

| Kind | Meaning |
|---|---|
| 09, 0A | Seconds |
| 10 | Frames |
| 29 | Seconds: the second operand plus a random share of the third. The first is the game's own copy; its value does nothing |

Conditions are read **left to right with no precedence**: `x OR y AND z` is `(x OR y) AND z`. Two conditions with no join are ANDed.
EXPRESSION's operand: 1 NOT of what follows, 2 AND, 3 OR, 4 and 5 parentheses. Confirmed on every truth assignment of ten forms; the
control, AND before OR, fails two of eight.

VALVE compares or changes a variable. Low byte of its kind:

| 1 | 2 | 3 | 4 | 5 | 6 | 8 | B | C | D | E | F |
|---|---|---|---|---|---|---|---|---|---|---|---|
| not equal | equal | more | less | at least | at most | shares a bit | set | add | subtract, not below 0 | multiply | or |

All confirmed, tests on 32 pairs each and changes on 40. Unsigned 24 bits; a set keeps the low 24. 7 and 9 answer true and 0A something with
bits, none on the disc; 0 changes nothing. The next byte: 02 a number; 1A the second operand is another variable's symbol
(confirmed with itself; all 294 on the disc are symbols of their animation). 03 is never true for the variable tried, whatever its tag;
its variables are not in this mission's table, so it may select another scope (`guess`). A 0 there, which the disc does not have, crashed the game; others were not tried.

AI commands (7B to A1): how they name a character, and what four of them do, is in [gameplay-ai.md](gameplay-ai.md). What the other
commands do is not known: HUD, sound, light, particles and moving objects, camera and cutscenes, loading of files (46 to 48), timers,
messages.

## Variables

Mission logic turns on named variables ("valves"). In memory they are records of 8 bytes, the hash and a value in the
low 24 bits; the top byte is a tag (09, 29 and 0A here, meaning unknown). `VALV` entries on the disc are lists of such
records, so the starting values (32 entries, 395 records, tags 09, 0B and 8B; confirmed, static); that they are read was not watched. Some, like those set only inside a script, have no such record.

| Finding | Confidence |
|---|---|
| A script that waits for one to be 1 goes on when it is set to 1, within a frame. Not when left, at 2, or when another is set | confirmed |
| The scripts of a mission run all the time: the code of the mission and level entries is read every frame | confirmed, in PPSSPP |
| Blocks of one animation run side by side | one-off, trace |

## What people say (98)

`tools/harness/watch_gameplay_speech.py`, 6 of 6 claims, with lines of the first mission in a program of ours. On the disc 2,021 uses, 1,965 different ones.

Operands: 0, flags and a count, 0, the target, then a symbol of the script in every half word, the low one first: names of sounds of the [list](sound-list.md).

| Finding | Confidence |
|---|---|
| Bits 8 and 16 on of the second operand are the same, twice the number of lines | confirmed static |
| 1,891 of the 1,965 name sounds of the list only, streams or sounds of three voices | confirmed static |
| Bit 1: the script goes on when the line is over, 0.04 to 0.07 s after its length by the file. Without it at once | confirmed, six lines |
| Bit 4: it is said whether there is a target or not. Without it somebody has to be there: the teammate says it, a number of nobody not. Nor did an enemy that sleeps, far off | confirmed; the enemy one-off. That with 4 it comes over the radio is a guess |
| Of several lines one is said, by chance | confirmed, four lines 12 times |
| Of a sound of three voices the third was said, 3 of 3. It is not by the variable `gv_Sidekick`, set to 0, 1 and 2 | one-off |
| Bit 20 of 2,021, all; bits 0 and 4 with it in 1,973 | confirmed static |

Scripts take a variable for themselves before and give it back after, so that one speaks at a time (read).

## Sending people (84 and 90)

`tools/harness/watch_gameplay_goto.py`, 12 of 12 claims, with Vulkan, one man of the first mission. What the operands of GOTO (84) are begins in [gameplay-ai.md](gameplay-ai.md). 473 uses in the 14 missions.

| Finding | Confidence |
|---|---|
| Bits 2 on of the flags are the number of cells after them: 331 orders with 1, 29 with 3, one each with 2 and 4; routes have 0 | confirmed static |
| Of several cells they go to one, by chance | confirmed, 12 orders of three |
| The script goes on when they are 3.9 to 5.3 from the middle of the cell | confirmed, five orders |
| It goes on at once if there is no way there, and after 10000 (put there) and 20000 (a route) | confirmed |
| It goes on when they die on the way | confirmed |
| While they sleep they do not go, and the script waits | confirmed |
| Afterwards they stay there for 4 s at least; with the player put beside them on the way they went on, and took 3 to 4 s longer | one-off |
| With 8000 they are put, or go, somewhere near the cell rather than in it: 10 to 121 off, those with the same cell side by side on cells of their own, in the fifth and the tenth mission. One with 10000 alone was 0 off. The man of the first mission was not moved by it | one-off; how near, unknown |
| A route (20000) is walked once, from its first point to its last, at the order's speed and without stopping, and they stay there. The script goes on at once | confirmed, one route of 8 points |
| A next order for them waits until they are at its end | confirmed after SIGNAL 2, a cell; one-off without it, another route. An order to a cell they stood at was over at once and ended the route, without it (one-off) |
| Command 90 (ANIMATE, below) takes the seconds of its fourth operand, 0.65 in 183 of 237, whatever the clip | confirmed, three hashes |

In five and more missions enemies who see the player run to an alarm so: SIGNAL 2, GOTO, 8C, 90, the alarm's script, SIGNAL 3 (read). SIGNAL 2 given to enemies of the eighth mission 30 from the player as soon as parameter 7 was 4: of ten, seven did not move or hit the player any more for 4 to 10 s (the controls moved up to 224 and hit up
to 6 times, one neither), three went on as their controls did, though it answered that it was done. After SIGNAL 3 one began again. Given before, they notice the player all the same (one-off; scripts not kept).
8C names no one, has the same operands in 178 of 181, and went by at once in a program of ours: unknown.

SIGNAL (97): the value in the second operand, whom in the third and fourth; 2 in 255 uses and 3 in 251 of the 518, always 2 before orders and 3 after them. `tools/harness/watch_gameplay_mission_signal.py`, 3 of 3 claims:
four enemies of the eighth mission 30 from the player, alarmed or not, each run three times.

| Finding | Confidence |
|---|---|
| **SIGNAL 2 stops what someone does of their own**: none of the four moved or hit the player in the 10 s after it, where without it each did, those on patrol too | confirmed |
| SIGNAL 3 gives it back: still until then, they moved or hit the player again in the 6 s after it | confirmed |
| Orders go on under it: GOTO and ANIMATE are what follow it in the scripts of alarms, and a route after it was walked (above) | confirmed for the route |
| The ten of the first look, of whom three went on: given as parameter 7 became 4, perhaps before the program had them fight; not looked at again | one-off, not settled |
See *What the program tells scripts*. In the engine a guard of the dam runs 340 to the alarm and it is rung (one-off); he ends 28 from it, as there is no way on for him.
and do not shoot until they are there (ours); with 8000 to the nearest cell that is free (ours). 8C does nothing. Who is held by SIGNAL 2 neither notices, nor turns, goes or shoots of their own, but finishes a turn they were given (ours). A later order for someone
ends the one before it (ours).

## What they play (90)

`tools/harness/watch_gameplay_animate.py`, 4 of 4 claims, one man of the first mission, 20 looks a second. The words from the twelfth operand on, as many as the low byte of the eighth says, are names of actions
([animsets.md](animsets.md)): 25 of the 26 on the disc are actions of the ANMS entry, 9 of them have a clip's name too, and whatever kinds have one have the same clip; the 26th is nowhere (one-off, static).

| Finding | Confidence |
|---|---|
| The clip of the action is played once, whatever the seconds of the command, which only the script waits for: 213 of 0.8 s for 0.55 s, with 0.65 and with 0; 266 of 3.5 s for 3.2 | confirmed |
| One that repeats goes on: 322 of 7 s for 9 s, and for 20 in another run (one-off) | confirmed |
| 266 carries him 11 | confirmed |
| An action that his kind does not have (204, and 270 and 148) is not played, though its clip is loaded | confirmed for 204, one-off |
| Of several, one by chance | guess |

In the engine everyone plays them, whatever kind they are, where they stand, and with their body alone; one that repeats ends when they are alarmed, hit, or go somewhere (ours). In VILLAGE_SP1 and VILLAGE_SP2 one person
each plays 322 from the start; a picture shows one kneeling (one-off).

## Where they look (89)

LOOKAT: flags in the sixth operand, a place in the three after it, two targets from the tenth on: who, and at whom. `tools/harness/watch_gameplay_lookat.py`, 4 of 4 claims, one man of the first mission. 41 uses in the missions.

| Finding | Confidence |
|---|---|
| Low four bits 3 (34 uses): one of eight ways, by the high byte: 0 is 180 degrees (from +z to +x), each further one 45 less. 1 (one use) is the place, 2 (6) the other target | confirmed |
| They turn there and stop up to 8 degrees short of it | confirmed, 8 of 8 |
| The script goes on at once; with 30 and a first float of 1, as all 10 of those have, when they have turned | confirmed |
| The other floats (-1, 0.85) | unknown |

Those with 30 are men who run to an alarm and turn to its button (read). In the engine they turn all the way, and those who sleep do not, nor are they waited for (ours).

## Fades (4E)

FADE_SCREEN: a colour, 0, three floats, flags. `tools/harness/watch_gameplay_fade.py`, 7 of 7 claims, on the word of the colour over the picture (08D3061C, its alpha is the high byte). 97 uses on the disc, all black.

| Finding | Confidence |
|---|---|
| Bit 0: to the colour, evenly, in the seconds of the second float | confirmed |
| Bit 1 without bit 0: from the colour, in the seconds of the first | confirmed |
| Bit 2: it is gone when bit 0's is done. Without, the colour stays | confirmed |
| As much of the colour as its own alpha | confirmed |
| The script goes on when the fade is done. The third float does nothing to either | confirmed |
| Which of the other bytes is red | unknown |

In the engine the colour is in the state, over the picture and below the HUD, and gone when a scene is skipped (ours). Nothing stays dark in the missions of `disc_story course` but the ends of three, in their last second (one-off).

## PAINT (8D; FTB1's 84)

Sets the kind of the path grid's cells ([gameplay-ai.md](gameplay-ai.md)) in a region. Operands: 0, a region (the 32-byte record of
`AIMm`, as INREGION's), flags, and a word whose low half is the kind, whose third byte is the mode and whose bit 24 says that the region is a
node's name instead.

| Finding | Confidence |
|---|---|
| It visits every cell from the region's first cell to first plus its size, both ends included, along x and z, on the region's map and on no other, whatever the height; rows and columns beyond the map, and places where a row has no cell, are passed over. It looks at no neighbour | confirmed: WATER_RIG's start (FTB2, restart from the pause menu) painted 388 cells in four regions, all in those rectangles; each rectangle cell that did not change already had the kind, has no cell or is off the map; the gate's reaches both far ends |
| A cell is set when it has another kind and flags bit 0 is set (forced), or it is of kind 1, or flags bit 1 is set and it is of kind 11. Flags bit 2 chooses setting the kind; bits 4 and 5 choose two other things done to cells, not read | likely: from the code (the reader); the forced case is the run above |
| Mode 1 paints; mode 3 does something else, not read; other modes nothing. The node form paints the cells under the bottom of a node's box | likely: from the code |
| Every PAINT on the discs is a region, forced, setting the kind, in mode 1: FTB2's 58 (kinds 1, 9, 10 and 0) and FTB1's 91 (kinds 1, 9 and 0). FTB1's 84 is FTB2's 8D by the table of names, with the same operands | static, the discs' scripts (the reader) |
| WATER_RIG's first script closes three regions to people with kind 10 and the gate's with kind 0 at the start, 1.1 s after a restart; its 25th, which hides the gate, opens that again with kind 1 | confirmed for the start (the run above); the 25th from its script |

The engine runs the region form, forced or not, in mode 1 (`sim::State::painted`, the cells painted so far, and `sim::painted`, the grid as
scripts have left it, which people find their way and hide on). At WATER_RIG's start it paints the same 388 cells with the same kinds as the
game (`disc_story` against the run's list, one-off). The node form, the other modes and the other things done to cells are counted as skipped.

## What the program tells scripts

Each directory has a script 766D9AA6 that no other calls. By bits of the variable it runs for it counts in variables, and an enemy or a civilian who was alerted has it call the script that sends people to
alarms (read, in three directories). `tools/harness/watch_gameplay_counts.py`, 6 of 6 claims in the eighth mission.

| Finding | Confidence |
|---|---|
| Bits 1000, 2000 and 4000 of an enemy, a friend and one who is neither who was alerted, 8000 to 20000 killed, 40000 to 100000 restrained, 400000 revived. Bits 1 to 800 and 200000 are of all of a side | from what the script sets and the texts of its 7E |
| It runs when someone is killed or alerted: an enemy adds 1 to E8F1E554 and to F5D05373, one whose side has both bits to BD0EB44E, one who notices the player to EDBE53B4 and 1579EA49 | confirmed |
| Once for all that happens in a frame: six killed 34 ms apart are six, six at once are one | confirmed |
| Those whom scripts kill at the start are counted: four, of five | one-off |
| When the bits of all are set. With everyone from the fifteenth on dead, 37 at that start, none was | one-off |

In the engine alerted is who has been alarmed for the first time; the bits of all are never set, as when they are is unknown.

## Scripts for one character, and timers

| Finding | Confidence |
|---|---|
| MACRO (8A): a target, and a name that is written out from the sixth operand on. Each name is, as CRC-32, the name of a script of the mission: RAIDMACRO, FOLLOWMACRO, HOLDMACRO, OWLMACRO, 37 uses in three missions | confirmed static; live it answers at once, and does nothing where a mission has no such script (one-off) |
| A target whose word is FFFF0000 names nobody: it is whom the script is for, in these and in what is used | likely: in macros no other character is named, and thirteen of one mission are sent by the same |
| HUD_TIMER (3E): 0 or 1, a kind (0 to 2), two floats, the same: seconds. 10 uses in four missions: satchels of 10 s (1), how long is left to escape by difficulty (2) and its last minute (0) | read |

In the engine a macro is a run of its own for each character, several at once; `this` in STOP ends one run only (ours). People on an ordered route who are alarmed have come to its end (ours). The timer counts
down in the state for the HUD to show.

AI commands by name, all 39 found as `ai::` and a name whose CRC-32 is the table's (confirmed static): 7B CINEMA, 7C COMM, 7D FACTORY, 7E DEBUG, 7F DRAIN, 80 EVENT, 81 FIREMODE, 82 AUTOWEPSEL, 83 FIREWEAPON, 84 GOTO, 85 GROUP,
86 HOLD, 87 INSTATE, 88 INVIEW, 89 LOOKAT, 8A MACRO, 8B MAP, 8C MOVE, 8D PAINT, 8E PARAM, 8F PURSUE, 90 ANIMATE, 91 INRANGE, 92 INREGION, 93 SELECT, 94 SETMODE, 95 SETANIMSET, 96 SETANIMSTATE, 97 SIGNAL, 98 SOUND, 99 STANCE,
9A STATE, 9B STOPALL, 9C TEAM, 9D VALVE, 9E WAIT, 9F RUNCELLACTION, A0 STACKON, A1 FOLLOWROUTE.

## Parameter 7 of characters

`PARAM` asks for it 39 times on the disc and sets it 46 times. `tools/harness/watch_gameplay_mission_alert.py`, 3 of 3 claims in the eighth mission.

| Finding | Confidence |
|---|---|
| How alarmed someone is: 2 for the teammate; 0 for all 37 enemies at the start | confirmed |
| Beside the player it rises to 4, in one by way of 2 for some seconds, in another at once; a third never noticed and stayed at 0 | confirmed for two |
| 60 s after the player has gone it is still 4 | confirmed for two |
| Setting it to 0 does not lower a 4: half a second later it is 4 again | confirmed for two |
| Set to 2 to 6 on one asleep or just woken, unaware, it is 0 again when next asked and nobody moves; 1 stays | one-off, one man |
| Of the player, whatever is asked is true | one-off |
| One went from 4 to 3 ten seconds after, perhaps as the player had died | one-off |
| What 2 stands for, and what setting it is for: scripts set 2 (20 times), 0, 3, 4 and 1 | unknown |

In the engine it is 4 for who has ever been alarmed, 2 for who was startled or is turning to look, and 0 otherwise: the 2 is a guess. Setting it does nothing.

## ACTN

See [actions.md](actions.md). The checker here tests only the list and the 100-byte records.

## Wrong turns

- SOUND was to be watched by the reads of a bank's records ([sound-list.md](sound-list.md)) from a program over the wait of a script of the first mission. It ran,
  but no sound of a loaded bank began, whatever the flags: neither with the script's symbol changed in RAM to the sound's name, nor by calling, through such a
  symbol, the level's script that plays it, which did not start. Names seem to be found as the entry is loaded (guess). Its flags stay as sound-list.md has them.
- The part after the symbols was taken to hold no places, as the move test read back with our own reader the same. The
  engine's reader of scripts, which follows its tracks, refused 80 entries so moved: their tracks' places had stayed.
- ACTN records were guessed here to be things that can be used. [actions.md](actions.md) shows otherwise. The hashes said to
  resolve included 0, the CRC-32 of an empty name.

- The value was first called 16 bits: only small ones had been tried.
- A test program without an end ran into the bytes after it and crashed the game, twice, as did kinds not on the disc.
- WAIT was first said never to end early; it can by a frame, as the frame it starts in counts.

- The wait was first tested by setting the variable and timing the next command. All lengths gave 6 ms: the sequence had
  already waited 28 s, so short lengths had passed and the rest ran in parallel with what was being watched.
- Setting "the variable" first overwrote its hash: the value is the second word. Those runs tested nothing.
