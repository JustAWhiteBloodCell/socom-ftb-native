# Fireteam Bravo 1: missions, objectives and tasks

Where the first game keeps what [gameplay-missions.md](gameplay-missions.md) finds in FTB2's MSNd: FTB1 has no MSNd. Its survey is
[ftb1.md](ftb1.md). Evidence: the disc extracted with `tools/re/extract.sh IMAGE ftb1`, its ZRDR trees read with the parser of
`tools/re/check_gameplay_zrdr.py`, and counts over every file (one-off scripts, not kept). Static, but where the player begins, which was seen in PPSSPP.
No text of the game is quoted here.

## Files of a mission

| Finding | Confidence |
|---|---|
| A campaign mission is a file `PNNN.ZDB` in its level's directory, with five more beside it, `PNNN_HE`, `_SAB`, `_SAC`, `_SE` and `_SS`: 14 campaign missions and 70 of these | static, all |
| Each has a MISN entry named as the file (lower case), BANK, AIMm, ZANM and ACTN entries named `mission.rdr`, a MSNv entry named `vehicles.rdr` (FTB2's MSNv holds the characters, [ui-hud.md](ui-hud.md)), and ZRDR trees `mission.rdr` and, in single-player missions, `objective_list.rdr` | static, a campaign mission and its five; the names in all |
| FTB2 has no `objective_list.rdr` at all, and FTB1 no MSNd: the objectives are in that tree | static, all ZRDR names of both discs |

## The objectives: `objective_list.rdr`

A ZRDR tree ([gameplay-zrdr.md](gameplay-zrdr.md)) of one pair: `OBJECTIVES` and a list of objectives, each a list of keys, each key followed by a
list of its values. 84 of the 95 single-player missions have one, and none of the 57 of other kinds. The 14 campaign missions have 6 to 14 objectives;
the 70 others have 3 each, none with a flag below.

| Key | Values | Meaning | In | Confidence |
|---|---|---|---|---|
| `NAME` | a text | What the objective is called | 373 of 373 | static |
| `DESCRIPTION`, `DESCRIPTION2`, `DESCRIPTION3` | a text each | Its description, cut in lines | 327, 34, 4 | static; that they are lines, likely |
| `VALVE` | a name | The variable of the mission whose value says it is done: its CRC-32, of the name as written, is a symbol of the mission's scripts | 373 | confirmed static: 373 of 373 in their file's ZANM; the lower-cased name in only 4 |
| `DISPLAY_VALVE` | a name | A variable of the scripts too; likely whether it is shown | 257 | static for the variable (257 of 257); the meaning a guess |
| `INVALID_VALVE` | a name | Likely a variable that makes it no longer count | 16 | guess |
| `LOCATION` | two numbers | Where it is on the map, in the map's units | 318 | guess, by the values (hundreds to two thousand) |
| `LINE_IDS` | numbers | Likely lines that are said for it | 318 | guess |
| `NAV_POINTS` | | Unknown | 4 | unknown |
| `NO_COMPASS_ICON` | none | It has no mark on the compass | 295 | likely, by the name |
| `ISSECONDARY`, `ISBONUS`, `ISCROSSTALK`, `ISSUB_OBJECTIVE` | none | Its kind, as FTB2's primary, secondary, bonus and crosstalk ones; without any, primary | 49, 50, 18, 49 | likely, by the names and FTB2's kinds |

Two entries may share a `VALVE` with another `DISPLAY_VALVE`: one objective shown at two places (seen once, in a campaign mission).

FTB2's objective variables are, in its first mission, the CRC-32 of a lower-case name (`pobj2`, likewise for the others there); FTB1's are of the
name as written (`POBJ2`). So a reader of names must not lower-case FTB1's (static, as above).

In the engine, `formats::MissionObjectives` reads this tree into `Mission::objectives` (`src/formats/mission_reader.*`).
It takes `VALVE` as the variable, hashed as written, and calls an objective primary when it has none of the four flags,
and bonus when it has `ISBONUS`. Nothing else is read yet: not `DISPLAY_VALVE` or `INVALID_VALVE`, whose meanings are
guesses, and not the texts. All 84 of the disc's lists read (373 objectives, 273 primary, 50 bonus), checked with a
scratch program over the extracted entries.

## Tasks

FTB2's MSNd has tasks under its objectives (kill, take, rescue and so on, [gameplay-missions.md](gameplay-missions.md)). Nothing of the kind was
found in FTB1's entries: the objectives name only their variables, and so the scripts must set them (likely: the variables are there, which
command sets them was not looked at). What can be used is in `mission.rdr`, below.

## `mission.rdr`

The same tree as FTB2's in its first keys (`database_name`, `directory`, `islands`, `game_type`, `zanim_assets`, `aux_loaders`, `mission_text`,
`mission_armory`, all 152), with others in some: `soundbanks`, `reverb` (144), `JUKEBOX` (84), `ia_to_ai_difficulty` (70), `mission_chartypes`
(53), `valves` (48), `actions` (47), `ambient_sounds` (27), `ai_params` (14), `start_pos`, `start_anims`, `assetlibs` (7) and `digital_photo` (4).
FTB2's has `actions` too (51) but not `valves`, `start_anims`, `JUKEBOX` or the rest. `game_type` is SINGLE_PLAYER in 95 and one of five kinds of
multiplayer game in 49 (static).

`actions` lists what the player can use, each with `node`, `valve`, `type`, `range` and `descriptor` (all 341), and `anim` and `bitmap` (327);
types: DEFUSE 273, SWITCH 40, PHOTO 14 and MPBOMB 14, the last with `elevation`, `model` and `model_y_rotation` too (static). `mission_text`
holds the texts of the menus' pages by their variables, as FTB2's.

## Scripts

FTB1's ZANM scripts are FTB2's ([gameplay-script.md](gameplay-script.md)) but for two things. With them, every condition of FTB1 reads as one of
FTB2's commands.

