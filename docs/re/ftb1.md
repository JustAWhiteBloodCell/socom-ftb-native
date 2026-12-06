# Fireteam Bravo 1: what our readers take

FTB1, the USA disc (504 files). A survey of what the engine's readers and the checkers of `tools/re/` make of it, against FTB2
([disc-ftb2.md](disc-ftb2.md)). Evidence: the disc extracted with `tools/re/extract.sh IMAGE ftb1`, the checkers run on it, `disc_models`
on the image, and the probes `.harness/census.py` (entry types) and `.harness/ftb1mesh.py` (meshes). Static only; nothing of FTB1 was run in PPSSPP.

## Files

| Kind | FTB1 files | FTB1 bytes | FTB2 files | Confidence |
|---|---|---|---|---|
| zdb | 407 | 193,098,560 | 393 | confirmed: `check_zdb.py ftb1 16` holds for all 407 |
| zar | 9 | 194,947,200 | 9 | confirmed: `check_zar.py` holds for all, 5,382 entries |
| pmf | 7 | 75,411,456 | 17 | by extension |
| bnk | 52 | 29,938,840 | 41 | `check_sound_banks.py`: 29 claims hold, 5 fail in a few banks (a delay over 20000, `a_Water.bnk`'s samples) |
| bin, raw, png, at3, prx, sfo, cer | | | | as FTB2's |
| tex | 1 | 134,560 | 0 | not looked at |

## Entries of the ZDBs

By type, FTB1 against FTB2 (count, bytes):

| Type | FTB1 | FTB2 | What differs |
|---|---|---|---|
| ISLE (levels) | 61, 92 MB | 29, 99 MB | see Levels |
| ASST (models) | 312, 75 MB | 315, 194 MB | see Meshes |
| ZANM (scripts) | 242 | 241 | `check_gameplay_script.py`: 21 claims hold, 3 fail: conditions are other commands in 7,166 of 29,377, and no ACTN entry has FTB2's layout (0 of 61) |
| UI__ | 88, 1.4 MB | 58, 928 bytes | FTB1 has **no FSHl**: its menus are not FTB2's movies, and `check_ui_movies.py` refuses its library |
| MSNd, MINl, FSHl, APAL, CCCD | none | 30, 1, 5, 1, 1 | missions, the mission list and the menus' movies are kept otherwise |
| CHAR | 1 | 137 | `check_characters.py`: 3 hold, 9 fail, as the WEAP records' word 194 is not their own place (0 of 27) |
| WEAP | 1 | 1 | `check_weapons.py` and `check_effects.py` stop at an offset outside the entry |
| MISN, MSNv | 152, 153 | 137, 137 | not looked at |
| AIMi, AIMm | 26, 153 | 27, 137 | `check_ai_grid.py`: all 6 hold |
| ANMS, BONE | 1, 4 | 1, 4 | `check_animations.py` all 21 hold; `check_animsets.py` 14 hold, a use's record is outside its entry in 13 of 1,858 |
| collision | | | `check_gameplay_collision.py`: 6 hold; one shape of 189,363 has 9 corners, 454 have a fourth word that is not 0 |
| LOCZ | 1, 7,796 bytes | 1, 262,416 | far fewer texts; `check_ui_text.py` stops at the movies |

`check_parts.py` holds for all 373 entries with parts (as [parts.md](parts.md) says). `check_textures.py` and `check_skeletons.py` stop
on FTB1, as both walk FTB2's draw lists; see Textures and Weighted meshes below.

## Levels

| Finding | Confidence |
|---|---|
| Every ISLE has one part with a world, its matrix the identity, regions in order: as FTB2 | confirmed, `check_levels.py`, 61 of 61 |
| Word 154 is not 64 in any of the 61, so the engine's reader refuses them all ("region count") | confirmed, 0 of 61; `disc_models` refuses 61 |
| Their meshes are all on nodes: 8,213 on nodes, none listed or placed (FTB2: 3,815 listed, 611 placed, 835 on nodes) | confirmed, `check_levels.py` |
| 9 of 10,775 nodes with a mesh are outside the world's box, and 4 levels have meshes that are on nothing | confirmed, counts of `check_levels.py` |

## Meshes

`disc_models` refuses all 1,290 meshes of the disc's models: "not the known layout". The words up to 7F are FTB2's ([meshes.md](meshes.md): the box at 0C to 6B,
the list at 80 that returns); what follows is FTB1's own. Evidence: `tools/re/check_meshes.py DIR ftb1`, every claim on all 11,073 objects of the first tables
(43,043 blocks); and live, a frame of FTB1's profile page in PPSSPP (`.harness/ftb1live.py`): of its 127 draws of these vertex formats, 87 have their first two
vertices in memory as they are at the start of a block's vertices in an object of `RUN/UI`, and 86 of those with that block's primitive and format (the
others likely from files that were not looked through).

| Offset | Meaning | Confidence |
|---|---|---|
| 70 | Where the vertices start | confirmed |
| 74 | 80, where the blocks start | confirmed |
| 78 | Low half: how many blocks. High half: flags; 4 when blocks have weights (the others seen: 0, 2, 10, 12) | confirmed for the count and flag 4; the others unknown |
| 80 | Blocks of 180 bytes (FTB2's are 140): drawing state, with more of it than FTB2's (58, 54 to 56 at the start) | confirmed for the size |
| block + 128 | The draw: the size of a vertex in bytes (top byte), the PSP's primitive (bits 16 to 23: 1 points, 3 triangles, 4 strips) and a count of vertices (low half) | confirmed |
| block + 12C | The vertex format, the PSP's: float positions, 16-bit texture coordinates, 8-bit normals always; 1A2 (20 bytes), 1BE with a color of 32 bits (24), or with 1 to 8 weights of a byte (3BA and others) | confirmed |
| after the blocks | For weighted meshes: one byte for each weight of each block, padded to 16; that is what lies between the blocks and word 70 | confirmed (likely the bones, as in FTB2) |
| 70 on | The blocks' vertices one after the other, in their order, with no draw list | confirmed: they end within 64 bytes of the object's end, but for the last object of a table, whose range runs on |
| vertices | Positions lie in the box; weights add up to 125 to 130 | confirmed |

What the state commands of a block set, word 6C, and the flags 2, 10 and 12 were not looked at.

What a block says of its material is where FTB2's block says it, moved (by the values each word has over all blocks of both discs, `.harness` probe):
fog at 00 (FTB2 04), the alpha state at 08 (6C), culling at 18 (0C), writing depth at 20 (14), the texture at B0 (74), the corners of the block's box at C0 (80),
the color at 150 (FC), the texture's scale at 138 (100) and its offset at 140 (108). FTB2's flag of being translucent, its word 118, has no place found (likely).

**In the engine** `formats::Mesh180` (`parseMesh180`) reads this layout, beside `Mesh140`, as the games design has it: a list and a material for each block,
the bones of weighted ones, the vertices after them. On the disc it reads all 11,073 objects (43,043 lists, 13,569 weighted), the counts of `check_meshes.py ftb1`;
`tests/mesh_test.cpp` has its synthetic meshes, truncated, corrupt and damaged ones. No profile hands it over yet.

## Textures

The texture records are the objects of each part's third table, as on FTB2 ([parts.md](parts.md), [textures.md](textures.md)). Evidence:
`tools/re/check_textures.py DIR ftb1`, on all 7,296 records and all blocks.

| Finding | Confidence |
|---|---|
| A record's first word is 850060 on FTB1, where FTB2's is 907554; word 0C is 30, the header's size, on both. `check_textures.py` finds records by FTB2's word, so it found none | confirmed, 7,296 of 7,296 third-table objects |
| With that word every record claim of FTB2 holds: known formats, row widths, powers of two, palettes after the image and of the size their format has, byte 1A zero, but for 3 records | confirmed |
| Those 3 (in `island_rail.src`, `island_dock.src`, `island_milk.src`) are 32 by 32 with 8-bit colors from a palette, and byte 1A is 2: two more levels, 16 by 16 and 8 by 8, follow the image, each row padded to 16 bytes, and the palette follows them at 5B0, where those sizes put it. So byte 1A is the number of further mipmap levels, as [textures.md](textures.md) guessed | static, 3 of 3 |
| A block's word B0 names its texture record, as FTB2's word 74 does: 42,944 of 43,043 blocks name one of the disc's 1,596 records there, and the other 99 have 0 | static, all blocks |

**In the engine** the records are FTB2's layout, so there is no second reader: `formats::parseTexture` reads byte 1A as `Texture::levels` and finds the
palette after the levels. It does not look at the first word, as the engine takes records from the parts' third table, not by searching for it, so no
profile needs to supply the marker. `disc_textures` on the FTB1 image parses all 7,296 records, the 3 with mipmaps among them; the converter draws the first level
only. The texture cache key (`texture-rgba` 2) is unchanged: records that parsed before give the same output, and the 3 were refused before.
`tests/texture_test.cpp` has a mipmapped record, truncated, damaged, with too many levels, with fewer levels than it holds, and with mipmaps in blocks (refused as unsupported).

## Weighted meshes

Evidence: `tools/re/check_skeletons.py DIR ftb1`, which takes FTB1's bone lists.

| Finding | Confidence |
|---|---|
| A weighted mesh's bone bytes are those after its blocks (Meshes, above): one byte for each weight of each block, in the blocks' order | confirmed: with them every claim of FTB2's holds on FTB1 |
| Each of the 890 weighted meshes has one skeleton, a child of an object of the second table; every bone is a node after the first two, all below one root, with no meshes; the 19,794 bones' matrices are rotations and positions | confirmed, all |
| 614 skeletons have 19 bones and 276 have 23 | counted |

Both checkers have an FTB1 mode (`ftb1` as their second word).

## Menus

FTB1 has no movies (FSHl). Its menus are scenes, each a file of `RUN/UI` with an ISLE, a ZANM, a UI__ entry, an SKB_ and an MSNi, as a level is:
`UISP.ZDB` (single player, its UI__ 292,520 bytes), `UIMP`, `UILAN`, `UIPN`, `UINL`, `GAMELOBB`, `GAMECOMP`, `ROUNDCOM`, `OCN_2`, `UIMOVIE`, `UIPATCHE`; `UI.ZDB` has a ZRDR
`UIParams.rdr` of 204,320 bytes. The UI__ entries of the levels are 16 bytes and empty (`10 10 10 0`), but for `OCN_2` and `RoundComplete` in each multiplayer level.

| Finding | Confidence |
|---|---|
| A UI__ entry begins with 10, then offsets of its tables (`uisp.src`: 28, 28, 47698, 28, 1FD88, 216E8, ...) | static, one entry |
| It holds the menu's widgets by name: dialogs (`dlgMenu.rdr`), buttons `BC_Button1` to `5` with their words written in them ("INSTANT ACTION", "CAMPAIGN", "INFRASTRUCTURE", "AD HOC", "SETTINGS"), each at a node `Spawn1` to `5` | static, its strings; the words are in the entry and not in the table of texts, which has 7,796 bytes against FTB2's 262,416 |
| Booted in PPSSPP: a message of the memory stick, the publisher's card, the title over a moving picture with "START GAME", then Create a New Profile with a keyboard of the screen (likely the SKB_ entries) | seen, pictures of `.harness/ftb1boot.py` |
| A frame of that profile page draws 225 things: 127 of the vertex formats of FTB1's meshes above (1A2, 1BE: strips and triangles), 81 sprites of format 19F with floats (likely the letters), and only 17 sprites in the screen's own pixels | one frame, `.harness/ftb1draws.py`; the display list is FTB1's call of `sceGeListEnQueue` at 08BF199C |

So the menus are drawn as scenes of meshes, with words and buttons placed at their nodes, and run by their ZANM scripts (likely, as the levels' are); nothing of FTB2's movie player applies.
How a button is chosen and what its script does: see the front end, below.

## The front end: how its scenes are driven

Evidence: static, the probes `.harness/fe4.py` (a scene's scripts, with names by CRC-32 of the strings of `RUN/UI`, both EBOOTs and FTB2's files) and
`.harness/fe3.py` (words of an entry); nothing of this was run in PPSSPP. All in `UISP.ZDB`, the single player scene, whose dialogs are the title,
the main menu, campaign, mission select, instant action and options.

| Finding | Confidence |
|---|---|
| A ZANM's header word 4 is 14 plus 4 for each extra word after word 4: 14, 18, 1C, 20, 28 or 30 on the disc. With the rest of the header read after those words, every one of the disc's 242 ZANM entries reads with FTB2's layout ([gameplay-script.md](gameplay-script.md)): symbols, animations, blocks, commands | static, 242 of 242 |
| In the scenes of `RUN/UI` the extra words are places of **modules**: each a header of FTB2's shape from its word 5 on, its word 6 the hash of a dialog's name, with its own symbols and scripts. `UISP`'s are `UI` (34 scripts: sounds, popups, the network), `dlgMenu.rdr` (167: main menu, campaign, mission select), `dlgIntroScreen.rdr` (6, the title), `dlgInstantAction.rdr` (128), `dlgUIMovie.rdr` (6), `dlgMissionMenu.rdr` (126), `dlgUI_Options.rdr` (52); the entry's own header has 6 more | static, one entry; the names are CRC-32 of strings in the UI__ entry |
| The UI__ entry holds a record of 2D0 bytes for each button: its node (`Spawn1`), its name (`BC_Button1`), its words, and two slots of a script hash each. Over the whole entry, 543 words are the hash of a script of the ZANM's modules and 286 that of another of their symbols | static, one entry |
| Of a button's two scripts one sets a valve to a number and calls a script that writes the help line (`CAPTION`) for that number ("DEPLOY TO INSTANT ACTION MISSION" for 3, ...): the script of being highlighted. The other plays `.NAV_FORWARD` and does what the button says: the script of being pressed. Which slot is which differs between buttons (first and second for Instant Action and Campaign, the other way for Infrastructure and Ad Hoc), with the words before them (1, then 1 2 0; or 0, then 1 9 1), which are not understood | likely, from what the scripts do; 4 buttons read |
| A dialog changes by command 44 (asking the program by name, as on FTB2) `SwitchMenu` with the next dialog's name: the title's script goes to `dlgMenu.rdr`, Instant Action to `dlgInstantAction.rdr` (unless no campaign mission was played: a popup says so), Infrastructure to `dlgNetAuthenticate.rdr` | static, three scripts |
| Within a dialog, a page changes without `SwitchMenu`: Campaign's press sets `vMenuIdx` to 4, shows and hides the dialog's objects with command 14 (FTB2's OBJECT_ACTIVE_STATE), writes the caption "CAMPAIGN MENU" and calls `StartTitleTheme` | static, one script |
| Mission select: the buttons `SP_Mission0` to `13` each have a highlight script setting one valve to its index; the press script, shared by all, asks `SetMission` with one of 14 symbols chosen by that valve, then calls further scripts (not read). The 14 names are not among the strings tried | static; the names unknown |
| Command 5B is FTB1's VALVE (FTB2's 63): a symbol, a value, and 20B to set it; inside an IF, 5B with 202 compares a valve with a value (equal). Command 21 plays a sound named by a symbol (`.NAV_FORWARD`) | likely, from their use in these scripts |
| The scripts' and the objects' own names are mostly not on the disc as strings: of the 1,690 symbols of `UISP`'s modules 363 were named (99 of `UI`'s 105, 4 of `dlgIntroScreen`'s 46) | static |

So FTB1's front end is a scene with a script module for each dialog; buttons are records of the UI__ entry that name their scripts, and the scripts
switch dialogs and missions by asking the program by name, as FTB2's movies do. Not looked at: how the program finds the highlighted button and its
moves (the d-pad), what the extra words of the UI__ records mean, the title's moving picture, and anything live.

## The first fix

FTB1's meshes are read (`formats::Mesh180`); next, a profile of FTB1 that hands it over, and the levels, whose word 154 the reader of levels refuses.
