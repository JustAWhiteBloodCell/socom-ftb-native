# AI commands of the scripts

FTB2, one mission, live: `tools/harness/watch_gameplay_ai.py`, 27 of 27 claims on two runs. It writes short programs over the
wait of a running script ([gameplay-script.md](gameplay-script.md)), and follows the character they are for.
`one-off` means seen by hand with no script kept, and is at most `likely`. Five of the 39 AI commands (7B to A1) were tried.

## Characters and how a command names one

| Finding | Confidence |
|---|---|
| The game keeps a list of 60 characters (begin and end at 08D58910). The player is the first, the teammate the second. Word 2C of a character leads to a record whose second word is the hash of its name | confirmed |
| A command names a character by kind 1 and a symbol, then FFFFFFFF, or by kind 2 and an index. The game looks the symbol's hash up in that list and **writes the index over FFFFFFFF**, in the command. So the bytes of a script that has run differ from the disc's | confirmed |
| Word 618 of a character is 11 when it is dead | one-off |

## PARAM (8E)

Operands: 0, a word, a value, the target. The word's high half is an operation, with the codes of VALVE (2 equal, 3
more, 6 at most, B set; others by that code, `likely`), the low half a parameter.

| Parameter | Meaning | Confidence |
|---|---|---|
| 2 | Health, a float, 1 for the player | confirmed: 0 kills the teammate, a walking enemy and the player, 0.4 does not, and reads back as over 0.39 and not over 0.41 |
| 5 | 1 when a character does nothing, 0 when it acts; a script's message calls it asleep | confirmed: 1 stops a walking one, 0 does not; far ones start at 1 |
| 7 | 2 for the teammate, 0 for the others asked | one-off |
| F, 10, 11, 1B, 1E | Set by scripts, unknown | unknown |

Conditions on the player that its parameters lack seem to answer true (one-off).

## INREGION (92)

Operands: 0, 0, 0, a region, 0, the target, 100 hexadecimal. It is true if the character is in the region. The map is 800 by 800 cells of 10
units, from (-3074.2, -5684.5) in this mission (one-off, from memory).

A region is a 32-byte record of the mission's `AIMm` entry:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Its number, which is also its first cell: x in bits 6 to 18, z in bits 19 to 31, bits 0 to 5 zero | confirmed |
| 04 | Cells across: x in the low half, z in the high half | confirmed |
| 08 | Flags, F in the top bits | below |
| 0C | Zero in those read | likely |
| 10 | A name of 12 letters at most | likely |

With flags F0000000, F0000020, F0000029 and F000002D a region is that rectangle of cells (40 of 40 points over several
regions, twice; the control, with the sizes swapped, is right for 37, and moved by 3 cells for 33). Those are 116 of 123 records. With F0000009, F000000A,
F0000006 and F000002A it is not: five points inside the one 2A were all outside for the game, and in 09 some were in and some
out. What these are (other shapes, or other levels of height) is unknown. The first test took a 2A by chance and failed by five points.

## GOTO (84)

Operands: 0, the target, a speed, flags, then points. The last word is a cell, `x << 13 | z`, at its centre.

| Finding | Confidence |
|---|---|
| Flags 10005: the character is at the centre of the cell at once | confirmed |
| Flags 5: it walks to the cell (ends within 0.9 cells of the centre, three directions). Flags 1 and 4 did the same | confirmed; 1 and 4 one-off |
| Speed is a fraction of 65 units/s: 16.8, 33.4 and 64.9 for 0.25, 0.5 and 1 | confirmed |
| Flags D, 9 and 11 come with more words, probably more points. One word did not walk | unknown |
| Flags 20001, 60001, 8020001 go elsewhere or nowhere; their last word is not a cell | unknown |
| A cell that cannot be reached is ignored; a character with its own patrol goes back to it | one-off |

A walking GOTO works on a character that is awake and has no orders of its own. The teammate did not obey one, presumably because it follows the player.

## STANCE (99): unresolved

Its operands are the target, two numbers, and a time in seconds. The target is found and the time counts down in the command. The second
number (at 14 of the command) changes a bit field in the character's AI record for 1 and 2, and only then; on the teammate 1 and 2 both gave
a crouch of about 1.5 s, whatever the time, and 0 and 3 nothing. On a placed, awake character with no orders, no value did anything. So
neither number is known to be a stance.

