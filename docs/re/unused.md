# What is on the disc and not used

FTB2 (UCUS-98645 1.00). Static: `tools/re/check_unused.py DIRECTORY --memory FILE`, no exceptions. FILE is the game's memory, for what only the program refers to: the program is
encrypted on the disc, and was not run for this. Three save states of three missions, decompressed, give the same numbers (one-off): `tail -c +177 STATE.ppst | zstd -dc`.
`--list` prints every find by file, number and hash. No text of the game is given here; pictures were looked at and not kept (one-off).

**What the words mean.** *Not named*: its hash or name is nowhere in the sense of the next section. That is what is `confirmed`, and it is less than *not used*, which is at best
`likely`. What our engine does not run or we have not decoded is not meant by either, nor is what only multiplayer, the online browser or game sharing has (last sections).

## How it was looked for

- **Words**: every 32-bit word of every different entry, of all 393 containers, at multiples of 4. Names are CRC-32s ([animsets.md](animsets.md)).
- **Strings** of all entries but models, levels, clips and the font: whole, word by word, without endings and prefixes, in three cases, as CRC-32.
- **The program**: its strings in the same way, its tables, and **constants that its code puts together from two halves** (`check_unused_refs.py`, 11,855 of them). Hashes are in code in that way:
  534 of the texts that nothing on the disc names are. Control: with a bit changed, 1 of the 1,188 is (confirmed).
- What names something is not followed further, except for sounds. So a thing that only an unused thing names counts as used: the numbers are too low.

## The best finds

| What | Where | Confidence |
|---|---|---|
| **A whole game mode, freeze tag**: its missions, with rules and people, in all 12 multiplayer levels. Not in the list of games, and nothing names the files | 12 files `*TAG.ZDB` | not named: confirmed. That it is freeze tag: by the kind of game and the file of rules that all 12 give, and no other file does: likely |
| **Loading and memory card pictures of SOCOM 3 for the PS2**, 640 wide, two with that game's logo | `RAW/`, 7 files, 3.9 MB | not named: confirmed. What they are: seen (one-off). The same bytes are on FTB1's disc (one-off) |
| **A placeholder for a cutscene**: that word in large 3D letters before a film leader's countdown wheel, with an older copy of a scene's scripts | `AIRPORT_SP/Z3A_C02.ZDB` | not named, the only one of the scenes' files: confirmed. The picture one-off |
| **The list of worlds has 19 directories that are not there**: an E3 demo, an AI test map, a wetland, eight levels of FTB1, five directories for maps that by their titles are of older SOCOM games, and older menus | MSNl in `GLOBAL.ZDB` | confirmed; what they are, from names and FTB1's disc: one-off |
| **About 80 texts about SOCOM 3, FTB1's missions, two E3 missions and PS2 network hardware** | LOCZ | not named, 654 texts: confirmed. The subjects one-off, read |
| **An online search filter editor** and **an online options page**, finished, and one for loading a profile | movies 14D4BDA7, 10D14848, E301E07B | not named: confirmed. Likely unused |
| **A debug switchboard**: six scripts in one mission that set all the variables of the link with the PS2 game on or off | `VILLA_SP/SP.ZDB` | not named: confirmed. What they do: read |
| **41 scripts that only say a line and that nothing starts**, such as about patrols, hostages and uranium | 14 in DAM_SP, 7 in HEROIN_COMPLEX_SP, 6 in FORT_SP, 14 in six others | not named: confirmed. That they say lines: one-off, read |
| **A daylight sky and a ring of mountains** that the first mission's level does not draw, 10 textures | `MOUNTAIN_SP/ISLAND_M.ZDB` | not named: confirmed. That they belong together: seen (one-off) |
| **Skins of three weapons without a model** | `GLOBAL.ZDB`, textures BD08AF5C, F682B6F7, F3F7E615 | not named: confirmed. That they are weapons': seen (one-off) |
| **Clips of villagers** in a file that nothing seems to load | `AUX_VZAN.ZDB`, 22 clips | nothing names the script that loads it: confirmed. Not in memory in 13 states of 11 missions, all four missions with that script among them (one-off): likely unused |
| **1,367 streams that only unnamed sounds have, and 458 that no sound has** | `VAGSTORE.ZAR`, `VAGS_ENG.ZAR` | confirmed as not named. The program builds names too, so many of the first may be used |

## Files

