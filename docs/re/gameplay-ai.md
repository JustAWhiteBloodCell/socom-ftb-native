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
| 7 | How alarmed someone is, 0, 2 or 4: [gameplay-script.md](gameplay-script.md) | see there |
| 10 | A float, 800 for all enemies asked and 650 for the teammate. Set to 1 an enemy never noticed the player, at 11 or 60; at 60 with 40 to 200 they noticed (2) but were never alarmed (4), with 400 and more as usual, with 10 they still noticed; 0 is as usual. So it is not simply how far they see. Scripts set 800, 300, 500, 200, 600, 1000, 1 and 0. Not built | one-off, one enemy mostly, by hand |
| 11 | 4000 for all asked; no effect on noticing seen | one-off |
| F, 1B, 1E | Set by scripts, unknown | unknown |

Conditions on the player that its parameters lack seem to answer true (one-off): asleep is 0 and is 1. So it is of a character that is not there, by name or index: health equal to 0, to 1 and over 0.5 are all true, asleep too, and no INSTATE is (one-off, the game's own routine, two missions).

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
| Flags D, 9 and 11 come with more words, which are more cells: bits 2 on are how many | confirmed static |
| Flags 20001, 60001, 8020001 and so on name a patrol route (*Patrols*) | confirmed |
| A cell that cannot be reached is ignored; a character with its own patrol goes back to it | one-off |
| When a script goes on, several cells, and more flags | [gameplay-script.md](gameplay-script.md), *Sending people* |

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

`tools/harness/watch_gameplay_orders.py`, 18 of 18 claims, in the fourth mission.

| Finding | Confidence |
|---|---|
| TEAM: operands 0, a bit, 0, the target. It sets that bit in word D8 of the character's object, for a man and the teammate, and leaves the player's. 10000000 is the one scripts use, with a surrender | confirmed |
| After the bit 1 clears the bits in place of setting them, and 2 changes nothing and answers whether any of them is set: so it is a condition then | confirmed for one man and the teammate |
| MAP: operands 0, 2, 1 or 0, a region. 1 adds a marker with a name to the tactical map, 0 takes it back. So it is for showing | confirmed that it is written and taken back |
| SIGNAL: operands 0, 2 or 3, the target, then zeros. 2 starts something for that character (43 words written), 3 wrote nothing without it. Scripts put 2 before and 3 after what a character is made to do | one-off |

## What enemies notice, and shooting

`tools/harness/watch_gameplay_sight.py`, 7 of 7 claims, with Vulkan and with nothing drawn, in the fifth mission, on one enemy that stands still; the others are dead. The wider
figures are from samples by hand with other enemies.

| Finding | Confidence |
|---|---|
| Who is awake is below (*Who is awake*). Earlier this said that beyond 650 all sleep, which is so in that level only | confirmed |
| An enemy that stands still does not notice the player through walls (0 of 161 here, 0 of 403 by hand). A walking one did in 1 of 34 samples by hand, where it may have come into view in the meantime | confirmed for the first |
| It sees the player within about 60 degrees on either side of its facing and none beyond 100. Of those within 48 degrees and 120 units 15 of 22 were seen within half a second | confirmed |
| The range is between 140 and 200 for two enemies (140 for one, 180 for the other) | one-off |
| Standing, crouching and prone made no difference at up to 120 (30 samples) | one-off |
| A guard that turns while it looks around sees to the side it is turning to, some 30 degrees ahead of its body | guess |
| Health is a float at A48 of a character's object | confirmed |
| What a hit takes depends on the enemy: for one 0.11 of full health most often and 0.074 next, for another 0.037. Larger losses, to 1, are seen, which may be explosions or several hits in a frame. An earlier version gave 0.11 as the rule; it was one enemy's weapon | one-off |
| The first hit comes about 0.1 to 0.3 s after the player stands in view at 15 to 45, 1 to 3 s at 90 and more. Bursts at about 0.1 s between hits, 1.4 to 4.6 s between bursts | confirmed that near is sooner; the rest one-off |
| State 7 of INSTATE is true of one that has noticed the player, 18 hexadecimal of one that patrols, 5 of one that idles | one-off |

How it throws and follows orders is not known.

### Who is awake

`tools/harness/watch_gameplay_sleep.py`, 8 of 8 claims with nothing drawn, in the second, third and fifth missions: the rule is right for 1,452 of 1,452 characters at 60 places of the player.

Every frame the game gives points to each living enemy that scripts have not taken over, and the **8 with most points are awake**, or fewer. The rest sleep.

| Points | For |
|---|---|
| 100, 50, 14, 5, 3 | within 20, 60, 100, 150 or 300 of the player on the ground, and 5, 10, 50, 100 or 100 in height; the first that holds |
| 10 | being in the player's view cone, within the far distance on the ground and 100 in height |
| 2 | being awake already |
| 1 | if the part of the level it is in can be seen from the camera's part, or is the player's own. **If not, it has 0** whatever the rest, and also beyond the far distance, on no cell of the grid, or on a cell of kind 10 |
| 1000 | two flags of the AI record, presumably scripts' |
| 10 | once, the first time it has points |

With 0 points it sleeps, with 1 or 2 only if it was not drawn in this frame or the last, and with a flag always. Of equal points the later in the list is awake. Controls, right for
fewer: all parts of the level visible 1,357, no limit of 8 1,429, not favouring who is awake 1,426, distance alone 1,043.

| Finding | Confidence |
|---|---|
| The points, the distances and the limit of 8 | confirmed, from reading the routine and checked as above. That several bits of memory are what they are called here, is `likely` |
| The far distance is 650, 795 and 890 in the three missions. It is presumably where the level stops being drawn | confirmed; what it is, likely |
| The part is 6 bits of what a character stands on, the parts that can be seen a mask of a part. Where they are on the disc is unknown | confirmed as far as used |
| Parameter 5 is bit 200 of word 2D4 of the AI record (D0 of a character) | confirmed |

Fireteam Bravo 1 wakes otherwise: by **hearing a shot**, with no limit of 8, and nobody sleeps again. Who comes near does not wake.
`tools/harness/watch_ftb1_waking.py`, 5 of 5 claims, from `qa-ftb1-m1.ppst` (CHILE_VILLAGE at its first hint). Who is awake is word 3C
of each enemy's record ([missions-ftb1.md](missions-ftb1.md), *Who is awake*). The player is moved by writing every copy of its place,
found by searching memory for it. What the game does in between, read in its code by the clean-room reader: a shot puts a noise at
the shooter for 0.25 s, as far as a 16-bit number at 2C of the ammunition's record of the WEAP entry; whoever is within it in three
dimensions, walls or not, hears it once and wakes.

| Finding | Confidence |
|---|---|
| Nobody wakes when play goes on after the hints if nothing is fired: the 8 within 695 sleep on, 8 s standing | confirmed |
| Nor when the player is put 150 from a group and stands 3 s (7 s in a run by hand) | confirmed |
| The first shot wakes everyone within 700 of the player and nobody beyond: within 0.25 s the 21 within 672, not the one at 709 | confirmed |
| How far is the ammunition's: the rifle's "5.56x45mm ammo" has 700 at 2C, and written 300 the same shot wakes those within 186 and not the one at 300 | confirmed |
| Where the bullet strikes it makes a noise too, of 250 there | one-off, by the reader in PPSSPP |
| A suppressor makes the shot's reach less, by a share of the attachment's; 1000 at 2E of the ammunition is another noise, of 0.5 s, whose cause is not known | likely: read in the code, not watched |
| Earlier this said that whoever came within 700 woke within 0.3 s, at the start and later: those runs pressed cross past the hints, which fired the rifle. Withdrawn | |
| There are no points as FTB2's: none in view beyond 700 woke (743 in view of the far group) | likely |
| Whoever fires, the player, the teammate or an enemy, makes the same noise, of their own ammunition; FTB2 has the same noises, at 1BC and 1A8 of its ammunition's record | likely: read in the code |
| In FTB2 a shot wakes nobody beyond the points: at POPPY_FIELD_SP's start, with the rifle's 1BC written 3000 and then 9000, three presses of fire woke none of the 30 asleep, 871 to 1,246 away, and 5 stayed awake | one-off: that each press fired was not checked; one walker near by went otherwise after the second |

What a shot sets in the first game, word 3C, nothing in its code reads (the reader, likely): an enemy acts or not by whether its
team is dormant, which only the scripts' team commands set ([animsets.md](animsets.md), *Kinds of character*). So in CHILE_VILLAGE,
from the opening script's commands, teams 6 to 11, 13 and 14 are dormant and team 5 never; team 6 is woken while the player is in a
region at the generator and made dormant again when they leave it, and team 7 on a valve the script sets.

In the engine a game's `Rules::waking` says who wakes besides points (`rules::Waking`): the first game's sleep is dormancy alone
(`Waking::teams`, the COMM command in `sim/story.cpp`), everyone starting awake, and it has no points and hears nothing. With it,
`socom_play` CHILE_VILLAGE at the generator has teams 8 to 14 dormant and 5 to 7 awake after 10 s, and after an order to the generator
the five guards that script sends there go to it. `hear()` in `sim/ai.cpp`, the noise of a shot by each one's ammunition (`Arsenal`,
test "a shot wakes all within 700"), is not used by any game now. The second game's hears nothing besides its points.

