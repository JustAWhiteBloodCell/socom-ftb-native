# Fireteam Bravo 1: missions, objectives and tasks

Where the first game keeps what [gameplay-missions.md](gameplay-missions.md) finds in FTB2's MSNd: FTB1 has no MSNd. Its survey is
[ftb1.md](ftb1.md). Evidence: the disc extracted with `tools/re/extract.sh IMAGE ftb1`, its ZRDR trees read with the parser of
`tools/re/check_gameplay_zrdr.py`, and counts over every file (one-off scripts, not kept). Static only; nothing of FTB1 was run in PPSSPP.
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

The other claims of `check_gameplay_script.py` hold on FTB1 but one nesting of IF and WHILE in one block of 36,047, not looked at, and the ACTN
entries, whose layout is not FTB2's (0 of 61).

## Not looked at

What MISN and the `vehicles.rdr` MSNv hold in FTB1, whether `valves` gives variables their first values as FTB2's VALV entries do, the AIMm and
ACTN entries, and the 88 UI__ entries of [ftb1.md](ftb1.md).