## INSTATE (87) and STATE (9A)

`tools/harness/watch_gameplay_gates.py`, 13 of 13 claims, in three missions. It runs the game's own routine on operands of its own.

| Finding | Confidence |
|---|---|
| INSTATE's operands: 0, a state, the target. State **16 hexadecimal** is true of a character that was restrained, and still 6 s later; not of the player, another worker, or before | confirmed |
| State 6 is true of one that surrendered; not of a restrained one | confirmed |
| STATE's operands: 0, a state, the target, six zeros, the twelve bytes `surrender`, 0, for state 6. It makes a character near the player surrender; left alone it does not | confirmed for one man |
| It does nothing to one that is asleep. Parameter 5 (asleep) is 1 for a character far from the player and 0 for it once the player is near, so the game itself switches it | confirmed for one man |
| States 0 and 5 are true of guards, 5 of some; STATE 30000 took one from 5 to 0. What 10019 does is unknown | one-off |

## INVIEW (88)

Operands: 0, 0, 0, a viewer, a target.

| Finding | Confidence |
|---|---|
| The player as viewer: the target is in view if nothing of the level is between (head to chest) and it is in a level wedge of 40.5 degrees on either side of the facing direction, whose point is 3.99 to the right and 45 behind. 148 of 150 random places. Not limited in distance up to 387 | confirmed, the numbers are a fit |
| It does not follow from the camera alone: its place and half angle (17.75, 32.5) are right for 123, without walls the wedge for 135 | confirmed |
| A character as viewer: true in front of it after a delay, and behind when close; false for a teammate that looks at the player. So it is what the AI has noticed | one-off |

## TEAM (9C), SIGNAL (97) and MAP (8B)

`tools/harness/watch_gameplay_orders.py`, 16 of 16 claims, in the fourth mission.

| Finding | Confidence |
|---|---|
| TEAM: operands 0, a bit, 0, the target. It sets that bit in word D8 of the character's object, for a man and the teammate, and leaves the player's. 10000000 is the one scripts use, with a surrender | confirmed |
| MAP: operands 0, 2, 1 or 0, a region. 1 adds a marker with a name to the tactical map, 0 takes it back. So it is for showing | confirmed that it is written and taken back |
| SIGNAL: operands 0, 2 or 3, the target, then zeros. 2 starts something for that character (43 words written), 3 wrote nothing without it. Scripts put 2 before and 3 after what a character is made to do | one-off |

## What enemies notice, and shooting

`tools/harness/watch_gameplay_sight.py`, 7 of 7 claims, with Vulkan and with nothing drawn, in the fifth mission, on one enemy that stands still; the others are dead. The wider
figures are from samples by hand with other enemies.

| Finding | Confidence |
|---|---|
| Characters farther than 650 from the player are all asleep (parameter 5). Nearer, some are and some are not: in 646 samples nobody is awake beyond about 620; at 100 to 600 a free line of sight goes with being awake, but some are awake without one. The rule is not known | confirmed for 650; the rest one-off |
| An enemy that stands still does not notice the player through walls (0 of 161 here, 0 of 403 by hand). A walking one did in 1 of 34 samples by hand, where it may have come into view in the meantime | confirmed for the first |
| It sees the player within about 60 degrees on either side of its facing and none beyond 100. Of those within 48 degrees and 120 units 15 of 22 were seen within half a second | confirmed |
| The range is between 140 and 200 for two enemies (140 for one, 180 for the other) | one-off |
| Standing, crouching and prone made no difference at up to 120 (30 samples) | one-off |
| A guard that turns while it looks around sees to the side it is turning to, some 30 degrees ahead of its body | guess |
| Health is a float at A48 of a character's object | confirmed |
| What a hit takes depends on the enemy: for one 0.11 of full health most often and 0.074 next, for another 0.037. Larger losses, to 1, are seen, which may be explosions or several hits in a frame. An earlier version gave 0.11 as the rule; it was one enemy's weapon | one-off |
| The first hit comes about 0.1 to 0.3 s after the player stands in view at 15 to 45, 1 to 3 s at 90 and more. Bursts at about 0.1 s between hits, 1.4 to 4.6 s between bursts | confirmed that near is sooner; the rest one-off |
| State 7 of INSTATE is true of one that has noticed the player, 18 hexadecimal of one that patrols, 5 of one that idles | one-off |