## Patrols

Static: `tools/re/check_ai_routes.py`, 699 routes with 4,587 points. Live: `tools/harness/watch_gameplay_patrol.py`, 12 of 12 claims with nothing drawn, in the second, third and fifth missions.

A map of AIMm has at 84 a vector of routes of 32 bytes (begin, end, end, size, as everywhere):

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | CRC-32 of its name. 64 of 276 are `path_` and a letter and two digits | confirmed that groups name it so; the names one-off |
| 04, 08, 0C | 0, -1, -1 | confirmed |
| 10 | Vector of points of 12 bytes: a cell as in a region's number, tenths of it (x in bits 0 to 3, z in 4 to 7), and a word | confirmed |

The word is FE00 in 4,583 points; in the other four bits 9 to 15 are the number of something in a vector at 94 of the map that the guard then uses (`guess`).

Fireteam Bravo 1 (UCUS-98615) has **no routes** there. Of its 414 maps of AIMm, 12 have anything in the vector at 84,
and what they have is pairs of words, 1 and then one of only two values: 58 pairs, where 32-byte records would need
their begin and end at 10 and 14. None of the 12 holds a valid route, and two are of a length that is no number of
routes (static, one-off scans of every AIMm of both discs over the engine's reader, not kept; FTB2: 54 maps with
routes, 699 valid records). So the engine reads FTB1's maps without routes (`RegionsLayout`), and their places as
FTB2's. Read so, 96 of FTB1's 153 AIMm entries hold, those of every campaign mission among them, with 4,160 places and
no regions; the 48 of multiplayer are refused at their regions and the 9 of `UI/` at their maps, not looked at
further (static, the same scans). How FTB1's guards patrol, if not by routes, is not known.

| Finding | Confidence |
|---|---|
| 48 of a group ([people.md](people.md)) is what its people do. Low two bits: 0 nothing, 1 patrol (70 of 70 who do), 2 something else (14). The next three bits choose a sub-kind: 0, 1, 3 were seen to give 2, 1 and 4 | confirmed for 1; the rest one-off |
| 4C, 50 and 54 of a group name up to three routes, at random one of them: 501 of 507 names on the disc are of routes of the mission; live 32 of 32 | confirmed; that it is at random from the routine, all three never seen |
| Without names they take the route **of the nearest point with a straight way there** over the cells, and none if there is none: 38 of 38, 18 of them none (control, whatever is between: 14). Cells of kind 0, 10, 11, 13 and 14 are in the way; kind is bits 10 to 13 of a cell | confirmed |
| They begin at that point, go from one to the next in order and **back again** from the ends (33 of 33 steps, 17 of 17 turns) | confirmed |
| At each they stand for 2 to 3 s, at random, then go on, 9.7 a second (0.15 of 65) | confirmed |
| Seven in ten of these stops are state 3, the rest state 2 of the task (another pose) | from the routine, not counted |
| One that has noticed something has sub-kind 1 afterwards, and goes between points at random or stands | one-off |
| GOTO with flag 20000 gives a route: its number in bits 24 to 31, its map in bits 18 to 23. 111 of 111 orders on the disc fit. The guard goes to its first point at the order's speed, and the task is another kind (7) | confirmed, 15 of 15; first point 6 in 15 s, none elsewhere |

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

### Through walls

`tools/harness/watch_gameplay_walls.py`, 6 of 6 claims with nothing drawn, in the fifth mission, the others dead.

| Finding | Confidence |
|---|---|
| Shots are heard through walls: six shots at 50 to 150, behind it, turn an enemy round in 12 of 12 places behind a wall and 8 of 8 in a free line. Places where it turns though nothing is done are left out | confirmed |
| An enemy sees the player through a wall of material 5, which shots go through ([effects.md](effects.md)): 12 of 12 before it, free line 10 of 12, behind it 0 of 26. Materials 2, 3, 6 and 7 untried | confirmed |
| Walls of other materials hide the player (*What enemies notice*) | confirmed |

### Where it goes in a fight

`tools/harness/watch_gameplay_cover.py`, 5 of 5 claims with nothing drawn, in the fifth mission; the player cannot die. In the third mission the same by hand.

| Finding | Confidence |
|---|---|
| An enemy that fights has a task of kind 11. It runs to a cell 5 cells away or 6, stands there 0.7 to 0.8 s, and runs again: 24 runs of 10 enemies. It runs 40 a second (median) | confirmed |
| From there the line to the player over the grid is clear, 24 of 24; but 93 of 100 cells at that distance have it, so this alone says little. By the routine it is the first cell found with one, 5 to 10 cells away | likely |
| **They do not take cover there**: the task has two searches, for a cell with a line to the player (flag 2) and for a cell that has a wall on the player's side (flag 4). Flag 8 keeps it from going over to the second; all 997 samples have 2 and 8, as did 6 runs in the third mission | confirmed for these two; that 4 is cover is from the routine, never seen at work |
| One in four stands and shoots for 2.5 s instead when it begins (a task of kind 25), else it fights for 10 s before that is asked again | from the routine, not counted |
| Within reach it has a task of kind 13 and strikes: clip 223 for 1.65 s, every 3.3 s, as long as the player stays there; 20 blows of five enemies, from 9 to 21 away, the first 0.1 s (crouching) to 0.8 s after they notice. Each takes 0.30 to 0.38 of the player's health at once, who is in stance 25 for 0.55 s and not moved. The teammate is struck too: 0.305 once, 21.6 away. Nothing else was lost meanwhile, so that they do not shoot from there; one with a gun of 100 rounds, 30 away, did, with a task of 13 | one-off, eighth mission, the others asleep, script not kept |
| They shoot as they go: in fights of kind 11 the player lost health 23 times in 800 samples of who was going (every 0.033 s, faster than 15 a second), of three enemies, in bursts 0.1 s apart, at 35 to 125 away. While they stood, with kinds 25 and 28 too, 60 times in 1216 | one-off, script not kept |
| One that has lost the player goes to look for it | one-off |
| In a fight it crouches (stance 2 of 618; clips 8, 75, 76 and 221, pelvis 5 to 6 up) and goes so too, in stance 2, with the blends 35 (ahead) and 39 (backwards), in which the pelvis is about 10 up, nearly as in running (read before as clip 223, which is a blow): of 1071 samples of kind 11 in the third, fourth and eighth mission 18 had another stance, of 592 of kinds 25 and 28 six. Before it notices anybody it stands; clip 72, 0.65 s, is between. That half of them do so at a place, as was read from the routine before, is not what is seen | one-off, scripts not kept |
| On the way it looks at the player: within 30 degrees in 353 of 408 samples of kind 11 in the eighth mission (264 of the 272 that went more than 30 degrees off where they looked), at a median of 53 a second ahead, 37 to 46 aside and 29 to 38 back. Those that look where they go are nearly all on the way to the player | one-off, script not kept |
| It has a magazine: in the second mission one of 100 rounds, which go down by one a shot and are 100 again at once when none is left; the next shot is 1.6 s later, twice. Its three magazines stay three. Seen at two others: clip 128 (crouching) in the place of its own, and 135 over those of going | one-off, scripts not kept |
| What makes it throw is unknown, and who in other missions lacks flag 8 | unknown |
| Grenades: 15 types of the 14 missions' people have a fragmentation grenade (B6A2F3FB or another) in their items, four of them the named ones of the eighth mission; one to three people of each. Of seven enemies that have one, in the second and third mission, put 40 to 110 from the player, five runs lasted 30 s: none had a clip of throwing (143, 157 to 161). Little to go by | one-off, scripts not kept |