Of the files of `RUN`, 52 are named by nothing on the disc, and of these 31 not by the program either (confirmed): the 12 of the tag game, the 7 of `RAW`, `Z3A_C02`, 9 of sounds,
`COMMERCE_BETA_14.CER` (a second certificate, of a beta by its name; the program names the other), `AUX_SOUN.ZDB` (64 bytes of content). Three of sounds, `P1A_B`, `_L` and `_W`, are not counted: missions name `P1A_CHAR`, the program has `_CHAR`
and the three teammates' names, whose first letters these are (likely).

| Sounds | |
|---|---|
| `BNKSTORE.ZAR`, 25 MB | All 41 banks again, byte for byte (confirmed) |
| `TEST`, `ECHO`, `FX_PSP`, `P1A` | Banks that no mission has. TEST has one test tone, FX_PSP is an older `FX_PSP2` (by names, likely); P1A has samples and no names |
| `*_GS`, four | For game sharing by their names: not decided, as `GSSGAME.DAT` is a program of its own and encrypted |
| `VAGS_` FRN GER ITL JPN KOR SPN | Archives with nothing in them (confirmed). The program names them and five text files of other languages, which are not there |

**The other way about**, named and not there (confirmed unless said): eight files that scripts load, `MOTION_V`, `MOTION_Q` and scenes c01 to c03 of `MOUNTAIN_SP` and `HEROIN_COMPLEX_SP`. The scripts that load the two MOTION files are in
all 27 levels, and nothing names them. Streams of scenes `SND3AC01` to `03`, `SND4AC01`, `SND4BC03`, `SND4BC04` and `SND7AEXT` are there and not named, nor is `SNDE3EXT` (one-off). `OCN_2.ZDB`,
`ROUNDCOM.ZDB` and `RUN/IBSS.TXT` are only names in the program (one-off).

## Levels and missions

MSNl: words 10, 14 and the two that follow the first list are begin and end of 52 worlds of 8C bytes (hash 00, title 08, directory 48, low half of 88 its number) and 174 games of 5C bytes (title 04, file 44, high half of 54
the number of its world) (confirmed by the files that 139 of the 174 lead to; titles not given).

| Finding | Confidence |
|---|---|
| 35 of the 174 have no file. 14 of them are 13 names from `P311` to `P343`, and all 13 are missions on FTB1's disc | confirmed; FTB1 one-off |
| Others: `SP_E3.ZDB` beside the first mission, `E3_SP`, two in `KORUS_SP` (an AI test, by the title), `SP_WETLAND`, `SP_ZHOUSDEN`, six of older games, nine pages of an older menu | confirmed, titles one-off |
| The 13 missions that are made up are listed twice, second with Test in the title | twice: confirmed |
| The 14 missions of the story and `DYNAMIC` for 13 have directories; VILLAGE_SP1 has no such file | confirmed |
| `WATER_RIG_DYN` is a level of its own, used by the made-up mission | listed: confirmed |
| In missions every kind of people, line-up and task is in a group, an area or an objective, and all 119 models of gear are worn by a type. **No unused character was found**; types of characters that no mission names are placeholders without a model | confirmed |
| Three empty MSNd entries: the multiplayer level MP_MOROCCO_MARKET, in three games only | confirmed |
| Hidden nodes of levels that nothing shows: the parts of the supply drop, whose parent is shown. No hidden room or object was found | one-off |

## Scripts and variables

Scripts that no other script, movie, task, object, weapon, clip or constant names, without those that start by themselves and without way 3 ([story.md](story.md)): 214 names, 2,680 copies (confirmed as not named). One could still
be started by a name the program builds. Read:

- `VILLA_SP`: the switchboard, for what comes from and goes to the PS2 game, both ways, on and off. Their own text tells the developer to save.
- `MOUNTAIN_SP`: one of 6,028 bytes that reports on who is dead or not, 20 people. `AIRPORT_SP`: one that puts a character to sleep and says so. `FORT_SP`: four that set off charges.
- 26 in the menus: 14 are empty; three ask for network pages, one tells of a WLAN switch.
- **A test of HUD_POPUP in all 27 levels, whose text is the beginning of a well-known political pamphlet of 1848** (one-off).
- 103 in all levels of one player, 61 of them in multiplayer too: 32 only play a sound, 17 make particles, others show messages or say a line; what asked for them may have gone.
- Six in a multiplayer level's base (`HEROIN_COMPLEX_MP/DEFAULT.ZDB`) make particles around the camera, as weather would (guess).

Variables: 62 are set and never tested, most of them counts per side (killed, restrained, alarmed) and the campaign's equity; 31 are tested and never set; 100 have a starting value and are in no script (all confirmed as not named by anything else).

## Interface and texts

