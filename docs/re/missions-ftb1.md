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

## Not looked at

What MISN and the `vehicles.rdr` MSNv hold in FTB1, whether `valves` gives variables their first values as FTB2's VALV entries do, the AIMm and
ACTN entries, and the 88 UI__ entries of [ftb1.md](ftb1.md).