## The teammate

`tools/harness/watch_gameplay_teammate.py`, 25 of 25 claims with nothing drawn, in the fifth mission. Nothing but the pad and the places of the two was
touched; enemies near the start are dead.

### Following

| Finding | Confidence |
|---|---|
| At the start of the mission it stays where it is until the player is 57 to 76 away | confirmed, three starts |
| Its task is of kind 8. It goes to a place 20 behind the player and 20 to the side (2 and 2 cells off), which is set while the player goes, and ahead by 0.65 s of their speed. While they stand it stays in the world, and turning does not move it | confirmed for the cells and that turning does not move it; the 0.65 from the routine |
| Resting, it starts again only while the player goes, from about 30 away (30, 32, 41 here; 31 to 53 by hand), or when walked into | confirmed |
| It stops when its place is nearer than 18.75 (by the routine; 5 to 25 seen) and rests 6 to 52 away from the player (33 most often) | confirmed for within 50 in 10 of 12 |
| With its place within 67.5 (by the routine) it goes at 1.2 times the player's speed, at least a quarter of the full 65: 15.9 a second when they stand. Beyond, it runs, up to 67 | confirmed for the standing player and that it runs; 1.2 from the routine |
| **A leash**: following, further than 800 from the player (over x and z; 640000 kept as the square), it is put at once where the player was a moment before, 20 to 35 behind one who walks (the reader: the follow step, 0x08ACEE08, by 0x089F6EAC). In RIVERBED, written ahead of a walking player 646, 727 or 767 away it walked back; 847 away it moved 851 in a frame, 1350 away 1300 | confirmed in the second disc (the reader's runs, one each); likely in the first, where it went about 1000 and 1650 at once from over 1000 away and not from 650 to 700 |
| It runs upright. At rest it takes the player's stance, 2 to 2.5 s after they do, also lying | confirmed, three stances |
| At rest it looks elsewhere, often away from where the player does | one-off |

### Shooting

| Finding | Confidence |
|---|---|
| **It holds fire from the start.** It turns to an enemy that has noticed nobody but does not shoot, 0 of 6 in 6 s, as when told to hold fire, 0 of 6 | confirmed; the turning one-off |
| Told to fire at will it kills such an enemy at 40 to 120, within 0.5 s, 12 of 12 | confirmed |
| Bit 17 of word 2D4 of its AI record is 1 while it holds fire | confirmed |
| Holding fire, it still shoots **once an enemy has hit the player or the teammate**: 10 of 12 runs, 1.1 to 1.6 s later most often, never before. Control, the teammate far away: 0 of 12 | confirmed |
| It does not join in when the player shoots near or wounds an enemy that does not shoot (16 runs) | one-off |
| Enemies shoot at it: put before one, it is hit after 0.2 to 2.6 s, and answers 2.1 s after it was put there, having to turn by 150 degrees | one-off, 10 runs |
| **Whom it sees**, both games, each AI each frame over those near it, sorted by distance (FTB1 0x08A1DBFC; FTB2's twin near 0x08A886A8): not its own side, nor the dead; within its range and the level's fog; then seen if (1) in its cone: along its view 0 < a ≤ range and aside at most 25 + a tan(half the angle); or (2) not so but in front and going faster than 50 a second; or (3) behind and within 100, where its AI flag 0x2 (+0x284) is set. A ray of sight is then queued, not traced | the reader, from the code (`likely`) |
| Its angle is its profile's (AI +0xF0) times 1.3, at most 90; its range the profile's (+0xEC), at most 1000 or 0.95 of the fog. FTB1's teammate at CHILE_VILLAGE: 60, so 78 degrees, and 760 (fog 800), with the behind flag; its guard 65 degrees, 450, without. FTB2's teammate at MOUNTAIN: 90, so 117 kept to 90, and 650; its enemies 90 and 750 to 800; the flag word was 0 for all, so its behind is not known | the reader, read in the harness (`likely`) |
| FTB1, 30 tests a second: two behind at 93 and 97 seen at every test; one at 185 and 59 degrees off, outside the cone, seen 17 of 30 while it went; one at 163 and 95 degrees never; at 0.1 s nothing at 60 to 68 degrees nor past 760. Nobody was inside the cone to test | one run |
| FTB1's cone edge, a still guard put each test at an angle off the teammate's level view and a distance from its eye (`gen-ordered.ppst`, 1 s a case): 20 degrees at 300 seen 5 of 5; 35 at 400 and 700 (37.8 from the eye) 12 of 12 and 6 of 6; 42 at 700 (44.1) 0 of 15, at 400 2 of 15, both before it was put there; 50 at 400 never. So 39 each side with the 25 at the eye. Its range edge and FTB2's cone were not reached: the game kept the guard's old distance, and FTB2's placement did not take | confirmed for FTB1's angle; the rest as above |
| It fights within 300 (the engage check, FTB1 0x08981558, given 300 by its normal caller; 900 by task 19), checked every 0 to 1 s at random; it fires once it has seen the target 0.1 to 1.1 s | from the code, not timed |
| In the engine (`inSight()`, Rules::mateSight): told to fire at will and not alarmed, it fights only whom it sees by those three rules, within 300 and in the open: Fireteam Bravo 2's cone of 90 with no behind by default (no profile sets the first game's 78 and 100 yet, open-items O66). Once alarmed it turns to the nearest in the open as before, as the game's turned 150 degrees to answer a hit (ours: what lets it is not traced). Test "the first game's sees behind within 100" | ours where said |

### Under fire

Fireteam Bravo 1's teammate keeps a level of how much it is under fire (AI +0x7A8, the AI at character +0xD0), 0 at first. Each
frame its think (0x08987F74) puts a task 19 on top of its tasks when the level is over 1.5, unless 19 or 30 (fighting) is on top
already. That interrupts what is on top: over an ordered use (11), the use's script ends. From the reader's notes
(`answers/task19.md`), from the code and one harness run at CHILE_VILLAGE's generator (`gen-ordered.ppst`), sampled each 0.1 s.

| Finding | Confidence |
|---|---|
| An enemy's shot that passes within 70 adds 2 (1 − d / 70); friends' are not counted (0x0897DC28 from 0x0897AC78). Seen: at 15.0, 34.5 and 18.3, +1.57, +1.01 and +1.48 | likely |
| A shot heard adds 2.5 (from 0x08998084, a test of where it stands against 300 or 125) | guess: what is heard and from where is not known; not built |
| The level falls to about 0.86 of itself a second (3% each 0.2 s) | measured, one run; the code not read |
| The first near shot, at 86.40 s, took it to 1.57, and task 19 was on top in that frame; the level then rose to 37 as shots kept coming, which neither ended nor lengthened the task | likely, one run |
| Task 19 ranks the 8 ways along the grid by how well each lines up with the line to where the shooter was (kept at task +0x58), and goes up to 3 cells along the best, each on the grid, with a node, of a kind other than 0, 8, 9 or 10 (0x08979F08, 0x089A3C00, loop 0x089AA780). No draw, and no test for cover. In the run that was toward the shooter: it went 26 at about 150 degrees with the shooter at 160, 164 then 127 from it | likely |
| It ends 2.5 s after it starts to move (AI +0x460 stamped then), or once the level is 0.75 or less (0x08C40F0C); then the level is 0. In the run: it stood 1.8 s, walked, and the task ended at 90.0 s, 3.6 s after it began, the level still about 7 | likely, one run |
| It did not shoot meanwhile: 13 shots reached anyone's near-shot test from 86.45 to 90.05 s, all the guard's. Its first shot back was at 90.37 s, 8 shots 0.1 s apart, then single ones | one run |
| Fireteam Bravo 2 has the same: a level at AI +0x27C from the same adder, 2.5, 2.0 and 1.5 at 0x08D61B28, its think testing the level over 1.5 and the top task against 0x12 (likely its task 18, its numbers one lower than Fireteam Bravo 1's). Written to 1.6 with no shot behind it, the level was 0 in a frame and nothing was put on top | from the code; not seen working |

In the engine (`accompany()`, `Mind::fire`, `pinned`, `refuge`; Rules::underFire, meant for Fireteam Bravo 1 only, as the second
game's is not seen and its teammate's answering a hit 1.1 to 1.6 s later is; no profile sets it yet, open-items O66): near shots and the fall are the game's; heard shots are
not counted. Over 1.5 it goes at once to the refuge at 15 a second (the run's 26 in about 1.7 s), for 3.5 s at most or until the
level is 0.75, then the level is 0; ours where the game stood 1.8 s first and ends 2.5 s after it moves. Not while it is alarmed,
which stands in for fighting (ours). It does not shoot meanwhile. Test "it goes 3 cells toward the shooter".

### Reloading, and blows

| Finding | Confidence |
|---|---|
| The teammate's magazine of 30 is full again at once when its last round is gone; the next shot came 1.85 s later | one-off: full twice, the time once |
| Put 12 or 15 from an enemy, not holding fire, they strike at once: 223 for 1.65 s. Who is struck is thrown and loses nothing, as by the player ([animations.md](animations.md)), 4 of 4 of two enemies, up to 17 away; another, 23.7 away, was not. The first shot came 2.6 to 3.3 s after the blow, when the enemy was up again | one-off, eighth mission, script not kept |

### Orders

Circle opens the menu. Left twice leads into the left list, down along it, cross gives the order; the menu takes about 2 s of taps of 0.12 s.

| Finding | Confidence |
|---|---|
| The left list: fire at will, hold fire, follow, hold position. Up and down from the middle: move to the crosshairs, cover target; right: what it can throw | from the screen |
| Hold position: it stays, whatever the player does (0 moved, the control 113), in a task of kind 2. Follow brings it back | confirmed |
| Move to the crosshairs (Up): it runs to the point that was under them, 136 to 422 away, and ends within 6 to 20 of it, at 42 to 60 a second at most. Its task is of kind 7 on the way and 2 there (one was still of kind 7 after 16 s, 16 from the point); it stays when the player goes | confirmed, six points |
| That point is three floats at 46C of the player | confirmed as far as it went there |
| Cover target (Down): it stays and turns to that point, off by 3 to 7 degrees; a task of kind 2 | confirmed, six points |
| Deploy (Right twice): a list of what it carries, here a flashbang, a stinger and an M7-A3. It throws at once, for the second one it came a few steps forward first (a task of kind 26), then it follows again | one-off, pictures |
| Deploy in the first mission, from a state of ours with an AT-4 bought (influence written in the emulator): a flashbang went off 2.8 s after the order, near the point under the crosshairs (46C of the player, 123 away), and dazzled the player; the list read FLASHBANG, STINGER, M7-A3 | one-off, pictures; where it lands was not measured more closely |
| What an object offers in that list; for places of satchels see Planting | not measured |

### Planting

Seventh mission, the bridge (BB3C5285), [gameplay-missions.md](gameplay-missions.md). Pictures and samples of nine orders, scripts not kept (one-off).

| Finding | Confidence |
|---|---|
| With the crosshair on a place for a satchel, 15 to 106 away along the ground, Circle opens another menu: up to restrain (5D720EE2 of the texts), down to defuse (D51C07DD), left to operate (5C89E2A5), right to plant a satchel (1EBBBE6F), here the only one that is not grey; no lists. With it 11 away it was the usual menu | one-off, 13 pictures; a charge of the third mission had the usual one, 9 |
| The player is offered it (action 1000) with that point 14 to 36 away, not with 46 or more, nor 11 | one-off |
| Told to, it goes there (a task of kind 10, states 4 and 7), up to 72 from the node, where it is for 1.7 s; from 400 away too | one-off, 6 of 6 |
| Then a task of kind 26: it runs, to about 166 from the node, always the same place, and stays there | one-off, 6 of 6 |
| The countdown on screen begins at 0:09; the objective is done 10.5 s after it has planted | one-off, 3 of 3 |
| The player, in the same mission with the satchel not yet used: the objective is done 12.2 s after the press, which is 1.7 and 10.5 | one-off |
| Bit 18 of word 3C of the object's record in way 2: all 64 of the missions for one player have the text PLANT SATCHEL (5C). In way 11 it is set too, 60, which are the places of charges | confirmed, static, by a listing that was not kept; one-off |
| The crosshair is on such a place if it is on the node at 0C of the record ([actions.md](actions.md)) | likely |

In the engine our teammate, told so from four places 20 to 106 from the bridge, went there and planted each time, 10 from the point aimed at, and ran on to 154 to 166 from the bridge (one-off, a program that was not kept). The script of a place begins 0.6 s after who plants is there, as its own countdown then ends when the game's does: of the 31 places that a test program could plant at, 30 were done 12.2 to 12.9 s after the press (one-off; the bridge at 12.2), and one in VILLA at 2.0, which was not looked into. The teammate does so in the simulation, goes on following afterwards (ours: the mission was over in all runs), and runs 165 off in the direction that is nearest to straight away.

### Helping them up

`tools/harness/watch_gameplay_helping.py`, 6 of 6 claims, at the start of the second mission. They are down by the script command.

| Finding | Confidence |
|---|---|
| Beside a teammate who is down the prompt is action 200, as with the wounded. A tap of Square gives 0.75, four times in a row (five by hand), and the mission is there 30 s later; left alone it is not | confirmed |
| Offered from 6, 14 and 20 (22 by hand) and not from 26 and 30 | confirmed |
| Beside one who lives with less than full health it is action 400, and Square gives full health; with full health there is nothing | confirmed for 0.9, 0.5, 0.2 and 1 |
| The teammate gets up by clip 323, for about 6 s in the stance 25; the player plays 410, for about 4 s, for 400 too | one-off |
| That Square held for 6 s does nothing ([gameplay-missions.md](gameplay-missions.md)) is of holding it | likely |
| Whether the player is so helped, and whether it takes a medkit | not looked at; five times in a row were possible |

In the engine so; a hurt teammate is offered only where nothing else is, and for 4 s the player can do nothing else (both ours).

### On edges, steps and walls

`tools/harness/watch_gameplay_mate_edges.py`, 6 of 6 claims, in the first mission. It builds a step (an upright face and a floor on top) 12 ahead of the
player's start and writes the teammate's place (character + 18). The player's body rests on edges in the air ([gameplay-collision.md](gameplay-collision.md),
"Edges are stood on, in the air"); the teammate's does not.

| Finding | Confidence |
|---|---|
| Put still in the air 0.5 to 5 in front of a desk 5 or 9 high, where a sphere of 6 would rest on its edge, it is on the floor within 1 s. Put 1 or 2 over its top, it stays on the top | confirmed, two runs |
| Following the player, it walks on the floor up to 0.06 to 0.12 from the riser of a step of 5 or 6, and is then on its top at once: it stands on what is right under it | confirmed, three runs for 5, two for 6 |
| It does not go up a step of 7 or 9; it rested 4.9 in front of it, as far as it rests from its place (see Following), not held by the riser | confirmed that it does not go up; why it rests there likely |
| It goes up a step of 6.25 and of 6.5, and not one of 6.6, 6.7 or 6.75: the highest step is 6.5 to within 0.1, the engine's `rules::kClimb` | confirmed for 6.5 and 6.6 (the watch); 6.25, 6.7 and 6.75 one-off |
| A riser that leans back, its face's normal 0.42, 0.5 or 0.6 up (about 65, 60 and 53 degrees), with a floor on top: it goes up neither one of 5 nor one of 6.45, but stays at its foot, within 0.25 of it; upright, the same two are gone up | one-off for each, the watch's step with a leaning face, not in the script |
| A riser 4 high leaning back, in the second disc: with a face normal 0.5, 0.6, 0.7, 0.75 or 0.76 up it stops at its foot (at 0.75 and 0.76 it gets 1.5 and 3.8 up and slides back); from 0.77 to 0.95 up it goes up and follows. The limit, 0.76 to 0.77, fits cos 40 degrees (0.766), where the player starts to slide ([contact.md](contact.md)); that it is the same rule is likely | confirmed, one run each, the reader's riser arena (MOUNTAIN, mission state) |
| Faces 0.643 to 0.766 up, rebuilt from three places of the second disc's missions: 2.2 high at 0.730 it goes up; 2.9 high at 0.744 it gets about 2.3 up and slides back to the foot, trying again for 6 s; 4.3 high at 0.758 it gets 3.6 up and slides back. It slides on them as the player does ([contact.md](contact.md), state 5), so how far it gets depends on the steepness and its speed, not one height | confirmed for the arena, one run each; that it is the player's slide likely; not run at the places themselves |
| A riser 0.64 high is walked up at every normal from 0.5 to 0.95. At normal 0.6, a face 1 high is walked up; 2, 3, 5.5 and 6.5 high stop it: a steep face lower than about 1 to 2 is stepped over | confirmed, one run each, the same arena; the bound between 1 and 2 likely. The first disc likely the same, not run |
| A wall 40 high: it came to 2.35 and 3.94 of it, following a player beyond it | one-off, two starts |
| A slab 3.4 thick and 11 high in the second mission (POPPY_FIELD, -158 -74 -590), whose grid cells are open (kind 4, clearance 4 and 5, read from ISLAND_P's AIMi): following a player who ran east past it, the teammate came to its west face and went along it round its north end, from -163.4 -599.4 to -149.1 -582.1 in a second. In two other runs it went elsewhere after the player stopped. With the player standing it does not move | likely, one run of three, by a script not kept |
| The foot of a rise about 60 degrees steep (faces with ny 0.47 to 0.51) and 15 high on POPPY_FIELD's plateau at 387.5 -38.3 -130.4, where the engine's teammate was left by a fuzzed run with its body pushed 4.8 by the rise. Put there, with the player put at 440 -51.2 -142 and run east for 1.5 s, the teammate first stepped out from the rise to -132.9, 2.5 further from it, within 2 s, then went along its foot east to 486 -132. Put at 377.5 -37.9 -129.7, a little to the west, it went past the same place to 447 -135 within 3 s. Put at 370 -37.9 -128.5 it did not move in 12 s, why not looked at | one-off, three starts, by a script not kept |
| The same step of 6 built 12 ahead in the first mission, the player written along its riser so the teammate follows beside it: it goes up onto the top as it walks along, and is not seen pressed along the riser. Along a wall 40 high it walks 0.66 from the face; put 3.0 to 3.5 in front of the riser with the player still, it steps about 0.8 out | one-off, an ad hoc run with the step of `watch_gameplay_mate_edges.py`, not in a watch script |
| A floor plate with nothing under its edge, h over the ground, the player put on it and walking on, the teammate following from the ground 14 behind: for h of 0.5, 0.6, 1, 2, 3, 5, 6.5, 6.6, 7, 9, 11, 11.25 and 11.5 it is on the plate at the first sample past its edge, in one go; for 11.75, 12 and 14 it walks on under it, and gets onto it only where the ground rises to within about 11.5 of it; for 16 to 30 never. A riser stops the body, a bare edge does not, and it takes the floor over it up to 11.5 | confirmed in the second disc (the disassembly reader's harness run on MOUNTAIN, plates built as in the watch above); the first disc's movement is the same code but for 15 percent, with the same constants: likely |
| A drop of 5, 7.8, 10, 20 or 40 behind the player: it walks off the edge and falls to the ground below | confirmed in the second disc, the same run; likely in the first |
| Written onto a cell of kind 9 with a clearance of 0, beside walkable ones, 7 cells from its own: nothing pushes it off, it does not look for a way from there, but walks without one, about 36 a second, back toward the cell it stood on before, and looks for its way from a walkable cell 2.8 s later. Written onto a walkable cell instead, it looks for its way from there at once | one-off, WATER_RIG (the reader's run); that it walks back to the last walkable cell it was on likely, from the code, which keeps that cell |
| On the ground (the reader's PPSSPP runs, second disc, MOUNTAIN on flat ground at -23.93, the teammate's place written at character + 18). Written 5 over the ground it falls, faster each frame, and lands in 0.25 s. Written 3 to 20 under it, it is on the ground in the first frame with x and z kept. Written 22 to 45 under it, or off the level (x + 4000), its whole place goes back to where it last stood, even a place it was written to 1.5 s before: the ground is looked for within 20 to 22 of a new place, and a place with none is refused | confirmed, one run each |
| It stands on the collision mesh: the grid's height under it, raised or lowered by 96 over 25 cells, changes nothing | confirmed, one run each |
| No jump back to the player: 150 away from a player who stands, it stays for 20 s; from one who walks away it runs after them at about 60 a second, never over 16 in 0.25 s, and stops about 34 from them. No other writer of its place was found | likely; the code was not searched for a jump under other conditions |

Not watched: slopes, on which a body's sphere and the point under it stand at heights that differ a little (0.4 at 20 degrees).

In the engine everyone but the player stands so (`Ground::stand`), goes up a riser within a step at once (`go()` in `sim/ai.cpp`), onto a floor with nothing under its edge up to 11.5 over their feet, going on under its edge until they are past it (test "onto a plate with nothing under its edge"), and off any drop: down one within a step at once, down a higher one falling under the player's gravity of 235, which fits the reader's 0.4, 0.9, 1.5 and 2.1 in successive 0.05 s (test "off a ledge", and "off a drop", "down an edge of 50"), and comes to no nearer than 2.3 of a wall; met at a slant, they go on along it with the part of the step along it, as the player does ([contact.md](contact.md)), round a corner to 2. Who is pushed more than 4, as on the foot of a steep rise, steps out to 4 by at most a step at a time while going along it (test "along the foot of a steep rise"). Who is pushed more than 4 by the riser of a step that is on their way turns onto it and walks at it until over its top (test "along the side of a box"). No one goes up a face that holds nobody (under 0.643 up) by the edge at its top when that top, followed up to the first face that is not steep, is more than 1.5 over their feet (`kSteepStep`, ours within the game's 1 to 2; tests "not up a riser leaning back", "a riser ... high, normal ... up"). Faces 0.643 to 0.766 up are walked up however tall, unlike the game's (O60). Met nearly head on, a wall is gone along to the side it pushes less on, and kept to until nothing pushes (`Mind::aside`, ours), as round a post the grid's cells are wider than (test "round a post on the way"); but not into another wall ahead that way, as at an inside corner where the way leads out along the first (test "out of a corner", ours).

## Friends

`tools/harness/watch_gameplay_friends.py`, 7 of 7 claims with nothing drawn, in the seventh mission (VILLAGE_SP1). A friend (84000000, [people.md](people.md)) and an enemy are put before each other,
the player 25 behind the friend and the teammate far away.

| Finding | Confidence |
|---|---|
| They shoot at each other at 40 and 70, without anybody having done anything: 22 of 24 in 10 s | confirmed |
| At 130 5 of 5, 160 3 of 3, 190 2 of 4, 220 1 of 1, 260 0 of 2, 320 0 of 1: the range is not settled, and beyond 170, the enemies' towards the player | one-off |
| A hit takes half of the health, whoever of the two it is: 40 of 42 losses were 0.5, the other two 1, two hits within 0.05 s or a stronger one (unknown) | confirmed for the half |
| Either wins, the enemy more often: 14 to 7, 3 undecided | confirmed that either does |
| Friends and civilians sleep far from the player and wake near, as enemies do, and are thus of the 8 | confirmed for one of each that they do; that they are of the 8 likely, by the same routine |
| Those with names: specter, jester, killjoy and simple in the eighth mission have C4000000, neither side, and sleep. Woken (PARAM 5) and put 40 or 70 before an enemy, they do nothing in 12 s and nothing is done to them, 6 of 6 | one-off, a script that was not kept |
| Their side written as 84000000, jester and simple shoot the enemy dead, 7 of 7 within 3 s; specter and killjoy do not shoot in 12 s, 0 of 7, and are hit in three. So the side decides, for who shoots at all; what keeps those two from it is unknown | one-off |
| The prisoner there has 04080000 and is wounded. No script that names one of these, or cleangirl of the second mission or the medics of the other village mission, uses TEAM on them; who is meant by a place in a list was not looked at | one-off, static |
| Three of them, left alone beside the player for 3 to 20 s, did nothing | one-off |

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
| 110 | Vector of the places of layers, one in all 77 maps | confirmed |
| 150 | Vector of rows, 12 bytes for each row of z: first x, end x (16 bits each), index of the row's first cell, a word that is zero or unknown | confirmed, and the indices add up to the number of cells in all 77 |

At 64 of a layer is a vector of its cells, 4 bytes each, row after row; its size is that of the number of cells in all 77 (confirmed).
**An earlier version guessed that the cells end where the rows begin. They end 4 to 196 bytes before, so every cell was read 1 to 49 cells off.** Live, 69,525 of 69,608 cells of a map
are in memory as on the disc, read so; read the old way 53,905. Of the 83 others 24 have bit 14 changed, presumably where somebody stands, and 56 went from kind 0 to 10.

A cell's low byte is FF where nobody can stand (confirmed below). Bits 10 to 13 are a kind. In the fifth mission's 69,608 cells: 10 wherever the low byte is FF (44,073), 0 walls (4,464), 1 floor (17,308),
9 (1,599), 11 (63) and 12 (2,101) unknown. Bits 27 to 31 are a clearance: 0 for kinds 0, 9 and 10, 1 or more for 1, 11 and 12 (all cells of that map). The low byte of others is 25 on the flat ground
of that map and 26 to 127 elsewhere, presumably the height (`guess`). 136,576 of 1,089,614 cells are FF. The rest of the bits, the text of a map's name, and the bytes between it and the cells, are unread.

| Finding | Confidence |
|---|---|
| Every character of three missions at its start, and every place of walking guards, is on a cell that is not FF: 117 of 117 characters, 2,800 of 2,800 samples. Random places 11 to 38 of a hundred | confirmed |
| A guard walks at 9.6 units a second. It walks most of the time and stops for 1 to 6 seconds | confirmed for the speed; the stops one-off |
| Standing guards are at the middle of a cell | one-off |
| A guard that has noticed the player runs, 69 units a second at most. After 20 s it is within 30 of them in 7 of 9 runs, and 5 of 8 in another; it varies | confirmed that it is at least half |
| Some first go away, up to 130 units. Stance 42 is seen at that distance (a blow?) | one-off |
| A patrol is not kept to the region its group is named after: it follows a route (*Patrols*). An earlier version had guards who roamed; those go to and fro on routes of 3 to 8 points | confirmed |
| How it finds its way is below. What makes it take cover and throw | unknown |

### Finding the way

`tools/harness/watch_gameplay_paths.py`, 3 of 3 claims, with Vulkan and with nothing drawn, in the fifth mission, by the GOTO order on one enemy that stands still.

| Finding | Confidence |
|---|---|
| GOTO (84) has three routines: start, each frame, end. The start answers 0 if there is no path and a pointer if there is one. The command must keep its memory between frames, or it does nothing | confirmed for the answer |
| There is a path where the cells from here to there are joined by cells with a clearance of 1 or more: right for 700 of 700 goals with the cells read as above; by "not FF" 275 of 400. (359 of 400 with the cells misread, from which an earlier version inferred one more rule) | confirmed |
| It goes the shortest way over those cells, of eight neighbours and without cutting corners: what was walked and what is left add up to the whole, off by 2.1 percent (median of 12 runs); over all cells that are not FF 11.3 percent | confirmed |
| The way starts on the cell right under the one who goes, whatever its clearance; nobody is first moved to a free cell nearby. Where the cell under them or the goal's is of kind 0, 8, 9 or 10 there is no way at all. Every other cell it goes over is of none of those kinds and has a clearance of 1 or more, and nobody stands on it (bit 14 of the cell, set and cleared by the game) | likely, from the code of both discs, which is the same but for where it lies (the disassembly reader, O53); the clearance of 1 for the teammate confirmed in harness runs of both, WATER_RIG (6 of 6 hits) and the first disc's first mission as the teammate set off |
| Of three points of the way in a row the middle one is left out when a line 0.2 wide from the first to the third goes over cells that all pass that test; not where a cell holds a placed object (bit 23) of type 1 or 4, nor of kind 6. The teammate's way is looked for once, as it starts to follow, not every frame | likely, from the code (the reader); that the teammate looks once seen in one run of WATER_RIG |
| Of a level's maps the cell under them is that of the first, if of a kind that is walked and within 0.5 of their feet; else that of the map nearest in height, not of kind 10, up to 10 over the feet, one of a kind that is not walked counting 0.5 further | likely, from the code (the reader) |
| Where a wall holds the teammate on its way, it has a way out of its own beside the way's own re-plans: it steps aside for 0.75 s toward a point 5 away in one of 8 ways, drawn from the game's shared generator and never the last one used, drawing again if it is held at once and has moved less than 0.0625; then it looks for a fresh way to the next point of its way. Where it has not left its cell, it looks for the fresh way without a step aside; it steps aside first where its facing turned about. It gives up where the next point's cell is of kind 0, 8, 9 or 10, or after 15 tries. Held by a wall 300 wide in the second disc's arena: a step aside at 1.07 s, fresh ways at 1.85, 2.60, 3.78, 4.66, 5.77 and 6.95 s, steps aside again at 5.0 and 6.2 s: about one fresh way a second on top of the way's own 1.25 | the times confirmed, one run; the rest likely, from the code (the reader). What sets the turn about is not known |
| What sets the step aside, each frame (0x089F5428): wanted faster than 0.5 a second (char +0x30) while what the frame left of the step after the wall's cut (char +0x390) is under a quarter of it, (left / wanted)² under 0.0625. No timer: one such frame is enough. It needs a next point of the way, and is not tested while AI +0x478 is 7 or bit 15 of AI +0x4B4 is set. At a wall (*The teammate at walls*, [gameplay-collision.md](gameplay-collision.md)) only the sine of the way's angle to the wall is left, so it fires under about 14.5 degrees to the normal and at once head on; at 20 it never does, and the teammate creeps along at 34%. The second, without the step aside, is when the follower marks its cell kind 13 and the next point's cell is more than 2 cells away (0x08A04C64). In the second disc's arena, at 0 and 10 degrees, the first stop at 1.19 s, 5.36 from the wall, began a step aside in the same frame, then a fresh way every 0.6 to 1.1 s, the two in turn | the reader, from the code and a harness run, `likely` |
| In the engine (`rest()`), who goes nowhere falls where nothing within a step holds them and slides down a face too steep to stand on, with friction on all, as the game's teammate and enemies put over one do at once. gameplay-re's watch put the FTB1 teammate 0.3 over CHILE_VILLAGE faces of 0.648, 0.605 and 0.68 up, and it slid to their feet within 1.3 s; the engine's ends within 0.5 of it on all three. On a face too steep for the body to rest on (under 0.643) the feet go on the face's plane, 0 to 0.02 over it, over any floor under it. The reader's harness put an enemy 1.0 over a 0.61 face in FTB2's MOUNTAIN_SP and a guard over a 0.638 face in FTB1's CHILE_VILLAGE: each settled onto the plane in 0.07 s and slid down with its feet on it. FTB1's guard gained 61 a second, squared, as slideDown gives; gameplay-re's fits of an FTB2 guard on four MOUNTAIN_SP faces (ny 0.526, 0.576, 0.61, 0.717; one run each) gained 102.6, 87.7, 78.4 and 37.6 against slideDown's 101.0, 83.8, 71.5 and 29.0, under 10 apart, so the engine uses slideDown for both (likely; a smaller ny term, 222(sin - 0.732 ny), fits within 1.6 but one run per face cannot tell them apart) | the game's teammate and enemies seen, harness (one run each) |
| In the engine (`go()` with `unsticks`, for the teammate; `walk()`; `Mind::stuck`, `sidestep`, `sideways`, `tries`): its step is `sim::probeWall`'s, slid down a face too steep to stand on by `sim::slideDown` with friction on all (both games). A frame that leaves under a quarter of a step wanted faster than 0.5 a second steps aside, then looks for a fresh way; not while it steps aside (ours, for the unknown bit). Tries are forgotten after 2 s with no stall (ours). The kind-13 re-plan is not done: the engine marks no cells. Its draws are of the engine's own stream, as for clips ([animsets.md](animsets.md)): the same odds, not the same ways. Test "head on it stops 4.9 to a step more from the wall" | ours where said |
| In the engine who goes steps aside, to their right first, round who stands in the way (ours; they stopped before). Where walls are less than 8 away on both sides there is no room for that, and they go through who stands or comes the other way, but not through one who goes their way ahead of them (ours; how the game has them pass there was not looked at) | ours |
| The way is dropped when the guard meets a body (state 18), or goes to sleep far from the player | one-off |
| Its goal is a cell of a level's first map. In the villa (seventh mission), of whose second map 218 walkable cells lie over nothing walkable of the first and 665 over walkable ones, six goals of the first kind had no path, given in either map's cells, both for a guard on the first map only and for one where both maps have cells; goals over both had one, given in the first map's cells | one-off, 24 goals, two guards; that the chase of one who fights never uses other maps is not known |
| The other maps of the 14 missions' levels are floors of buildings, bridges and towers over the first: of their walkable cells many lie over walkable cells of the first at about the same height | static, read |

### Doors

Third mission, guards who fight put 30 from a shut door, the player beyond it; script not kept (one-off). Static: the cells of 36 of 44 doors of the third and fourth mission are kind 1, so ways lead through them.

| Finding | Confidence |
|---|---|
| They open it: 13 from it they stop with a task of kind 10, go back to 18, play clip 213 (0.8 s) from 0.5 s on, and the door begins to turn 0.1 s after that; 1.1 to 1.2 s after they came they go on | one-off, 2 of 2 that went to one |
| Two more stayed where they were, and one went another way | one-off |
| Whether those who walk a route, friends and the teammate do so too, and whether they ever shut one | not looked at |

In the engine whoever goes over the grid does so, the teammate too, 14 before a door (they do not go back), where the disc's script of the door is begun 0.6 s later; others wait meanwhile. With a guard on one side of each shut door of the
14 missions and the player on the other, 88 that had a way, 85 were opened and 80 gone through within 10 s (one-off, a program that was not kept). Sides are not told apart but for doors that neither can use.

## Script commands of the AI: MOVE, SETANIMSTATE, EVENT

The game's names, by the CRC-32 in its table of commands ([effects.md](effects.md)): 8C is `ai::MOVE`, 96 `ai::SETANIMSTATE`, 80 `ai::EVENT`.
All three were read in the game's code, then watched in the harness as below; operands are counted from 0. Who they act on is, in all three, found the same way: of the
characters that the script's object has, the one at operand 0's place (0: the first).

**MOVE (8C)**, 10 operands. Operand 9's low four bits are a way of giving the place, and its bits 20 and 40 flags:

| Operand | Meaning |
|---|---|
| 0 | Which of the object's characters |
| 1 to 3 | With way 1: a place in the frame of operand 8's object |
| 7 | With way 1: how far short of that place the character stops, along the line from where it stands |
| 8 | The object of the script whose frame the place is in |
| 9 | Way (1 to 4); 40: the character keeps its own height; 20: set by the game once the order is given, and from then the command waits until the character is there |

The character is sent there and turned toward it. All 840 on the disc are of way 1 with 40, operand 6 -1, operand 7 18, operand 8 1 or FA,
and operands 1 to 3 (0, 0, 0) or (13, 0, 0); operands 4 to 6 are not read in way 1, and ways 2 to 4 were not read.
Confirmed in the seventh mission at the bridge, where one runs (`.harness/gp/movetest.py`, not kept), by changing its words as it ran and reading the
place that it gives the character: with operand 7 at 0 the place was (-735, 440); with the disc's 18 it was 18.0 short of that, toward the character;
another operand 1 gave another place; without flag 40 the height of it changed by a little; and flag 20 was there once the order was given.

**SETANIMSTATE (96)**, 4 operands, sets the stance of a character. Operand 1's low half is the number of the script's symbol that names it; the
game looks that name's hash up in its table of 49 stances, among them `Stand` (1), `Crouch` (2), `Prone` (3) and `Dead` (11) by the CRC-32 of those
words (confirmed: the four hashes are in the table in memory; the other 45 names are not known). Operand 2's low half says which character: 0 the one
of operand 0 as above, 1 by the symbol in its high half, 3 whom the script runs for (the game writes 2 there, with the character's number in operand
2's place, once it has found them, so that it looks only once). Operand 3 was FFFFFFFF in all. On the disc 401 of 419 are (0, symbol,
FFFF0000, FFFFFFFF); in the scripts of the levels it follows the placing of a satchel, with the symbol `Crouch`.
Seen in the harness: as the player placed a satchel in the eleventh mission it ran with (0, 0B, FFFF0000, FFFFFFFF), 0B being that script's symbol
`Crouch`; the player was crouched already, so what it changes was not seen.

**EVENT (80)**, 8 operands, puts an event that the AI can notice at a place:

| Operand | Meaning |
|---|---|
| 0 | Which of the object's characters it is from |
| 1 to 3 | The place; with flag 80000, in the frame of operand 6's object |
| 4 | How far it reaches, with flag 20000 (else a default) |
| 5 | A second number, with flag 40000 (else a default; likely how long it lasts) |
| 6 | The object of the script, with flag 80000 |
| 7 | Low 15 bits: the kind of event; flags 10000, 20000, 40000, 80000 |

On the disc: kind 1 reaching 50 with 0.25, 13 ahead of object FA (163); kind 8 reaching 500 or 1,000 with 5 (82), at object 1. Which kinds are
which was not looked at.
Confirmed at the seventh mission's bridge (`.harness/gp/evtest.py`, not kept), reading the event as the game puts it: kind 1, reach 50, 0.25,
from the first character; with 70 written into operand 4 the reach was 70, and with -30 into operand 3 the place moved 17 along, as the object's
frame there lies along the world's.

## What the engine does of this

`src/sim/ai.cpp`. In a fight they run to a cell 5 to 10 cells away with a clear line to the player by 40 a second, stand 0.75 s, and so on; every 10 s one in four of them stands for 2.5 s instead. They shoot only standing. Awake are the 8 with most points, and only they can be hit; patrols follow the routes, at 9.7 a second with stops of 2 to 3 s:
of 499 enemies in the 14 missions 194 have a route, and 189 of them get on along it in a minute (`disc_people IMAGE`). From the findings above: sight to 170 and 60 degrees, the times until the player is noticed and shot at by distance, hearing (shots to 230, blasts to 70, steps to 17), telling others to 250,
turning round 3 to 6 s after someone fell in view, bursts of shots 0.1 s apart with 1.4 to 4.6 s between. Damage is [weapons.md](weapons.md)'s, of the first weapon of their type.

Ours, where nothing is known: three to five shots in a burst; which shots hit (0.6 of them near to 0.2 at the limit of sight, and 0.6 of that at a run) and where; that one who was alarmed sees the player
to all sides and to 300, and looks for them for 20 s; that all parts of the level can be seen for who is awake, that the far distance is 795 everywhere, that 3 points are needed as what is drawn is not known, that being off the grid does not put anybody to sleep,
and that scripts cannot keep an enemy asleep or awake; that one on patrol stands for 4 s to look at what they heard; heights of eyes and barrels; that somebody who is told or
hears only turns. One who was alarmed and does not see the player runs after them by 69 a second, knowing where they are, on the shortest way over cells with a clearance of 1 or more (`src/sim/ai_way.cpp`, looked for again every half second).
Ours: that of two such cells at random the nearer to the player is taken, and after 4 s on the way another; that without cells they stand and shoot; who does not see the player stops at 30 from them, keep 8 apart, and look for a way of 20,000 cells at most on one map; the way starts on the cell under them, whatever its clearance, and goes over no cell of kind 0, 8, 9 or 10, as above; from a cell of such a kind, onto which ours walk beside walls, there is none, and they walk back without one to where they last stood on a cell that is walked (`Mind::walked`), then look for it from there, as the game's teammate did (test "back to where they stood, and on"); its end is the free cell nearest the goal that no wall is before, up to three cells away (ours). 458 of the 499 enemies in the 14 missions are on a map like that at the start (`disc_people IMAGE`; 448 when the cells were misread);
the others stand where the cell is FF and do not run, and why they stand there is not known. Who fights crouches where it stands, and goes looking at its foe and shooting, as often and well as when it stands (ours), 53 a second ahead and 38 else, by which the disc's blends are shown (those to the sides are the player's, guess; changes are shown by fading the poses, in 0.65 s between standing and crouching and else in the 0.15 s of clips, where the game has clips of its own for some; one that begins during another begins from its end); after the rounds of their weapon it stands still for 1.6 s with clip 128 or 129 (that it stands is ours; the teammate does as well). Within 21 of the player it strikes as above (the player does not reel, and those without a gun do so too, ours; the teammate is struck, friends are not). They never throw or take cover, and shoot at nobody but the player, the teammate and friends. Friends who are armed and of a group do as enemies do, at enemies, with the same sight and times (ours, beyond what *Friends* says: how often they hit, that they see to 170, that one who loses sight of an enemy stays where it is, and that they do not care for what they hear). A hit between the two takes 0.5. In the levels, put as the game's were, they fought in 57 of 57, and the friend won 19 to 36 (one-off, a program that was not kept). Characters with names who are friends do not fight, as in the game where they were looked at; cleangirl of the second mission, the one with a friend's side, and the medics were not.

The teammate follows, takes the player's stance and shoots back as *The teammate* says: 57 from the start, then from 30, 1.35 s after the first hit on either. Ours: the side is always the right one; where
nobody can get to the place they go to the player; they stop to shoot, at the nearest enemy that fights and is in sight to 300, hit 1.5 times as often as enemies do, and hold fire again after 20 s without any; they
lose what the player does, 0.55. Enemies take the nearer one in sight of the player and the teammate. Told to fire at will, they shoot at anybody awake in sight, 0.15 s after they see them; hold fire, follow (which brings them back from anywhere) and hold position do what they say. Sent to the crosshairs they run there by 55 until 10 from it (ours, within what was seen; also that a point up to 1,000 away counts, 3 before what it is on, down on the ground), and stay; where no way leads there they stay where they are. Alone in 13 of the 14 missions, sent 533 times from the start to what is seen all around (one has no place for a teammate in its file), they end within 20 of it 448 times in 30 s, and 21 times are still at it, some where they get no further (`disc_people IMAGE`). Covering they stay and turn to it once. Deploying is not there; being walked into moves nobody; they look where they came to rest.

## How far the AI findings go

They are of one enemy at a time that stands still, in one level, and the same one, as few qualify. What the others do while they are killed
can alarm it: killed nearest first it was alarmed under Vulkan in two tries, and killed in the order of the list not, in all other runs.
A place behind it where it turns though nothing is done is left out of the hearing test, and how many are is reported.

## Wrong turns

- The cells of the grid were placed before the rows, which fitted all 77 maps as no test compared them with the game's memory. Comparing them found it.
- Who sleeps was sought as a distance and a line of sight; it is a count of points with a limit of 8, so no rule for one enemy alone can be right.
- Sight through walls was first tried beside other enemies. They told the watched one, and it "saw" through solid walls, 6 of 8 times.
- The hash table at 09D22870 looks like names by index but is not the one that is used: the teammate's entry there is someone else's.
- Placing a dormant enemy beside the squad gets it shot. It is no subject for tests.
- STANCE with a time of 0 ended at once, and was first taken for having no effect for that reason.