| Finding | Confidence |
|---|---|
| **Commands are numbered otherwise from 54 on.** FTB1's game has 161 commands, FTB2's 172, each with the CRC-32 of its name in a table in memory ([effects.md](effects.md)). 0 to 53 are the same in both; FTB1's 54 to 69 are FTB2's 5C to 71; FTB1's 6A to A0 are FTB2's 73 to A9. FTB2's 54 to 5B, 72, AA and AB are not in FTB1, and FTB1's 4E is its own (FTB2's 4E is another) | confirmed: the table read in memory, FTB1 booted for 10 s, 160 of 161 names found in FTB2's table |
| So VALVE is 5B in FTB1 (63 in FTB2): of FTB1's conditions 5,324 are 5B, none 63 | static, all |
| **WAIT_UNTIL has one word before its conditions**, always 0 (9,674 of 9,674); FTB2's has two, the first how often it looks (300, 400, 500 ...) and the second 0. So FTB1's conditions begin 8 bytes in, FTB2's 12 | confirmed static: all of FTB1's parse so, as commands that use up the WAIT_UNTIL |
| IF, ELSEIF and WHILE are as FTB2's, conditions 8 bytes in (11,067, 2,430 and 6,206 of as many) | static, all |
| How often FTB1 looks again in a WAIT_UNTIL was not looked at (every frame, likely) | guess |
| **INSTATE asks state 17 where FTB2 asks 16, restrained.** FTB1's INSTATE (its 7E) asks 17 hexadecimal 123 times and 16 never. In CHILE_VILLAGE, the block that says a terrorist is secured for questioning, a secondary objective, waits on any of the enemies being in 17; three other blocks wait on the drunk and the two civilians being in it | likely: static, the uses; not watched in the game. The engine asks `Rules::restrainedState`, 16 unless a game's profile says otherwise |
| **INSTATE 11 asks whether the teammate is at what it was ordered to use.** INSTATE without the top bit asks the id of the task on top of the target's AI, true for 0 where it has none (the reader, from the code, likely). In CHILE_VILLAGE the generator's use script (27c5f287) asks 11 of able2, the teammate, before each wave of guards. Watched each second from an order at the generator: the teammate's tasks were 9 before the order (following, likely), 11 above 9 from the order through its 65 s walk, the script started on its arrival at about 70 s, and at about 89 s the 11 went and the script ended with it. The reader: the task ends when that script ends (so its length is the script's waits), and starts it once the teammate faces what it uses | confirmed, PPSSPP, one run; the ending from the code, likely |

The other claims of `check_gameplay_script.py` hold on FTB1 but one nesting of IF and WHILE in one block of 36,047, and the ACTN entries, whose
layout is not FTB2's (0 of 61).

**That block crosses an IF and a WHILE.** In BANG_VILLAGE (P321.ZDB, `mission.rdr`, the block at 781C of its entry) an IF comes, then a WHILE,
then the IF's ENDIF inside the loop, then END_WHILE. The words the game marks them with match each kind apart: the IF and the ENDIF both
carry IF depth 1, the WHILE carries F8, where its END_WHILE is, and the END_WHILE A8, where its WHILE is, as in FTB2. So the IF, false,
goes to its ENDIF in the loop, and the loop runs either way (static, the one block; how the game runs it was not watched). The engine matches
IFs with IFs and WHILEs with WHILEs, and so reads the mission; before, it refused it as commands that do not nest.