- **Movies**: of 85, the three above are opened by nothing (confirmed). All shapes, texts, buttons and clips of every movie are in a timeline (confirmed), so there are no loose parts. 14D4BDA7 is shown with its own fields for the kind
  of game, score and weapons; its name of a filter may be what the saved filters of the online page once were (guess).
- **Films**: all 15 are named by scripts, the credits and the attract loop among them (one-off).
- **Texts**: 3,956; 1,188 are named by nothing on the disc, 654 of these not by the program (confirmed). A movie's list counts as naming, though the armory's has 600 that none of its fields shows, so the real number may be higher.
  Subjects, one-off, by words in them (they overlap): 81 name SOCOM 3, 107 unlock something, 63 are errors of PS2 hardware, modems and networks,
  68 are older names of headgear and gear, of which the customization entry has others, 36 are spoken lines, 23 an E3 mission about a crashed helicopter and missiles, 36 a harbour mission with chemicals as of FTB1, 19 are placeholders. Two attachments (one for a rifle, one for a submachine gun) are described and not in WEAP.
- `cheats.rdr` in `AUX_ZRDR.ZDB` has 13 patterns of buttons: not to die, ammunition, invisible, an E3 exit, and reports of frames, assets and **VU1, a part of the PS2** (one-off). The program has the file's name and none of the patterns' names. Whether the game heeds any was not tried.
- The program says it is a developer build of 7 October 2006 (one-off).
- Not looked into: which parts of the HUD are never shown. The HUD's model has 58 meshes and the program names it.

## Models, textures, clips, weapons, sounds

- **Models**: of 663 that could be placed, 15 are not named (confirmed): 13 of the 17 of `KEYSTONE.ZDB`, one without a mesh in GLOBAL and the placeholder. The 13 are, seen: a shell, splashes, five parts of muzzle flashes and markers (a chevron, an octahedron). Likely leftovers; the markers could be found by a name that code builds.
- **Textures** of models: 2,029; 67 that no block draws and no entry names, 44 not by the program either (confirmed). 5 are the online browser's, whose font may take them by number. Others seen: skies of three more levels, a keyboard and a screen, leaves, a radiation sign.
- **Clips**: 368; 16 are in no action, 11 of them empty (confirmed). By likely names ([animsets.md](animsets.md)) the others are two of a guard and a throw lying down. `AUX_VZAN.ZDB`: 20 of its 22 are used by actions of ANMS, but nothing seems to load the file.
  Actions could not be told: 281 of 317 have a hash that is nowhere else, as the program takes them by number.
- **Weapons**: 53 and 19 attachments, each has a list, a loadout or the program that gives it (confirmed). So none is cut. 32 of 297 effects are in no weapon's list, and 7 of 39 kinds of ammunition are no weapon's own; launchers under barrels and explosions have those (likely).
- **Sounds**: 7,413 in the list; 2,164 that nothing names and no named one chooses (confirmed). **The program builds names**: it has the formats `SND_%d%d_%s`, so some of these are used. 622 have a file that is not there; 29 of these are asked for (confirmed). 84 of 608 names in banks are in no list.
  Of the 458 streams without a sound 414 are radio speech (`COM_`). The three damaged streams `645_261` to `263` ([sound-list.md](sound-list.md)) are among the others, with `TEST_*` and two for an E3 (`E3_AM_HI`, `_LO`).

## Only for multiplayer, the browser, or sharing

Not unused, and only told apart: the movies of the multiplayer lobby and of its HUD, `AUX_SVO.ZDB` (browser), `GSSGAME.DAT`, `splash_gs` and `hype_gs` (sharing; the program names them), `AUX_MZAN.ZDB`, and the 12 base files of multiplayer levels (`DEFAULT.ZDB`, `PM*.ZDB`), which the list calls a single player game. **Guess**: no menu offers these.

## What could be wrong

- A name that code builds from pieces, an index, a hash read from a server or a save: none is seen here. Absence says *not named*.
- The program in memory is what had been loaded in a mission. The loader (`EBOOT.BIN`) was not, and could name files of `RAW`: but their size, words and logo are the PS2's.
- Constants were taken from code that looks like two halves; a hash from a table built at start would be missed. The word search finds hashes by chance: about 1 in 800 for an unnamed thing, so a few unused things are missed.
- Names of entries that only other unused things have count as used.
- Textures, movies and sounds may be called by strings the search cut in another place.

**Follow-ups, live**: whether `cheats.rdr` does anything; whether the game can start `TAG.ZDB` if the list is changed in memory; what a movie `14D4BDA7` does if a script opens it; whether `COM_` sounds are ever asked for by number.