How it decides to move, take cover, throw, call for help and follow orders, and how it hears, is not known.

## What enemies hear, and deaths

`tools/harness/watch_gameplay_alerts.py`, 8 of 8 claims, with Vulkan and with nothing drawn, in the fifth mission. An enemy that stands still, idling (state 5), with the player behind
it and out of its sight, turned by what is done. The rest of the enemies are dead. The rifle of the player has a suppressor.

| Finding | Confidence |
|---|---|
| A player who stands still for 2.5 s is not noticed at 25 to 320 (12 of 12) | confirmed |
| Six shots at 25 to 160 turn it round, 12 of 12 by 121 to 180 degrees; at 320 none of 3. At 220 one of two turned (one-off). So shots are heard to between 160 and 320 | confirmed; 220 one-off |
| Running about is noticed at 15 to 20 and sometimes at 35; from 50 up in 1 of 11 | confirmed for the far ones; near one-off |
| Walking and creeping are noticed by the ear only within about 15 to 20, running no farther (one-off, 4 gaits) | one-off |
| A grenade was noticed to about 70 | one-off |
| A cross held down for a second does not fire the rifle of these states. A press of 70 ms does (27 of 30 left after 3 with R held) | one-off |
| A companion killed 28 units in front, in its sight, puts it in state 18 hexadecimal within 3 s; the same companion alive, or killed behind it, leaves it idling | confirmed |
| Killed at its side, at the edge of its view, it goes to 18 and then turns round in 3 to 6 s (two of two) | one-off |

State 18 is also the state of a guard that patrols, so it is not only alarm. A test that killed all the other guards beside two of them was
invalid: they walked about in the control too.

### One tells another

`tools/harness/watch_gameplay_telling.py`, 7 of 7 claims, with Vulkan and with nothing drawn, in the fifth mission. An enemy that stands still, and
behind walls from the player; another one is put 40 units from the player where it faces them, or faces away (the control).

| Finding | Confidence |
|---|---|
| When the other notices the player, the first turns to face its place, through walls, within 0.6 s: 14 of 14 and 13 of 13 runs (those that did not face it already). Off by 7 and 10 degrees (median). Control: no turn in 15 and 11 runs | confirmed |
| It stays where it is and idles on (state 5) for 3 s | confirmed |
| It is so to 200 and 230 away in those runs, to 298 by hand | confirmed to 230 |
| The player had not been hit before, and no word in memory falls the way a magazine would in 4.8 s, so it is likely a call rather than a shot heard | likely |

## The grid, and how enemies move

Static: `tools/re/check_ai_grid.py`, all 27 AIMi entries (77 maps, no exceptions). Live: `tools/harness/watch_gameplay_enemies.py`, 11 of 11
claims, with Vulkan and with nothing drawn, in the second, third and fifth missions. AIMi is an entry of the level's `ISLAND_*` file; AIMm is a mission's.

An entry is: 0 the number of maps; from 0C the offset of each, from the entry's start.

| Offset in a map | Meaning | Confidence |
|---|---|---|
| 00 | Its box: low x, y, z, high x, y, z; the same as in AIMm | confirmed: 77 of 77 are width and depth cells of 10 |
| 18, 1C | Width and depth in cells | confirmed |
| 20-2C | 10, 10, 0.1, 0.1: the size of a cell and its inverse | confirmed for the ones read |
| 34 | A name | likely |
| 70 | Number of cells that have data | confirmed |
| the end | A row table, 12 bytes for each row of z: first x, end x (16 bits each), index of the row's first cell, a word that is zero or unknown | confirmed, and the indices add up to the number of cells in all 77 |
| before it | The cells of the rows, 4 bytes each | confirmed |

A cell's low byte is FF where nobody can stand (confirmed below). Bits 27 to 31 are a clearance, 0 next to walls (below; likely; in a hangar of the fifth mission it counts down towards higher x and z only, one-off), bit 10 is 1
where bits 26 to 31 are 2 or more in all but 26 of 2,435 cells read (one-off). The other bits are unknown. 136,410 of 1,089,614 cells are FF. The text of a map's name, and the 50 bytes between it and the cells, are unread.