The engine's INSTATE of `Rules::usingState` (11 in FTB1's profile; FTB2's is not known, so it is still skipped there) is true of the
teammate from an order to use something until that use's script, which runs for the teammate, ends. At the generator, with `socom_play
--order plant`, the script now sets 4e3791c4, on which guards' own scripts send them off by GOTO; with the team commands run
([gameplay-ai.md](gameplay-ai.md), *Who is awake*) five of them come to the generator.
The teammate stays where it is while that run lasts, not following the player nor put behind them (`accompany()` in `sim/ai.cpp`,
`testStaysAtUse`). In the engine the generator's run lasts 29 s, its own waits (5, 5, 5 and 15 s); in the PPSSPP run the
task lasted about 19 s from the teammate's arrival. Which is so was not resolved: the arrival was read once a second, and whether all
those waits run in the game was not watched.

## Regions

FTB1's maps keep their regions as FTB2's do (records of 20 bytes: a number that is the map in its low 6 bits and the first cell
across and down above, the cells it spans, a name at 10), but at 40 of a map's record, not 50: a map's record has one vector fewer
before them, as its routes are at 74, not 84. Before this the engine read 50 and found no regions in FTB1, so every INREGION of its
scripts was false. FTB1's command 89 is FTB2's 92, INREGION (as above, *Scripts*).

| Finding | Confidence |
|---|---|
| **Regions at 40 of a map**: 171 of the disc's 414 maps have some, 2,739 in all, each with its own map in its number and a name of text; the other 243 have none there | static, all (one-off script) |
| CHILE_VILLAGE's first objective, POBJ1 ("Infiltrate Village"), is set by the mission's main script when the player is in `o_village` (05403F80, x 2540 to 3270, z 1680 to 3000): put there from west of the village, POBJ1 was 1 within 1.5 s; left west of it, 0 after 5 s | confirmed: `tools/harness/watch_ftb1_regions.py`, 6 of 6, from `qa-ftb1-o39-free.ppst` |

The engine reads them at `RegionsLayout::regions`, 40 in FTB1's profile. With it, `socom_play` CHILE_VILLAGE put at (2657, 0,
2445) has POBJ1 1 within 2.5 s, and at its start (1985, -70.5, 2435, the game's place too) 0 after 30 s; without it, never. The
14 missions' scripts report the same problems with and without (`disc_story`). Not compared: the other missions' objectives that
wait on regions.

**Walking to the village.** From `qa-ftb1-o39-free.ppst` (the player at 1985, -70.5, 2435, the engine's start too) the stick held
ahead takes both east up the valley the same way: at 1 s 2039 and 2040 along x, at 4 s (2168, -45, 2461) in both. At 6 s both meet a rock face
nearly head on and stop dead, the game's at (2221.9, -35.8, 2487.5) and the engine's at (2221.9, -35.7, 2487.6), as what a wall
leaves of a step is not gone under 0.1 ([gameplay-collision.md](gameplay-collision.md), *Along a wall*;
`tools/harness/watch_ftb1_rock_face.py`). Turned about by hand in the game and walked west, its player stopped at (2132, -51, 2496),
6.2 from an upright face of material 2 at x 2125.8; the engine was not walked that way.

The way to the village goes round that rock: a search over the level's ground (slopes holding the player, steps under 3,
6 clear of anything else) finds it north along x 2148 to z 2610, then east along z 2664, through the first two guards' route,
into `o_village` at x 2540. Steered to seven points on it by the same rule, the game's player and the engine's both reach
(2590, -11, 2670), the engine's way at most 15.5 from the game's and half of it within 3.1, heights within 1.5. Each point
is reached up to 42 steps (0.7 s) later in the game. Five hints pause the game on the way, the first at (2172, -47, 2660)
when an enemy comes into view; part of a step in which one comes counts as moving, which explains up to 30 steps of that,
not all (`likely`, `tools/harness/compare_ftb1_route.py`, 5 of 5; sim_run has no people).

**The guards on the way.** In PPSSPP, walked so, the player passes the first two guards on their route at about (2340, 2645)
and (2350, 2590) from 9.5 s, and is hit there twice, health 1.0 to 0.92 to 0.85, then walks on into the village; the
guards' word 3C (*Who is awake*) stays 0 all the while, so who walks a route and shoots is not "awake" by that word (one
run, `.harness` script not kept). In `socom_play` with the engine's own sticks for the same points, the player reaches
(2596, -11, 2655) unhurt and the teammate keeps 18 to 35 behind all the way, ending 18 from them: the engine's people 4 and
5 stand at (2165, 2655) and (2185, 2665), asleep by the FTB2 rule (O49), and nobody shoots. **POBJ1 on arrival:** both set it within about a second of the
player crossing x 2540: the game between 0.1 and 1.4 s (read every 0.1 s on the way, then every 0.5 s), the engine
between 0.5 and 1.0 s (`SOCOM_TRACE_VARIABLE=15108ea6`); a second game run was hit three times, to 0.76 (one run each).

**MOROCCO_CONVOY's first steps.** From `ftb1-start-p313.ppst` (the mission's start) the stick held ahead for 14 s, read every
0.5 s, against `socom_play MOROCCO_CONVOY --do 1200,0,1,-` with `SOCOM_TRACE=30` (one run each):

| | Game | Engine |
|---|---|---|
| The player's way | south, bending south-west as the camera turns, to x 4335 at 10 s | the same bend, 2 to 8.5 from the game's at each read; 2 ahead at 0.5 s, 7 ahead from 4 s |
| Where the player ends | (4316.1, -150, 4789.2) | (4316.2, -150, 4789.2) |
| How they get there | 9.4 a second to 11 s, then 3.4 a second along what holds them, there at 14 s | 9.4 a second, then stopped dead at 11.5 s; since it looks ahead along a wall, it too goes on 0.1 a frame slower from x 4325 |
| The teammate starts | after 1.0 s | after 1.0 s |
| The teammate's place at rest | 34 behind the player, at (4350, 4790) | 17 behind, at (4333.4, 4790.3), 2.3 over the ground below as at the start |
| On the way | 5 to 35 behind | 12 to 50 behind |

From 1.5 to 4.0 s the game's teammate reads (3982.4, -187.3, 4830.0), 500 from anyone, then is beside the player again at
4.5 s: the address holds something else while they get up (`guess`). The game's creep along the wall is its look ahead along a wall
([gameplay-collision.md](gameplay-collision.md), *Along a wall*); the engine was 7 ahead from 4 s as its top speed was 65,
the game's 61.79 there; by the weight carried ([gameplay-player.md](gameplay-player.md)) it is now 61.80. At 14 s a
hint paused the game, which eight presses of cross did not end.

## Routes

FTB1's guards patrol by routes, as FTB2's do ([gameplay-ai.md](gameplay-ai.md), *Patrols*); only where a map keeps them differs.
gameplay-ai.md's "FTB1 has no routes" looked at 84 of each map, FTB2's place.

| Finding | Confidence |
|---|---|
| **A map of AIMm has its routes at 74**, a vector of FTB2's 32-byte records: a CRC-32 of a name, 0, -1, -1, then a vector of points of 12 bytes (a cell as in a region's number, tenths of it, a word). 25 of the disc's 414 maps have routes, 191 in all with 1,172 points; the other 389 have an empty vector there | static, all: a one-off scan of every AIMm of the disc with `check_ai_routes.py`'s claims moved to 74, all of which held but the last word's |
| What is at 84 of an FTB1 map, the pairs of words gameplay-ai.md saw, is FTB2's at 94, the vector a point's word numbers into | guess: FTB2's routes are 10 later, and what follows them may be too |
| The last word of a point is FE00 in 951 points; FE59 in 219 (209 in BANG_VILLAGE, 12 in MOROCCO_CONVOY) and FE19 in 2. FTB2's have bits 8 to 15 only, so FTB1's low byte is something of its own | static, all; what it means is unknown |
| **GOTO (7B in FTB1) with flag 20000 walks a route**: the map in bits 18 to 23 and the route's number in bits 24 to 31, as FTB2's 84. 206 GOTOs of the disc have the flag, each naming a route its map has | static, all, the same scan |
| CHILE_VILLAGE's first two guards (P331's scripts B90 and D2C, the engine's people 4 and 5) each loop one GOTO forever: speed 0.3, flags 20001, so route 0 of map 0, `FCC7FBEC`, 16 points from (2205, 2675) by (2350, 2699), (2334, 2622), (2224, 2688), (2159, 2648) and (2152, 2574) round to (2179, 2675) (map 0's low corner is at about 0, 0) | static |
| In PPSSPP they walk it, in its order: 22 s of their places every 0.1 s (`ftb1-o39-free.ppst`, the player still) are a median 2.6 and 4.3 from the route's lines, at 19.4 a second, 0.3 of 65 as in FTB2. The first walks from where it stands to the route's fourth point, up to 28 off it on the way; the second strays up to 29 off for 2 s at the turn after it | one run; why the second strays (round something, or round the first) was not looked at |

**What starts those scripts.** They are of the kind that does not begin when the mission loads (word 4 of the script, low four
bits 2, as 6,205 of the 6,815 scripts of the disc's mission files), and no command or file names them. Their name is the
character's with `_start`: B90's is CRC-32 of `w_patrol1_start` and D2C's of `w_patrol2_start`, the MSNv names of people 4 and 5.

| Finding | Confidence |
|---|---|
| Of 2,054 named characters of the disc's 145 mission files (MSNv), 1,687 have a script named `NAME_start`, and each is of that kind; those without are the player (145), the teammate `able2` (84), hostages and a few others. 1,687 of the 6,205 scripts of that kind are someone's `NAME_start` | static, all: a one-off scan, not kept |
| The game begins them with the mission, each for its character, whom its commands name as "who the script runs for" (0, FFFF): CHILE_VILLAGE's guards walk from the first frame | likely: the guards' GOTO names nobody else, and they walk at once in PPSSPP (one run) |
| FTB2's characters have none (0 of 287) | static, all |

The engine reads routes at 74 for FTB1 (`RegionsLayout`) and begins each named one's `NAME_start` with the mission, for them
(`Mission::Named::script`, `sim::begin`): in CHILE_VILLAGE 43 scripts run where 8 did, and people 4 and 5 have route 0 at 19.5 a
second. They still stand: the engine's FTB2 rule of who is awake (at most 8, by nearness and view, [gameplay-ai.md](gameplay-ai.md))
keeps them asleep, behind others further off but in the player's view. Whether FTB1 has that rule is O49.

**Who is awake.** Each enemy object points at X+18FC (X its points left, as in [weapons.md](weapons.md)) to a record whose
word 3C is 0 for one who is asleep and not 0 (17) for one who is awake; each person has a record of their own (all 32 different in
`ftb1-o39-free.ppst`), and that word moves with nothing else. Read in PPSSPP every 0.25 s over CHILE_VILLAGE's 32 enemy objects, from `ftb1-m1.ppst` (the
mission's first hint, closed with cross every 2 s), and from `ftb1-o39-free.ppst` a few seconds later (one-off scripts,
not kept).

**Correction: a shot wakes them, not nearness.** QA watched the same word in PPSSPP over CHILE_VILLAGE's 32 with and without
firing: with no shot none of the 32 woke; at the player's first shot the 21 within 672 of the player woke and the one at 709 did
not. Every one of FTB1's 26 kinds of ammunition (GLOBAL.ZDB's WEAP, records of 3C bytes) has 700 in the lower half of its word
2C, and the upper half is 1000 in all, meaning unknown; so a shot is heard to 700, its ammunition's lower half of 2C. Where a shot
strikes is heard too, to the top 15 bits of the word 20 (250 for 5.56, the reader's; QA's impact at 250). Whether a suppressor
lessens either is not known: no record differs, so it would be the attachment's (O57). The runs below, that seemed to wake all within about 700 when play went on, came from a shot (likely: QA's
runs, which fire and do not; the edge 672 to 709 as the 692 to 725 below). The engine reads both (`Ammunition::heard` and
`struck`, the Arsenal's for the player's two weapons and each body's gun); who wakes by them is the `ai` side's.

| Finding | Confidence |
|---|---|
| Nobody is awake until play goes on after the first hints; then, in one frame, **everyone within about 700 of the player** on the ground is (by a shot, as above, not by nearness): from the start, the 8 within 692 and none of those from 725 on; with the player put at (3250, -55, 2950) before it, the 10 within 651 but one, and none from 739 on. So between 695 and 725, and not a number of them: FTB2's 8 is not FTB1's | likely: two places, one run each, the edge 692 to 725. The place written before play goes on took: who woke followed it |
| The one within that was not woken, person 19 at 161, is not explained ([gameplay-ai.md](gameplay-ai.md) has one asleep at 151 until the player fired) | one run |
| **Who is awake stays so.** Of those woken at the start none was asleep again over 24 s of walking and turning | one run. A second, the player put 1,300 away after the start, wrote 3 of the 13 copies of the player's place, so the player likely did not move; QA's runs, which write all 13, agree ([gameplay-ai.md](gameplay-ai.md), *Who is awake*) |
| Who is asleep does not walk their route: with the player put 1,070 from the slope guards before the start, they went a few units in the first frames and then stood, as they still did 9 s on; near the player they are woken and walk it | likely: one run each way |
| Who comes within about 700 later wakes within 0.3 s, as at the start (to be looked at again: as above, a shot wakes them): [gameplay-ai.md](gameplay-ai.md), *Who is awake*. A run here that found otherwise wrote 3 of the 13 copies of the player's place after the start, so the player did not move; it is withdrawn | see there |

## Weapons and characters

FTB2 has a CHAR entry in each mission's files (137); FTB1 has one, in GLOBAL.ZDB, of 278,198 bytes (below). Both keep
their weapons in one WEAP entry of GLOBAL.ZDB ([weapons.md](weapons.md)), with the list of weapons at 64 and of attachments at 94 (27 and 13 in
FTB1, 53 and 19 in FTB2), but a record is laid out otherwise:

| FTB1 | FTB2 | What | Confidence |
|---|---|---|---|
| 0 | 194 | The record's own offset | static: 40 of 40 in FTB1, none of them at 194 |
| 4 | 190 | A name's hash, the same as FTB2's for the same weapon | static: 27 weapons have one of FTB2's; it is the CRC-32 of the name at 8 in 14 of 40 |
| 8 | (0C and 4C are keys of texts) | The weapon's name, as the armory lists them | static, examples |
| 18 | 19C | Offset of its parameters, which begin with their own offset | static, 27 of 27 |
| 1C to 28 | 1A0 to 1AC | Four hashes (its model the first) | static, the same values in three weapons of both |
| 15C | 18C | A number | static, the same, three weapons |
| 160 to 174 | 204 to 218 | Six floats | static, the same, three weapons |

| 1C | 1A0 | The weapon's model, a node's hash | static: the same as FTB2's in 24 of 27 |
| 20 | 1A4 | Its sort (as PRIMARY) | static: the same in 26 of 27 |
| 38, 3C | 1E0, 1E4 | Begin and end of its list of points where attachments go | static: 64 points in all, each one of FTB2's for the same weapon |
| 48 | (0C) | What the armory calls it ("ASSAULT RIFLE: ..."), then at 68 its description, written out | static, examples |

A character's items name weapons by the hash at 4, as FTB2's name them by the one at 190 (static: 24 of the 27 weapons are some
character's item). FTB1 writes names out where FTB2 has the hashes of lines of its table of texts, so the engine's weapons have no text
from FTB1.

A point is as FTB2's (32 bytes): its own offset, the number of the attachment in the list at 94, then a position and three angles (static:
13 weapons have FTB2's points, the other 14 some of them, with the same numbers). The other lists of the head hold records with their own
offset at 0 too (static, all):

| List at | Record | FTB1 | FTB2 | What | Confidence |
|---|---|---|---|---|---|
| 84 | Things carried (5: AMMO, DIGITAL CAMERA, BINOCULARS, DETONATOR, EMPTY) | 4 | 190 | Name's hash | static, 5 of 5 FTB2's |
| | | 8, 16 bytes | | The name, written out | static |
| | | 18 | 19C | Model | static: 3 of 5 the same |
| 94 | Attachments (13) | 8 | 190 | Name's hash | static, 12 of 12 that FTB2 has |
| | | C, 16 bytes | | The name, written out | static |
| | | 1C | 19C | Model | static, 10 of 12 the same |
| | | 164 | 1A0 | Sort: launcher, scope, barrel, or 0 for EMPTY, with FTB2's values | static, 10 of 12 the same |
| 74 | Kinds of ammunition (26), of 60 bytes, not 472 | 4 | 190 | Name's hash | static, 26 of 26 |
| | | 18, 1C, 24, 34 | 19C, 1A4, 1B0, 1D0 | Blast, speed, fuse, model | static: 9, 16, 23 and 15 of 26 the same |
| 54 | Magnifications (14), of 12 bytes as FTB2's | | | | static: the same size |

Of a weapon's parameters ([weapons.md](weapons.md)), FTB1's lack one word at C: from C on, FTB1's word at k has the value of FTB2's at
k + 4 for 10 to 24 of the 27 weapons that both have, and at the same place for none (likely: the games' values differ for many weapons, so
not all can match). That holds to the ranges (FTB1's 24 to 2C).

### How FTB1's shots scatter

FTB1 keeps a weapon's cone in a model of its own, not FTB2's. It was measured in PPSSPP in the first mission
(`ftb1-m1.ppst` with the help pages closed, the player crouched with the M4A1), by changing bytes of the weapon's parameters in memory
and watching the cone, then by stopping the emulator where the game reads them. The probes are scratch in `.harness/gp/o39`, not kept,
so what was seen in one run is one-off.

The parameters have three records of 24 bytes from 5C, for standing, crouching and prone: the player crouched used the second (its rest
byte changed the cone, the other two's did not), and the game picks the record by the stance it gives the player, three at most. Offsets
are in the record:

| Byte | What | Confidence |
|---|---|---|
| A | The cone at rest, a quarter of the byte (4: 1.0) | one-off: 4 and 8 gave 1.0 and 2.0 |
| B | The most the cone opens to (25 crouching) | one-off: the game reads it as the limit of the cone; doubling it moved only the first frames of a walk, the rest of a walk used the standing record |
| 7 | A shot adds a quarter of it to the cone (28: 7) | one-off: doubled, the jump of the first shot doubled (from 1.0 to 8 and to 15) |
| 8 | While the cone is below where it is going, it opens by a quarter of this each frame | one-off: 4 gave 1.0 a frame, doubled 2.0 |
| 9 | While it is above, it closes by this much a second | one-off: 52 closed 0.87 a frame; doubled, twice as fast |
| 5 | How fast the view's own swing after a shot comes back, by the same rule | likely: read with the frame's time as the closing rate; not changed in a run |
| 4, 6 | Whole numbers the game reads at a shot for how far the view swings | likely, read only |
| 0 to 3 as a word | Bits 8 to 10, 16 to 18, 19 to 23, 24 to 26 and 27 to 31 are small numbers read at a shot; with the shots fired in a row they make a later shot's kick larger | likely, read only; how much was not settled |
| C, D to 10, 11 to 14 | Read by the game (C signed, in hundredths; 11 to 14 in 255ths), not followed | not known |

Standing and prone were measured the same way, from states saved standing and prone (triangle goes crouched, prone, standing): the M4A1's
standing record is 04 01 41 20 0C 46 2D 20 06 37 04 1F, its prone one 04 02 41 20 08 4B 14 1C 04 1E 04 18. In each, doubling A doubled the
rest, doubling 8 doubled the opening pace, doubling 9 doubled the closing pace, and doubling B moved where a walk levels off as the rule
below gives (the stick's share 0.495 in both, so a prone walk counts as a full move). In prone, doubling 7 doubled a shot's jump (3.25 to
6.75 on the HUD's half-size, a quarter of 7 less one frame's closing). Standing, the shots did not move the cone in that run, so byte 7 of the
standing record is read by the same code but its effect was not seen (one-off for A, 8, 9 and B in both; one-off for 7 prone, likely standing).

Where the cone goes: the most is B, and the cone aims at the rest plus (most − rest) × (half of how much the player moves, plus 0.3 of how
much they turn), each at most 1; it opens towards that at byte 8's pace and closes towards it at byte 9's, never below the rest nor above the
most (likely: from the routine that writes it each frame; the walk's numbers agree to 1% with the standing record, rest 1 and most 31,
reaching 15.85 where the rule gives 16 with the stick at 0.99). There is no wait before it closes, as FTB2's 0.2 s.

**A shot** goes off by an angle of at most 13 degrees × ((1 − the weapon's accuracy) + the float at 20 of the parameters × how far the cone
is from its rest towards its most, 0 to 1), each way, chosen evenly. The weapon's accuracy is a number between bytes 1D and 1E of the
parameters, as 255ths, picked at random between them; the M4A1 has 209 and 209 and 0.22 at 20, so at rest a shot goes off by at most 2.3
degrees (likely: the routine that turns a shot; when stopped there at a shot from rest, the factor was 0.180392, which is 1 − 209/255, and
the cone's part 0). So FTB1's scatter at rest is the weapon's, not the cone's; the cone only adds to it. The 13 degrees is twice a constant
of the program (0.1134 radians).

The cone the HUD draws is 1.75 times this cone, seen through the camera's angle of view (70 degrees); it is drawing only (one-off).

**What the engine reads.** `formats::Weapons004::firearms` reads the parameters at FTB2's places less 4 from C, as above, and before C
at FTB2's: the ammunition's number in the list at 74 is the word at 4 (static: it names the same kind of ammunition by its hash in 26 of
the 27 weapons that both games have) and the damage is the low half of the word at 8, in thousandths (static: the same in 19 of 27). A
kind of ammunition's damage is the low half of the word at 20 of its 60 bytes (static: the same as FTB2's in 24 of 26). The stance records
become `Firearm::Cone` (rest A/4, most B, kick 7/4, opening 8/4 a frame, closing 9 a second), and bytes 1D, 1E and the float at 20 the
weapon's `accuracy` and `wander`; read so, the M4A1's three records give the bytes above. `sim::AccuracyScatter` is the model of this
section. Its opening pace takes a frame as 1/60 s (guess: the probes stepped the emulator by 1/60 s, and how many of the game's
frames that is was not settled). Not read, as not known: which kind of ammunition dazzles, scopes, the view's swing (bytes 4 to 6), the
kick of shots in a row and bytes C to 14.

## Magazines

A weapon of the game is a list of magazines, each a count of rounds, and the place of the loaded one among them. The SEALs'
two weapons begin with twice the magazines of their record (the low 15 bits of parameter 0C, as above), the loaded one among
them: the M4A1's 5 make 10 of 30, a second weapon's 2 make 4. The enemies' keep their record's. A record with bit 31 of 0C set
would keep its own; none of FTB1's 27 has it. A reload loads the full one before the loaded one and keeps the one taken out with
what is left in it, so the list stays as long, and the HUD's count is the list's length, 10 and not 9.

| Finding | Confidence |
|---|---|
| The rifle's list in `qa-ftb1-o39-free.ppst` is 10 magazines, nine of 30 and the loaded last with 25; three shots leave it 22; a reload loads the ninth, full, and the 22 stays in the tenth (`tools/harness/watch_combat_magazines_ftb1.py`, the weapon object at 09B75310: the list's begin and end at 4 and 8, a word each, the loaded one's place at 14) | confirmed: 7 of 7 |
| The count is twice the record's for the SEALs' first weapon and first second weapon; enemies' rifles got 4, their record's; a flag of the item can make it 1 | likely: the reader, from the code and a run of a mission restart |
| The HUD's 10 is before and after a reload, as the list's length | likely: PPSSPP's frames of CHILE_VILLAGE (25/30, 22/30, 30/30, each with 10), one run |
| At the very start of a mission the list is full: not read, the state above is in play | not looked at |

The engine gives the player's two weapons `Rules::loadout` times the record's magazines, the loaded one among them (1 by
default, as FTB2's; 2 in FTB1's profile), and keeps the rest as a count of rounds as for FTB2 (`sim::arsenal`, `sim::arm`). So after one reload it has the
game's rounds; it does not keep part-used magazines apart, and its HUD shows the rest, 9, not the list's 10 (O58).



FTB1's ACTN entries ([actions.md](actions.md)) have FTB2's head and list of offsets (61 of 61), but records of 116 bytes, not 100: all 440 of
them are so, one after another to the end of the entry (static).

| FTB1 | FTB2 | What | Confidence |
|---|---|---|---|
| 0 | 0 | A class marker, one value in all (84B474; FTB2's is 9007B8) | static, 440 of 440 |
| 8 | 8 | Hash of the node it is about | static, never 0 in FTB1 |
| 50 | 58 | Its low half is the record's number in some (134 of 440; FTB2's in most) | static |
| 54, 32 bytes | 5C, a hash | What it says it does: in FTB1 the words themselves, ended by zeros; FTB2 has the hash of a line of its table of texts | static, 440 of 440 |

Between 8 and 50 the words do not lie where FTB2's do; some of FTB1's look like addresses of the game's memory left in the file (0853.... and
084F....) or the ends of names. Not mapped.

## Who is in a mission: MSNv

FTB1's MSNv (named `vehicles.rdr`, one in each mission's file) has FTB2's head, the records from 14 to the end at word 4 ([ui-hud.md](ui-hud.md)),
but records of 1A0 bytes, not 1BC: all 153 entries are whole numbers of them, 2,060 records (static). A record has its name at 0 and then,
where FTB2 has 8 bytes, the callsign as text, 32 bytes at 20:

| FTB1 | FTB2 | What | Confidence |
|---|---|---|---|
| 0 | 0 | Name, 32 bytes | static |
| 20, 32 bytes | (a hash at 20) | The callsign, as text | static, 2,060 of 2,060 |
| 40 | 24 | The type of character: the name of one of GLOBAL.ZDB's characters | static: 570 of the 570 records of the campaign's files |
| 48, 4C | 30, 34 | 1 and 1 in the first records of a mission | static, examples |
| 50, 16 bytes | 38 | Name of a place of the mission's AIMm, or none | static, 2,060; the places below |
| 60 to 68 | 48 to 50 | A position, 0 for those with a place | static: floats in range in 2,060 |
| 6C | 54 | The way they look, 0 to 7, eighths of a turn from -z to the right as FTB2's | likely: in the first mission 2 for both, and both faced +x |
| 154 | 13C | Whose side they are on, and their teams: one bit for each, counted by `aiteam_NN` (*Team counts, and who lives*). 40000020 in 1,280, 80000006 in 235, others | sides likely, by the values, which are FTB2's kind; teams confirmed |
| 160 on | 148 on | The same floats (0.8, 0.6, 1, 400, 60, 70) in the first two records of a mission of each | static, examples |

FTB1's record is 1C bytes shorter in all, so it lacks 34 bytes after these; where was not looked at.

**The team is the first two records**: `player` at the place `s_able1` and `able2` (LONESTAR) at `s_able2`, in all 14 campaign missions
(static). FTB2 has four records for the two teams, its teammate the third. The engine reads these records with `formats::NamedMsnv1a0`,
whose `team()` says so (`src/formats/mission_reader.*`).

**No choice of teammate.** FTB2's disc names its team screen's variable `gv_Sidekick` 118 times in its raw bytes; FTB1's disc not once,
so FTB1 has no such variable and the teammate is always the second record (likely: a search of the whole image, where a compressed file
would hide it; no team screen was looked for in the game). `Mission::Team::choices` carries it, 3 for FTB2 and 0 for FTB1, and
`Library::teammate` takes the mate where it is 0.

## Team counts, and who lives

The game keeps script variables of its own that no script sets and no file of the disc names but the scripts' tables of symbols:

- `aiteam_00` to `aiteam_31` (a format string of that shape is in the game's memory, and the CRC-32 of each name is the hash the
  scripts use). Each counts the named people of the mission whose word at 154 of their MSNv record has bit NN, friends (bit 31) also in
  team 26; a death takes one off each team the dead was in.
- `NAME_valve_alive` for each named person, NAME their name in the MSNv record: 1 while they live, 0 once they die.

| Finding | Confidence |
|---|---|
| At the start of CHILE_VILLAGE each of the 32 is the number of named with its bit: team 8 is 7 (`churchpatrol` and six others), team 30, which every enemy has, 35, and so on | confirmed: `tools/harness/watch_ftb1_teams.py` (10 of 10 claims, `ftb1-second.ppst`) |
| **Team 26 counts friends.** It is 5 there though no named person has bit 26: as many as have bit 31 (the two of the team and the three civilians), as the engine already gives friends that bit (`kWithFriends`) | confirmed: the same script; one mission |
| Each of the 37 named there has its `NAME_valve_alive`, 1, also those no script reads | confirmed: the same script |
| One enemy shot dead (the first enemy object, `w_patrol1`, of team 5): team 5 goes from 2 to 1 and team 30 from 35 to 34 within half a second, and `w_patrol1_valve_alive` to 0; nothing else changes | confirmed: the same script |
| In memory each is a record of FTB2's kind ([gameplay-script.md](gameplay-script.md)), the hash then a word whose top byte is 1 and whose low 16 bits are the value. Its second byte is 2 but in teams 0 and 8 (1); the mission's own variables have 2 as well, so it is not a mark of the game's | static, two states |
| In CHILE_RAIL (`.harness/states/ftb1-rail.ppst`, made as *Another mission in PPSSPP* below with p334's record, 090D8FA4) the three such variables its scripts read that are not teams, `vargas_valve_alive` and two of the warehouse's, are 1 at the start and 20 s on | one run |
| Whether restraining somebody changes either was not watched in FTB1 (FTB2: below), nor whether one helped up is put back | not looked at |
| **Scripts wait on them.** 115 conditions in 13 of the 14 campaign missions read a team, 90 of them whether it is 0: a group has been dealt with. 102 `NAME_valve_alive` are read in 10 of them | static, all |
| FTB2's scripts name three of the teams (0, 8 and 21), in 15 files each, and of the `NAME_valve_alive` only `player_valve_alive`, read three times by the script of every level that tells why the mission failed (9DDAC750, [story.md](story.md)) | static, the hashes |

**FTB2 keeps both too**, watched in POPPY_FIELD_SP (`tools/harness/watch_ftb2_teams.py`, `mission2.ppst`: 13 of 13 claims). There the
word after the hash has 09 or 0A as its top byte, not 1.

| Finding | Confidence |
|---|---|
| At the start each of the 32 teams is how many of the mission's 36 people (the player, the teammate, the named, and those of groups) have its bit in their side, the word at D8 of their object. The teammate's and friends' bit 26 is in that word already | confirmed: the script |
| `NAME_valve_alive` is there, 1, for the player and the named who are not of the teams (three enemies and a civilian), and not for the other three of the teams | confirmed: the script |
| The 26 enemies killed: each team has as many fewer as of them had its bit, and the three named enemies' `NAME_valve_alive` are 0 | confirmed: the script |
| **Restraining changes neither at once.** Four villagers restrained: their side went from D4000000 to 94000000 (bit 30, every enemy's, cleared), and no team or `NAME_valve_alive` changed in the next 4 s each, nor in 10 s more | confirmed: the script; 10 s in one run |
| **A death counts them anew.** When the teammate was then killed, within 0.2 s every team became how many of the living have its bit in their side at that time: the teammate's teams one fewer, and team 30 three fewer more, the four restrained (7 to 3). With nobody restrained, the same death changed the teammate's teams alone | confirmed: the script; the other, one run |
| The player killed: each of the player's teams (84100006) one fewer, and `player_valve_alive` 0 | confirmed: the script |
| The one person with bit 25 there, counted by team 25, was the target of the level's VIP groups (`gr_VIP_A01_Dyn_0`), 42000000; its death took team 25 to 0 | one-off |

**In the engine.** `sim::begin` sets the 32 counts from the player's record, the teammate's record and the side of everybody else, and
each `Mission::Named::alive` (read as NAME_valve_alive by FTB1's reader, 0 in FTB2's) of the player and of those who are there to 1;
`note` takes the newly dead off their teams and sets theirs to 0. Before, it kept neither, so they read 0, and a script waiting for a
group to be gone, or for someone to die, went on at once: with the player standing still 60 s (`disc_story`), nine missions marked
objectives done (after a941b16); with the teams kept, CHILE_RAIL alone, two, as TOPDOG is neutralized when he is restrained or
`vargas_valve_alive` is 0, and the warehouse is secure when teams 9, 13 and 15 are gone and two guards of its level two dead. With both,
none (all 14).

The engine does these three as the game (`sim::note`, `sim::populate`, with tests): the player's death, once, sets their own
`player_valve_alive` to 0 and takes them off their teams; every death counts each team anew from the living as their sides then are;
and the target of a group whose name begins `gr_VIP_` gets 40000000 with bit 25, 42000000, so team 25 counts it. That the prefix
names the VIP groups of every mission is a guess from POPPY's one target; FTB1 was not watched (O50).

## Where the player begins

The mission's AIMm has FTB2's layout of maps and places ([gameplay-missions.md](gameplay-missions.md)): FTB2's reading of its places gives,
in each of the 14 campaign missions, places `s_able1` and `s_able2` 10 to 70 apart (static). In the first mission (CHILE_VILLAGE, P331) they are
at (1985, -70.7, 2435) and (1985, -70.4, 2455). At the start of that mission, before anything moved (`.harness/states/ftb1-m1.ppst`, the first
hint on screen), the game had a node at (1984.99, -70.52, 2435.0) and another at (1984.99, -70.28, 2455.0), each turned to face +x, the
teammate's bones around the second, and the camera 18 behind and 13 over the first; walked forward with the stick, the player went +x
(confirmed for this mission, one run, `.harness/gp/ftb1pos*.py`, not kept). The heights are the ground's, not the place's. No script places
`player` with FTB2's commands 15 and 16, and no word of the mission's files holds those coordinates: the place is the start (likely for the
other 13 missions, by their records). So the player begins at the place their MSNv record names, as FTB2's named people do.

## Characters: CHAR

FTB1 has one CHAR, in GLOBAL.ZDB, for the whole game ([characters.md](characters.md); FTB2 has one in each mission's files). Its head is
shorter: characters at 18 (FTB2 24), gear at 2C (FTB2 38), and at 40 and 44 the tail and its size, to the entry's end; there is no third
vector and no mounts. It has 252 characters of 3C0 bytes (FTB2's are 4D4), each with its own place at 3BC, and 4 pieces of gear of 2C bytes
(FTB2's are 24). The engine reads it with `formats::Characters3c0` (all 252 and the 4 read, a scratch program over the entry).

A character's vectors are FTB2's, 6C earlier, without FTB2's last (340, empty in all of FTB2's):

| FTB1 | FTB2 | What | Confidence |
|---|---|---|---|
| 0 | 0 | Name | static, 251 different |
| 4 | 4 | Model: an object of the mission's VCOMMON file | static: of the first mission's file, 41 characters |
| 258 | 2C4 | Vector of a hash and 150.0 in 122, empty in 130 (FTB2's is empty in all) | static; meaning unknown |
| 26C | 2D8 | Vector of textures in pairs: empty in all | static |
| 280 | 2EC | Vector of one name | static, 252 |
| 294 | 300 | Weapons and attachments: 640 of 1,476 are names of the WEAP's lists, 440 the hash of `test` | static |
| 2C0 | 32C | Numbers of gear, 0 or one | static |
| 338 | 3B8 | Its own part of concealment: 0.5 in 186, 0.7, 0.8 and 0.9 in the rest | likely, by FTB2's place less the 80 the missing vector takes |
| 340, 6 floats | 40C | Points of the body, as FTB2's | static: the 5 characters of both games' names have FTB2's numbers |
| 358, 6 floats | 424 | Armour, as FTB2's | static, by the place: 18 after the points, as in FTB2 |
| 370, 6 floats | | The points again, the same in all 252 | static |

A piece of gear has its place on a bone in itself, where FTB2's names a mount: at 4 the hash of a bone (two of them are bones of the
animations), at 8 a name, at C its model (the one that was found is an object of GLOBAL.ZDB), at 10 a position and three angles, at 28 its own
place (static, 4 of 4; name and model likely). The engine gives each a mount of its own name.

## The level's MISN

FTB1's MISN entries (152, 795 to 2,683 bytes) have another head than FTB2's: word 44 does not lead to the level's part of concealment
([characters.md](characters.md)), and no offset of the head leads to a number between 0.35 and 0.7 (static, all). FTB2's float 10 at 58 is at 48
in FTB1. Whether FTB1's levels have a concealment of their own was not found.

## Each campaign mission in the engine

Each of the 14 run in `socom_play IMAGE LEVEL --no-hud --no-sound --do 300,0,0,- --picture`, with what the mission gives the player,
5 s with the stick at rest, and the picture looked at (2026-12-06, after e7caf7f and 6a413dd). People are the others the engine placed.
"Looks right" is at a glance; at the start all were compared with PPSSPP (*Both of the team begin crouched* below): CHILE_VILLAGE and MOROCCO_CONVOY by places, the other 12 by pictures.

| Mission | Level | People | At 300 steps | State |
|---|---|---|---|---|
| P311 | MOROCCO_VILLAGE | 26 | the player on a path by houses at night, the teammate beside | looks right |
| P312 | MOROCCO_GRAND | 25 | its opening scene: the camera over the walls, the mission's clock still at tick 1; at step 1 the player is in an alley | **as the game** in length: in PPSSPP, begun by the record swap with nothing pressed after deploying, the talk on the balcony goes on for 70 to 75 s (a picture each 5 s), then the player is in the alley; the engine's scene script moves for 10 s and then waits 63 s (WAIT 63.0), so it ends at 73 s, in the same alley, crouched (one run each). Cross ends it in both |
| P313 | MOROCCO_CONVOY | 33 | both on a bare dune at -150 before a dark slope, the teammate 2.3 over the ground below | **as the game**: in PPSSPP the player begins at (4482.40, -150.00, 4940.01) and LONESTAR at (4492.40, -150.00, 4920.01), facing -z, as in the engine, on the same dune before the same slope (confirmed, one run; how below) |
| P314 | MOROCCO_CASBAH | 18 | by a wall with a lamp, night | looks right. The armory's charge (`satchel01_a`, its record in ACTN and `actions`) is offered to the player 9.6 before it, facing it, and taken by the button to act (`SOCOM_TRACE`, offer 5 then 0; one run); what comes of it was not compared with the game |
| P321 | BANG_VILLAGE | 28 | a jungle path, the teammate ahead | looks right; it was refused, as one block crosses an IF and a WHILE (*Scripts*), until 6a413dd |
| P322 | BANG_CHEMICAL | 30 | a jungle path by a cliff, the teammate 2.7 over the ground below | looks right |
| P323 | BANG_BUNKER | 31 | a dune by the sea, a bunker ahead | looks right; it was refused, as a motion key of 1/30 s has a cubic power over a million ([scenes.md](scenes.md)), until e7caf7f |
| P331 | CHILE_VILLAGE | 36 | the valley of the start, the teammate's rifle beside | the start as the game's; past it two differences, below: its first two guards walk toward the player and shoot, where the engine's stand |
| P332 | CHILE_HUNTING | 43 | a sandy pass, the teammate and two others ahead | looks right |
| P333 | CHILE_RESCUE | 53 | a lit tunnel | looks right |
| P334 | CHILE_RAIL | 41 | a wall over the rails, a tower behind | looks right |
| P341 | POLAND_DOCK | 39 | a quay at night, cranes and a ship | looks right |
| P342 | POLAND_MINE | 31 | the mouth of a mine, a crate | looks right |
| P343 | POLAND_MILK | 40 | a road at night, trees | looks right |

**Both of the team begin crouched.** The other 12 missions were begun in PPSSPP too, by the record swap below (the same menu steps for
each, about 20 s from the main menu past the briefing, nothing pressed in the mission), and their pictures set beside the engine's at
600 steps: the same place, way and scenery in all, but in all 12 the HUD's sign of the player's stance is the crouching one, and the
teammate kneels beside them; in the engine both stood. In MOROCCO_CONVOY (`ftb1-convoy-d.ppst`, a few seconds in) the teammate
stands at first and kneels within 1 s; with the player then made to lie, stand and crouch (triangle, 4 s each) the teammate stood and
knelt again with them, and stayed kneeling while the player lay (likely: 12 of 12 pictures; the teammate one run, pictures only, scripts
not kept). FTB2's player begins crouched as well ([gameplay-state.md](gameplay-state.md)). The engine begins a mission so for both games
(`sim::beginMission`); its teammate takes the player's stance at rest as FTB2's does ([gameplay-ai.md](gameplay-ai.md)), and kneels.
Not compared: whether FTB1's teammate ever lies.

**CHILE_VILLAGE past the start.** The player walks ahead 3.3 s and waits, in PPSSPP (`ftb1-o39-free.ppst`, hints closed with cross as
they come, `watch_combat_ftb1.py`) and in the engine (`--do 198,0,1,- --do 2400,0,0,-`, with `SOCOM_TRACE=60 SOCOM_TRACE_NEAR=450`,
which print the player and everybody within 450 every 60 steps). Both stop near (2140, -49, 2453).

| | PPSSPP | Engine | Confidence |
|---|---|---|---|
| The two guards on the slope north of the start (the game's first two enemy objects, the engine's people 4 and 5) | walk: from (2307, 2669) and (2343, 2651) to (2169, 2522) and (2154, 2563) in some 20 s, then stand, 76 and 112 from the player, and later come to about 55 and 70 | stand where the mission puts them, (2165, 2655) and (2185, 2665), 200 away, their backs to the start, for the 43 s | likely, one run each. They walk route 0 of their map; the engine gives it to them, but keeps them asleep (*Routes*, O49) |
| What they then do | the second shoots the player twice in 0.1 s, from about 70 (*Fireteam Bravo 1: what a hit does* in [weapons.md](weapons.md)) | nothing: they never see the player there | one run |
| With the player put before them, 30 to 40 off (`--at`) | not tried | they notice within 1 s and kill the player within 10 s; the player's first second loses 0.21 of health, where the game's two hits took 0.15 | one run; how much a hit takes is O47 |

**Another mission in PPSSPP**: a new campaign begins with the record of `missionlist.rdr` ([ftb1.md](ftb1.md)) whose file is `p331.zdb`.
With the 20 bytes from that file name (file and word) written over by another record's in RAM at the main menu (`ftb1-main.ppst`; p331's at
090D8E9C, p313's at 090D8BDC), Campaign, New Campaign, its two popups and the intro skipped load that mission: P313's briefing, and its deploy
put the player in MOROCCO_CONVOY (`.harness/states/ftb1-convoy-d.ppst`, a few seconds in; the drive was a scratch script, not kept).

In no picture is the player falling or under the level; in the two also run for one step their place was the same after 300. Not looked at: whether the enemies are where the game has
them, and anything after the first 5 s.

## Not looked at

The rest of FTB1's characters (between 8 and 258, and after 388) and of its MISN, whether `valves` gives variables their first values as FTB2's
VALV entries do, the rest of the AIMm and the ACTN entries, and the 88 UI__ entries, which [ftb1.md](ftb1.md) has.
