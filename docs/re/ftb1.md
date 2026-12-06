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
with an error on FTB1 before any claim; `disc_textures` parsed 7,293 of 7,296 texture records ([textures.md](textures.md)).

## Levels

| Finding | Confidence |
|---|---|
| Every ISLE has one part with a world, its matrix the identity, regions in order: as FTB2 | confirmed, `check_levels.py`, 61 of 61 |
| Word 154 is not 64 in any of the 61, so the engine's reader refuses them all ("region count") | confirmed, 0 of 61; `disc_models` refuses 61 |
| Their meshes are all on nodes: 8,213 on nodes, none listed or placed (FTB2: 3,815 listed, 611 placed, 835 on nodes) | confirmed, `check_levels.py` |
| 9 of 10,775 nodes with a mesh are outside the world's box, and 4 levels have meshes that are on nothing | confirmed, counts of `check_levels.py` |

## Meshes

`disc_models` refuses all 1,290 meshes of the disc's models: "not the known layout". The words up to 7F are FTB2's (`check_meshes.py ftb1`: the box at 0C to 6B
and the list at 80 that returns, 11,073 of 11,073), but what follows differs:

| Offset | Meaning | Confidence |
|---|---|---|
| 70 | End of the state blocks: 80 plus a multiple of 180 in 10,183 of 11,073 objects | static, all objects |
| 80 | State blocks of 180 bytes (FTB2's are 140), each a list of drawing state with more in it (58, 54 to 56) | static, examples |
| block + 128 | A draw: count in the low 16 bits, the PSP's primitive in bits 16 to 18 (3 triangles, 4 strips; 1 points in 43) | likely |
| block + 12C | The vertex format: 1A2 (texture 16-bit, normal 8-bit, position float: 20 bytes) or 1BE (the same with a color of 32 bits: 24 bytes) | likely |
| from 70 on | The vertices of the blocks one after the other, with no list between them | likely: their sizes fill the rest of the object, less up to 63 bytes, in 10,171 of the 10,183 |

The 890 others (word 70 not of that form) were not looked at; likely those with weights.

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
How a button is chosen and what its script does, the title's moving picture and the mission select (reached through Campaign) were not looked at.

## The first fix

Read FTB1's meshes: blocks of 180 from 80 to word 70, each with its draw and vertex format, and the vertices after them. Without them no level or
model of FTB1 shows anything, whatever the levels' word 154 is. Then the levels' word 154. The mesh layout should first get a checker in
`check_meshes.py ftb1` that holds for all objects, and a look at one in PPSSPP.