| Finding | Confidence |
|---|---|
| Every character of three missions at its start, and every place of walking guards, is on a cell that is not FF: 117 of 117 characters, 2,800 of 2,800 samples. Random places 11 to 38 of a hundred | confirmed |
| A guard walks at 9.6 units a second. It walks most of the time and stops for 1 to 6 seconds | confirmed for the speed; the stops one-off |
| Standing guards are at the middle of a cell | one-off |
| A guard that has noticed the player runs, 69 units a second at most. After 20 s it is within 30 of them in 7 of 9 runs, and 5 of 8 in another; it varies | confirmed that it is at least half |
| Some first go away, up to 130 units. Stance 42 is seen at that distance (a blow?) | one-off |
| A patrol is not kept to the region its group is named after: 6 to 21 of a hundred samples in it, for five guards in 120 s. One went to and fro over three stops, 10 by 210 units; the others roamed 180 to 230 by 240 to 260. Two of one group stood still | one-off, one run |
| How it finds its way is below. What makes it stop, take cover, throw, and where a patrol goes | unknown |

### Finding the way

`tools/harness/watch_gameplay_paths.py`, 3 of 3 claims, with Vulkan and with nothing drawn, in the fifth mission, by the GOTO order on one enemy that stands still.

| Finding | Confidence |
|---|---|
| GOTO (84) has three routines: start, each frame, end. The start answers 0 if there is no path and a pointer if there is one. The command must keep its memory between frames, or it does nothing | confirmed for the answer |
| There is a path where the cells from here to there are joined by cells with a clearance of 1 or more: right for 359 of 400 goals; by "not FF" 275 | confirmed |
| It goes the shortest way over those cells, of eight neighbours and without cutting corners: what was walked and what is left add up to the whole, off by 2.1 percent (median of 12 runs); over all cells that are not FF 11.3 percent | confirmed |
| Some of the 41 goals that the rule gets wrong are cells close by that are free and clear, the same each time. So there is one more rule | one-off |
| The way is dropped when the guard meets a body (state 18), or goes to sleep far from the player | one-off |

## What the engine does of this

`src/sim/ai.cpp`. From the findings above: sight to 170 and 60 degrees, the times until the player is noticed and shot at by distance, hearing (shots to 230, blasts to 70, steps to 17), telling others to 250,
turning round 3 to 6 s after someone fell in view, bursts of shots 0.1 s apart with 1.4 to 4.6 s between. Damage is [weapons.md](weapons.md)'s, of the first weapon of their type.

Ours, where nothing is known: three to five shots in a burst; which shots hit (0.6 of them near to 0.2 at the limit of sight, and 0.6 of that at a run) and where; that one who was alarmed sees the player
to all sides and to 300, and looks for them for 20 s; that nobody is asleep within 600, whether the script's parameter says so or not; heights of eyes and barrels; that somebody who is told or
hears only turns. One who was alarmed runs after the player by 69 a second, knowing where they are, on the shortest way over cells with a clearance of 1 or more (`src/sim/ai_way.cpp`, looked for again every half second).
Ours: they stand to shoot, run between bursts when farther than 60, stop at 30, keep 8 apart, do not go down more than 6.5, and look for a way of 20,000 cells at most on one map; whoever is on a cell
that nobody walks on begins from one up to three cells away that no wall is before. 448 of the 499 enemies in the 14 missions are on a map like that at the start (`disc_people IMAGE`);
the others do not run, and why is not known. Nobody patrols. They never reload, throw, take cover, crouch or surrender, and shoot at nobody but the player.

## How far the AI findings go

They are of one enemy at a time that stands still, in one level, and the same one, as few qualify. What the others do while they are killed
can alarm it: killed nearest first it was alarmed under Vulkan in two tries, and killed in the order of the list not, in all other runs.
A place behind it where it turns though nothing is done is left out of the hearing test, and how many are is reported.

## Wrong turns

- The hash table at 09D22870 looks like names by index but is not the one that is used: the teammate's entry there is someone else's.
- Placing a dormant enemy beside the squad gets it shot. It is no subject for tests.
- STANCE with a time of 0 ended at once, and was first taken for having no effect for that reason.
