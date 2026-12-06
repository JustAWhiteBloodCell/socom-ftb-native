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

The other claims of `check_gameplay_script.py` hold on FTB1 but one nesting of IF and WHILE in one block of 36,047, not looked at, and the ACTN
entries, whose layout is not FTB2's (0 of 61).

## Weapons and characters

FTB2 has a CHAR entry in each mission's files (137); FTB1 has one, in GLOBAL.ZDB, of 278,198 bytes, which was not looked at further. Both keep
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

Of the parameters ([weapons.md](weapons.md)), FTB1's lack one word at C: from C on, FTB1's word at k has the value of FTB2's at k + 4 for 10
to 24 of the 27 weapons that both have, and at the same place for none (likely: the games' values differ for many weapons, so not all can
match). The rest of a record, lists that follow the parameters, lies in other places in each weapon and was not mapped.

## Things to use: ACTN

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
where FTB2 has 8 bytes, the callsign as text, 32 bytes at 20; so what follows is 18 bytes further on than in FTB2:

| FTB1 | FTB2 | What | Confidence |
|---|---|---|---|
| 0 | 0 | Name, 32 bytes | static |
| 20, 32 bytes | (a hash at 20) | The callsign, as text | static, 2,060 of 2,060 |
| 48, 4C | 30, 34 | 1 and 1 in the first records of a mission | static, examples |
| 50, 16 bytes | 38 | Name of a place, or none | static, 2,060 |
| 60 to 68 | 48 to 50 | A position | static: floats in range in 2,060 |
| 6C | 54 | The way they look, 0 to 7 | static, 2,060 |
| 154 | 13C | Whose side they are on: 40000020 in 1,280, 80000006 in 235, others | likely, by the values, which are FTB2's kind |
| 160 on | 148 on | The same floats (0.8, 0.6, 1, 400, 60, 70) in the first two records of a mission of each | static, examples |

FTB1's record is 1C bytes shorter in all, so it lacks 34 bytes after these; where was not looked at.

## The level's MISN

FTB1's MISN entries (152, 795 to 2,683 bytes) have another head than FTB2's: word 44 does not lead to the level's part of concealment
([characters.md](characters.md)), and no offset of the head leads to a number between 0.35 and 0.7 (static, all). FTB2's float 10 at 58 is at 48
in FTB1. Whether FTB1's levels have a concealment of their own was not found.

## Characters: CHAR

FTB1 has one CHAR, in GLOBAL.ZDB, for the whole game ([characters.md](characters.md); FTB2 has one in each mission's files). Its head has FTB2's
vectors, each ending in its own offset, but C bytes earlier: characters at 18 (FTB2 24), gear at 2C (FTB2 38). It has 252 characters of 3C0 bytes,
one after another (251 of 251; FTB2's are 4D4), each beginning with a hash, and 4 records of gear of 2C bytes (FTB2's are 24). Their fields were not
mapped (static).

## Not looked at

The fields of FTB1's characters and the rest of its MISN, whether `valves` gives variables their first values as FTB2's VALV entries do, the AIMm and
ACTN entries, and the 88 UI__ entries, which [ftb1.md](ftb1.md) has.
