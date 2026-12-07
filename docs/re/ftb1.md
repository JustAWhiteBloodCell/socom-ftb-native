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
| Of a button's two scripts one sets a valve to a number and calls a script that writes the help line (`CAPTION`) for that number ("DEPLOY TO INSTANT ACTION MISSION" for 3, ...): the script of being highlighted. The other plays `.NAV_FORWARD` and does what the button says: the script of being pressed. The word before each hash says which: 1 highlighted, 0 pressed. Over the entry 181 script hashes have a 1 before them, 361 a 0, one another value. What the words before the second slot (1 2, or 1 9) mean is not known | confirmed live (below) for 6 highlight and 4 press scripts, 10 of 10 |
| A dialog changes by command 44 (asking the program by name, as on FTB2) `SwitchMenu` with the next dialog's name: the title's script goes to `dlgMenu.rdr`, Instant Action to `dlgInstantAction.rdr` (unless no campaign mission was played: a popup says so), Infrastructure to `dlgNetAuthenticate.rdr` | static, three scripts; seen running live for `dlgUiMovie.rdr` (below) |
| Within a dialog, a page changes without `SwitchMenu`: Campaign's press sets `vMenuIdx` to 4, shows and hides the dialog's objects with command 14 (FTB2's OBJECT_ACTIVE_STATE), writes the caption "CAMPAIGN MENU" and calls `StartTitleTheme` | confirmed live: each of these commands ran, in this order, when Campaign was pressed |
| Mission select: the buttons `SP_Mission0` to `13` each have a highlight script setting one valve to its index; the press script, shared by all, asks `SetMission` with one of 14 symbols chosen by that valve, then calls further scripts (not read). The 14 symbols are keys of the mission list, below | static; the press was not seen live, as mission select is locked on a new profile |
| The game's command table, in RAM at 09AA6D00 in a state of the main menu, has 161 rows of 5 words as FTB2's: the CRC-32 of the name, the number, three routines. By its names 5B is `VALVE` (FTB2's 63), 21 `SOUND`, 44 `ui::UI_COMMAND`, 14 `OBJECT_ACTIVE_STATE`, 32 `CALL_ANIMATION`, 4 to 7 `IF` to `ENDIF`. 5B with 20B sets a valve to a value; inside an IF, with 202 it compares a valve with a value | names confirmed live (the table read from RAM, matched by CRC-32); the meanings of 20B and 202 likely, from their use |
| The scripts' and the objects' own names are mostly not on the disc as strings: of the 1,690 symbols of `UISP`'s modules 363 were named (99 of `UI`'s 105, 4 of `dlgIntroScreen`'s 46) | static |

### Live

Evidence: PPSSPP from the disc, a profile made with the screen keyboard, then states of the main menu and of the campaign page (`.harness/fedrive.py`);
`.harness/fetrace.py` stops at the run routine of every command of the game's table and logs the command's address, which `.harness/fean.py` places
in `UISP`'s ZANM (loaded whole at 094C1C90 in that state). Every command logged at an address inside the entry fell inside the code of one of its scripts.

| Finding | Confidence |
|---|---|
| While nothing is pressed, two scripts run each frame: `UI`'s `PulseLogo` and one of `dlgMenu.rdr` | confirmed |
| Up and down move the highlight between the main menu's buttons in their order, wrapping at both ends (up from Instant Action to Tutorials, down from Tutorials to Instant Action); left and right do nothing there. No script runs for the move itself: only the highlight script of the button reached, which sets the caption's number and writes it | confirmed: down, up and the wraps, 6 presses |
| Pressing cross runs the highlighted button's press script: Instant Action's shows the popup that a campaign mission must be played first; Campaign's changes the page (above); on the campaign page, Continue Campaign's shows a popup that a mission must be finished | confirmed |
| A popup's question is a 44 command that runs again each frame until it is answered, then its script goes on and reads `POPUP_RETURN_INDEX` | confirmed for the difficulty and save popups |
| New Campaign: popups for difficulty (sets `ai_difficulty`) and saving, then `SwitchMenu` with `dlgUiMovie.rdr`: the intro, whose scripts are not in `UISP`'s entry; cross skips it to "Now loading" and the first mission's `dlgMissionMenu.rdr` | confirmed, one run |

### The mission list

`GLOBAL.ZDB` has an entry `missionlist.rdr` of type MSNl (20,152 bytes), loaded as it is: its records are in RAM at 090D8xxx in the main menu's state.
Its records are 58 bytes: from offset 2C the name of a file (`p343.zdb`), at 3C a word (low 12 bits a number, the bits above another), at 40 a hash,
at 44 a title. Each of the 14 symbols that the mission select's `SetMission` takes is the hash of one record, once:

| Button | File | Title |
|---|---|---|
| `SP_Mission0` to `3` | p343, p331, p332, p333 | VILLAGE RECON, POWDERKEG, UNDERTOW, CLEAN SWEEP |
| `SP_Mission4` | `ui_net_s.zdb` (the record's own file field) | ISOLATED AGENT |
| `SP_Mission5` to `8` | p311 to p314 | SHORT FUSE, LETHAL CROSSING, DESERT SIEGE, SONGBIRD |
| `SP_Mission9` to `11` | p321 to p323 | BIOHAZARD, UNDER FIRE, SUPPLY AND DEMAND |
| `SP_Mission12`, `13` | p341, p342 | UNDERMINING AUTHORITY, CHEMICAL REACTION |

The titles are those of the buttons in the same order (static, 14 of 14). The other records are the missions' variants (`p331_HE.zdb` and so on)
and `p334.zdb`. What the hashes are the CRC-32 of was not found (not the file names, titles or entry names), and why Isolated Agent's record names a
UI scene was not looked at; that `SetMission` loads the record's file is likely, not seen.

So FTB1's front end is a scene with a script module for each dialog. The program moves the highlight over a dialog's buttons and runs their
scripts: the one marked 1 on reaching a button, the one marked 0 on cross. The scripts switch dialogs (`SwitchMenu`), pages (command 14) and missions
(`SetMission` with a key of the mission list) by asking the program by name. Not looked at: the title's moving picture, the slots' word 48,
and dialogs other than the main and campaign pages. The program finds a dialog's buttons in lists of UI__ (the main menu, below).

### The title

Evidence: PPSSPP from the disc. `.harness/ft/title.py`, `cam.py` and `tex.py` record one frame of the title as it draws and decode its textures.
`fetrace.py` traces commands from 2.3 s after boot (`ftb1-boot23`), when `UISP` is loaded. `who.py` to `who3.py` set breakpoints on reads of a
script's header. The engine's picture (`socom_menu IMAGE --frames 1800 --picture OUT`) was compared with PPSSPP's title by eye.

| Finding | Confidence |
|---|---|
| The title is drawn as a scene. One photograph (texture `d94e6a59`) and the logo (`231c0305`, 32-bit, a strip) are meshes of nodes below `bd753c2d`. Behind them is one of 12 pictures that change, objects `6e975920` to `21d5099c` (the frame had `87f4fc15`). The words and the ✕ are drawn by the program: sprites of the font `b73033ab`, and the 256×64 picture of the buttons, `24a54e84` | confirmed, one frame: each texture's record found in RAM, its vertices in `UISP`'s entry |
| The scene's camera: every node is drawn 21 units ahead along -z, with a projection of 2.52 high and 1.428 wide for 1 ahead, near 4 and far about 8,000 (the matrix rounded to 3 places) | confirmed for the matrices of the frame; the engine's picture lines up with PPSSPP's |
| At boot the program opens the modules of `dlgIntroScreen.rdr` and `dlgMenu.rdr`, by their names' hashes, and readies every script in them. It then runs the scripts of the dialog's own list in `UI__`: the list's begin and end are 10 bytes before the dialog's name (`dlgMenu.rdr`), and each slot is 50 bytes, a 1 and a script's hash. For `dlgMenu.rdr` these are `a088796a` and `InitializeMainMenu`, the two that ran first | confirmed for `dlgMenu.rdr`: the scripts ran in that order. The layout of the list holds for `dlgIntroScreen.rdr` too (5 slots), whose scripts were not seen to run |
| `InitializeMainMenu` takes the title's branch only when `vMenuIdx` is 99. That is its starting value in `GLOBAL.ZDB`'s `global_valves.rdr`, where each value is in the low half of its word: bits 16 to 23 are 1 or 3 in all 295 records, where FTB2 has 0 | likely: the value is seen as 99 live; the split of the word is from the census |
| `84de56b6`, which `InitializeMainMenu` calls, shows the publisher's card, explains saving, then shows the title group (`497bd126` shows `bd753c2d`). It starts the pictures behind (`a13ba522`, then `4350129e` every 20 s), each faded in by command 4A over 0.5 s | confirmed: the trace |
| Command 14's high half is the place of the object among the script's objects, whose first is the scene itself (`2ef80172`, the name in the entry's header). The low half is 1 to show and 0 to hide | confirmed: `497bd126`'s object 1 is `bd753c2d`, which the title shows, and `c9130fb3` hides 13 objects, its 14 less the scene |
| A ZANM header with word 4 above 18 (on FTB1: 1C, 20, 28, 30) is read as FTB2's after its extra words. The engine reads the modules of `RUN/UI`'s scenes with `formats::readScene` | static: `disc_scripts` reads 35 more of FTB1's entries than before, and FTB2's 241 as before |

In the engine, `Ftb1Frontend` draws `UISP`'s level with that camera. It opens `dlgMenu.rdr`, runs the scripts at 60 steps a second from the
starting values, and draws the nodes that command 14 leaves shown. After 1,800 steps its picture has the title's photograph, logo and the
picture behind as PPSSPP has them. The words follow, below. Without `--picture` it plays in a window at 60 steps a second, as FTB2's menus do;
it answers only quitting yet. Not done yet: command 4A's fades.

### The title's words

Evidence: `tools/re/check_fonts_ftb1.py` on the disc (static, all of it), and PPSSPP at the title (`.harness/ft/glyphs.py` reads the vertices of the
frame's text draws, `cam.py` their matrices, `pulse.py` their colors over 24 samples). Engine and PPSSPP pictures were compared by eye.

| Finding | Confidence |
|---|---|
| `GLOBAL.ZDB` has one FONT entry, `fonts.rdr`, with two fonts. Its words 0 and 4 are the begin and end of a list of the fonts' offsets; word C is the size after 10 | confirmed |
| A font: its name's hash first (`font_text_01`), at C a table of 101 buckets of 12 bytes, at 10 their number and at 14 that of glyphs; at 28 a list of pages (begin, end, two words), each two texture hashes: the letters' texture (`b73033ab`, 512 by 128) and the buttons' (`24a54e84`, 256 by 64); at 40 the spacing (2) and at 4C the scale (0.7 and 1) | confirmed for the layout; scale and spacing by the title's frame |
| The table is a hash: a glyph is in the bucket of its code modulo 101. A bucket holds the first and last glyph of a chain and the word 8D288C; an empty one points at itself; a glyph's word 0 is the next of its chain, the last pointing back at the bucket. Codes go beyond a byte (152, 153, 160, 161, 166, 167, 178), and how a text reaches those is not known | confirmed, 400 glyphs |
| A glyph, 40 bytes: the code at 8 (and in C's low half); its x and width at 2C; at 30 two signed 16-bit rows counted back from the texture's end, the first drawn at the glyph's top and the second past its bottom (a texture of H rows: v = (H + row) / H). Bit 0 of 18 picks the page's second texture; bit 7 of 18 marks a picture with a color of its own at 10, four 16-bit numbers RGBA with 80 for whole | confirmed for the layout (bit 7 if and only if a color); the rows and texture by the ✕ and the letters of the frame |
| A text record in UI__ is found by its head: its kind (5C6A450F or 5E6A383A), the word EEC2DA6D, an empty list (pointing twice at itself, then 8D288C). Then: the node it stands at by hash at 8; its characters at 20, their room at 24 and length at 28 (0 for those the program fills in); the font at 30; the size at 48; the color at 60, four floats | confirmed: 2,063 records, every byte of their 4,775 characters has a glyph in their font; node and color by the title |
| A text's byte is its glyph's code; A6 is the ✕ button, a picture on the second texture | confirmed for the title's texts |
| A texel is size × the font's scale in the scene's units. A line is the glyphs' widths plus the spacing after each, placed across its node by its record's alignment (the main menu, below): the title's are centred | confirmed: the three lines of the title, to 4 places |
| The top of a line is 15 or 25 texels above its node, as its record says (the main menu, below), and 0.1 nearer: on the title START GAME's 15 of 0.05 and the credits' 25 of 0.03 are both 0.75. A glyph is centred in 24 rows, the odd one below: the letters (21 rows) 1 texel under the top, the ✕ (24) at it | confirmed for the heights: seven lines of the title, the profile page and the main menu (`tops.py`), each to 4 places; 0.1 and 24 likely, a fit, not found in the entries |
| A letter has the text's color. A picture has its own color, with its alpha times the text's: the ✕ is 969696 at the text's alpha | likely: the ✕ alone |
| START GAME, the chosen button, pulses: its alpha (and the ✕'s) is 127 + 127.5 × \|sin(π t / 60)\| for t in frames, from half to whole and back each second, in place of its record's alpha (0.39) | confirmed for the title: `pulse2.py`, 150 frames in a row, within 1 of each; the phase is not known |
| Text records of kind 5E6A383A are a button's words; 5C6A450F's do not pulse. The record's own alpha is likely that of a button that is not chosen | likely for the record's alpha. On the main menu and the profile page nothing pulses: every text keeps alpha FF over 60 frames (`.harness/ft/menupulse.py`, `ftb1-menu`, `ftb1-noprofile`), and the words of all 157 list buttons of UISP are of kind 5C6A450F, confirmed |

In the engine, `formats::readFonts` reads the fonts and `formats::uiTexts` the text records. `Ftb1Frontend` asks the level for the
texts' nodes, and draws the words of those that are shown after the meshes (`apps::layOut`), as the game places them: the credits as
PPSSPP has them, START GAME and the ✕ in their places. The first shown button's words pulse (`apps::chosenAlpha`), counted from the
scene's opening; with more buttons, which is chosen waits on input.

### The title's button

Evidence: PPSSPP from the title (`ftb1-title`): `.harness/ft/press.py BUTTON` presses one button and lists the scripts of `UISP`'s ZANM whose words
in memory changed (the ZANM is at 094C1C90 there); `menu.py` saves the main menu after cross (`ftb1-menu`). The engine's picture after
`--press 1800:cross` was compared with PPSSPP's main menu by eye.

| Finding | Confidence |
|---|---|
| START GAME's button is a record of kind FAD226AE, the only one of that kind on the disc: an empty list at C, and at 28 the begin and end of its slots, 50 bytes each with a script's hash at 4, as a dialog's are. Its words (the text record at 2CE0, node `75e10828`) lie between its head and its slots | static, the one record |
| Which event a slot is for is its word 4C, not its place: cross runs the slot of event 9 (`48451fea`), triangle that of event 6 (`b371ca05`); start, circle and square ran nothing more. The title's button has 11 slots, most of them `135e11fb` | confirmed for cross and triangle (`press.py`) |
| `48451fea` starts `b371ca05` and `71c4d333`. That one sets `vMenuIdx` to 0, stops `InitializeMainMenu` and the title's `84de56b6`, and starts `InitializeMainMenu` again, which then takes the main menu's branch: no request to the program switches the menu here | confirmed: the scripts that changed after cross are these and those they start |
| The main menu's buttons and its two lines of words come with the program's requests (`7F525F5E`, `CAPTION`): see the main menu, below | confirmed (below) |

In the engine, `formats::uiButtons` reads such buttons, and cross runs the chosen button's script of cross in `Ftb1Scene`, from the window
or `--press`.

### The main menu

Evidence: PPSSPP. `.harness/ft/noprofile.py` boots with the memory stick's save moved aside and presses cross on the title; `captions.py` finds
the main menu's words in RAM (`ftb1-menu`) and the text records that point at them, before and after down; `where_menu.py` and `owner.py` find the
frame's vertices in `UISP` and the nodes whose meshes they are; `textram.py` reads the text records in RAM, `tops.py` the top and height of each line's first glyph. `tools/re/check_fonts_ftb1.py` checks
the layouts on every UI__ entry. The engine's pictures were compared with PPSSPP's by eye.

| Finding | Confidence |
|---|---|
| Cross on the title leads to the main menu only with a profile. `InitializeMainMenu` runs `a9285929` (the main menu) if request `a0bc6092` on `PROFILENAMEVAR` holds, else `c03ab5d1`: a page with the caption line CREATE A NEW PROFILE and one button, CREATE NEW PROFILE. The page's list (`1fbd8cbf`) has two buttons at one place; their script of being highlighted (`b4e011c1`) shows `psProfileButton1` (a profile's name) if `a0bc6092` holds, else `psProfileButton2` (CREATE NEW PROFILE), and shows the list | confirmed: without the save PPSSPP shows that page, with it the main menu. That `a0bc6092` asks whether a name is set is likely |
| The program starts the scripts of its lists (being highlighted, a pad's button) after those that scripts called in the frame before: `c03ab5d1` calls `81548bd8`, which hides the profile page's list, and then takes the list, whose script of being highlighted shows it again | confirmed: PPSSPP shows the list, which it could not if the order were the other |
| A list of buttons: a record of kind F20E10B8 (with the head of a text record); at 20 a record whose words 4 and 8 are the begin and end of the places of its buttons, in their order; at 24 its node. A button of a list: its words' text record at 20, its node at 100, its slots' begin and end at 210 | confirmed: 90 lists, 540 buttons, every one's words' record where it says |
| A button of a list holds its words' colours at 1E8: three RGB triples of floats 0 to 255, for normal, highlighted and disabled. 236 of the 540 buttons have them: highlighted is always white, normal E3F1FF, disabled 787878 for most (210), E3F1FF for 24, 1E1E1E for 2. The other 304 have all nine zero, and their words keep their text record's colour (a guess: none of them was watched). The float at 20C after them (0.65 for most, 0.45 to 0.7) is not known; in the buttons without colours it is not a number of one kind | layout confirmed by `check_fonts_ftb1.py` (every button's nine are whole and 0 to 255, the second white or all zero). Normal and highlighted: confirmed in PPSSPP on the main menu (`ftb1-menu`, a frame's text draws through `watch_ui_common.frame()`, before and after down): the highlighted button's words draw FFFFFF, the others E3F1FF, though all seven text records are white. Disabled is likely, from the order and the grey; no disabled button was watched |
| Request `DisableButton` (3E69C7A6) names a list by its node, the symbol of operand 1. The profile page's script `c03ab5d1` asks it of list `f5d45354` (four buttons, not on that page), and the press script of CREATE NEW PROFILE, `8dffd026`, of the page's own list `1fbd8cbf` before it opens the keyboard. No effect was seen: after `Exit` the page's button is highlighted, its words white, and cross opens the keyboard again | likely for the operand (the engine's scripts, two scenes); the rest confirmed in PPSSPP (`disable.py`, a frame's draws and pictures after `Exit`). What a disabled list does, and what enables it again, is not known |
| A slot's word 0 is 1 for a state the button comes into and 0 for a button of the pad, its event at 4C. A state's event is 2, being highlighted, but for 5 slots of 0 with `135e11fb` | confirmed for the layout, 556 slots of states; being highlighted live (the main menu's highlight scripts, above) |
| The main menu's list has node `fa48342a` and seven buttons, `BC_Button1` to `7`, at x -10, y from 4.2 down by 1.4 each. Below each a node `a0a3a2f3` holds four nodes of its states, of the same names under every button: `Normal`, `Active`, `Pressed`, `Disabled`, each with a mesh `fill`, `Active` and `Pressed` also a `line` | static, the scene's nodes |
| In the main menu's frame six buttons draw their `Normal` fill (blue, half alpha) and the highlighted one its `Active` line and fill (yellow) | confirmed, one frame: those meshes' vertices found in `UISP`, `Normal`'s and `Pressed`'s fills being the same bytes |
| Request `7F525F5E` with a list's node (the symbol of operand 1) makes it the list that the pad moves through; on the main menu its first button is highlighted and its help line written | likely: what follows the request; the request itself was not traced |
| Request `CAPTION` writes words into a text: operand 2 is the place of an object of the script, and the characters start in the fourth byte of operand 3, up to a 0. The words go to the text record of that object's node: MAIN MENU to `5ee98b2a`'s (`a9285929`'s object 1), the help line to `ba7388c1`'s, which down changes from DEPLOY TO INSTANT ACTION MISSION to BEGIN OR RESUME A CAMPAIGN | confirmed: the records in RAM point at those words (`captions.py`); every `CAPTION` of `UISP` has three bytes of 0 before its characters, or no characters |
| A text record's byte 94 aligns its line by its two low bits: 0 starts at the node, 1 is centred on it; 2 (6 records) was not seen, and ends at the node is a guess. Bit 4 set puts the line's top 15 texels above the node, clear 25. The bits above are not known, and in the file they are not those in RAM (a button's B0 is 10 there) | confirmed for six texts across and seven up: the help line and two buttons start at their nodes, MAIN MENU, START GAME and the credits are centred; the buttons, MAIN MENU and START GAME stand at 15, the help line and the credits at 25; values 0 to 2 in all 2,063 records |

In the engine, `formats::uiMenus` reads the lists and `Ftb1Frontend` asks the level for each button's node and its four states, as parts
of the button (`formats::partOf`). `Ftb1Scene` takes the list that `7F525F5E` names, highlights its first button and runs its script of
being highlighted, shows `Active` for that button and `Normal` for every other, and writes `CAPTION`'s words into the text that the words
are drawn from. The scripts of the lists start at the next step. Up and down move the highlight, round at both ends, and cross runs the
highlighted button's script of cross. The words of a list's button take its colour for its state, highlighted or normal, where it has
colours. With no profile cross on the title leads to the profile page, as
the game does, drawn as PPSSPP draws it but for the moving picture behind; its keyboard makes one (below). Not done: `Disabled`, its mesh and its
words' colour (request `DisableButton`, whose effect was not seen).

### The screen keyboard

Evidence: PPSSPP, from state `ftb1-skb` (the keyboard just opened from the profile page). `.harness/ft/skbnav2.py` presses sequences and
reads the cursor's column and row at 09470740 after each; `skbtype.py` types and finds the typed line in RAM; `skbtext.py` and `skbrec.py` find
the text objects that point at the prompt and the typed line; `skbkeys2.py` lists the text objects of the keyboard's keys with their nodes;
`seq.py` takes pictures through Enter, the save question and the main menu; `sw.py`, `sw2.py` and `sw3.py` take pictures and read the cursor
through `Switch1` and `Exit`, `sw4.py` and `sw5.py` the cursor's moves into keys of two rows; `cursor.py` and `blink.py` read the line's draws each frame, `rate.py`
counts display lists per emulated second, `shadow.py` pairs dark glyphs with lit ones. `tools/re/check_fonts_ftb1.py` checks the
definitions and the scene's nodes on the disc.

| Finding | Confidence |
|---|---|
| The press script of the profile page's button, `8dffd026`, opens the keyboard with request `c6450278`. Its operands: 3 the symbol of the variable at byte 2; from 4, sixteen words each of the prompt (Enter Player Name), the variable's name and the keyboard's name (SKB_English), with two words of all ones between the second and third; then eight numbers, of which the second (15) is the most letters and the sixth the symbol of the script run on Enter with letters typed (`8f32876c`); the seventh and eighth are both `135e11fb`, a script found in many places | confirmed for the most letters (a sixteenth is not taken); the script of Enter is likely, by what follows Enter. The other numbers are not known |
| UI.ZDB's `UIParams.rdr` (a ZRDR tree) holds `SoftKeyboards`, 13 keyboards. Each has a `Name`, a `Grid` of rows of key names (KEYBOARD: 7 rows of 15) where a key over several cells names each, `KeyProps` (a position and size for each key, in pixels of a layout that is not the PSP's) and `SwitchTargets`, the keyboard its key `Switch1` changes to, which changes back. A number in the grid names the key of that character code (34 is `"`) | confirmed: every keyboard's rows are as long, its cells name its keys and only those (and `null` in some), each key's cells make one rectangle |
| The keyboard of SKB_English is KEYBOARD. Its name does not appear in `UIParams.rdr` | likely: the cursor's walk follows KEYBOARD's grid in every row |
| The cursor starts on the first cell (`~`), not at `StartGridPos` (9, 5), whose meaning is not known. A move goes a cell at a time in its direction, round at the edges, until it reaches a cell of another key that is not `Recip` or `Legend`, and the cursor keeps that cell: right from `Shift` (columns 0 and 1) comes to column 2, down from Z (row 4) passes `Recip` to `Space` in row 6, down from `Exit` passes `Legend` round to `BackSpace` | confirmed: over 70 moves traced across all rows and columns. Why those two keys are passed over is not known; their keys show no label |
| Cross on a key of one character adds it, a letter small unless `CapsLock` is on or `Shift` was pressed; `Shift` holds for one letter; `CapsLock` stays until pressed again. `BackSpace` takes off the last. `Enter` with letters runs the script of Enter, with none goes back to the profile page. `Switch1` changes to the other keyboard (accented letters), shown on its key as EURO | confirmed: typed qwe, qQQZz, fifteen of a letter, BackSpace, and the pictures. Both `CapsLock` and `Shift` at once was not tried |
| `Switch1` changes the keys to those of the keyboard that `SwitchTargets` names (KEYBOARD2), at the same places: the cursor keeps its cell, the line goes on and `CapsLock` holds across. `Switch1` again changes back. KEYBOARD2's letters are single bytes of Latin-1 in the file, small, and capitals with `CapsLock`, as KEYBOARD's are | confirmed: from `ftb1-skb` typed ~, `Switch1`, ï, `CapsLock`, Ï, `Switch1`, with pictures at each; the cursor at 09470740 reads (1, 5) after changing back from (1, 5) on KEYBOARD2. `Shift` across a change was not tried |
| `Exit` closes the keyboard, and the profile page shows again with CREATE NEW PROFILE: the line typed is not kept | confirmed, one picture, `Exit` with 2 typed. That it runs the script of Enter with no letters, as the page is the same, is likely |
| In row 5 the cursor passes over `Exit`'s two cells: left from `Switch1` comes to `\|`, right from `\|` to `Switch1`. Into `CapsLock` and `Enter` across their second row, and into `Exit` from row 4, it goes as the walk above says. The game builds the grid in RAM as rows of the keys' name hashes (the cursor at 09470740: column, row, then the begin and end of the rows, each row 16 bytes beginning with the begin and end of its cells). There `Recip`, `Legend` and row 5's two `Exit` cells all hold one value, 135E11FB, which the walk passes over; every other cell holds its key's hash. What turns those two `Exit` cells into it is not known | confirmed: 09470740 after each of 30 moves, and the grid read from `ftb1-skb` (`.harness/ft/grid.py`) against the file's names hashed |
| The labels of KEYBOARD2's keys named by codes above a byte: € (8364), „ (8222), Š (352) and Ÿ (376) show as €, „, š and ÿ. The fonts have glyphs 352, 353 and 376 and, at 128 and 132, cp1252's places of € and „. The key º (186) shows º, though the fonts' glyph 186 is another sign | confirmed for what the pictures show and the fonts' codes; how the program reaches those glyphs is not known |
| After the typed line stands a cursor: the glyph of `\|` (124) of the line's font, white at alpha 80, where a next character would go (at the line's start when it is empty). It shows for 30 frames and hides for 30, at 60 display lists a second: half a second each | confirmed: 150 frames in a row from `ftb1-skb` (on 30, off 30, twice), 60 lists in 1.0015 s of emulated time; the glyph by its texture coordinates. When in the cycle it starts, and whether typing restarts it, was not watched |
| The keyboard's texts (the prompt, the line, the cursor, the keys' labels) are each drawn twice: first a shadow of the same glyphs in 0F0F0F at alpha BF (the cursor's at 0), 0.046 to 0.069 of the scene's units right and down, then the text. The title's and the main menu's texts have none | confirmed for the draws, one frame of each of `ftb1-title`, `ftb1-menu`, `ftb1-skb` (111 shadows on 151 glyphs, none on the others). What sets the offset is not known |
| The scene draws it: UISP nodes `ed595888` (KEYBOARD) and `df51252f` (KEYBOARD2), each with a child `keys` holding a node per key, each with one child where the program writes the key's label as a text. Key nodes are named by hand, not by the grid: `key_A`, `key_1`, `key_tilde`, `key_quote` (`"`), `key_apostrophe`, `key_CAPS_LOCK`, `key_ENTER` and so on; four (`Recip`, `Switch1`, `{`, `}`) have names not found. The labels: the key's character, small letters in small, and for the others words of the program's own (not on the disc) | confirmed: the text objects in RAM point at each key's child, with its label (`skbkeys2.py`); the names by their hashes |
| The highlighted key draws with colour 8C8C8C, the others with FFFFFF. With `CapsLock` or `Shift` the labels are capitals on the same keyboard | confirmed in one frame each (the draws' colours; the pictures) |
| The prompt and the typed line are text objects on the children of `20e795b9` and `0d41ff05` under the keyboard's node (x −7.433, y 4.181 and 2.822): font `font_text_01`, size 0.0321428, white, left-aligned, with their tops as a text whose bit 4 of byte 94 is clear | confirmed: the objects in RAM; the lines' places in the picture match those of the main menu's texts at those heights |
| Enter with a name: the profile page shows it on `psProfileButton1`, then asks whether to save over the memory stick's data (NO chosen first). NO goes to the main menu; YES saves, says so and CONTINUE goes to the main menu. The main menu shows the name at the bottom left | confirmed: pictures at each step |
| A text record with the word 0086A970 at C0 shows the text of the variable whose hash is at C4. 1,346 of the 2,063 records have the mark, most with 0. In UISP three show `PROFILENAMEVAR`: `psProfileButton1`'s words (`862c9c76`), the main menu's line at the bottom left (`2fa54478`) and one more (`5a177589`) | confirmed for `PROFILENAMEVAR`: after Enter, the three records in RAM point at copies of the name (`.harness/ft/findtext.py`, state `ftb1-entered`); for other variables likely |
| The save question is asked by the script `PromptForSave` through request `MemcardHandler`; its words are in the program's own data in RAM (near 08BF6500), not in any file of the disc | confirmed: the words found in RAM and not in the extracted files |

In the engine, `formats::softKeyboards` reads the keyboards, `Ftb1Keyboard` moves the cursor and types as above, and `Ftb1Scene` opens it on request `c6450278`, puts the line into the variable on Enter and starts the script of Enter at the next step; request `a0bc6092` in a condition holds if the variable has a line. `Ftb1Frontend` shows `ed595888` while it is open, finds each key's node by the names above, darkens the highlighted key's meshes and writes the prompt, the line and the labels of keys of one character. A name typed and Enter lead to the main menu, drawn as PPSSPP draws it with the name at the bottom left: `formats::uiTexts` reads the variable a text shows, and the frontend writes the keyboard's line there. `Switch1` changes the keys to KEYBOARD2's, drawn by `df51252f` at the nodes of KEYBOARD's keys in the same cells, and `Exit` closes the keyboard and runs the script of Enter with no letters. The cursor blinks after the line as above (`cursorShown`; that it starts shown is a guess). Not done: the labels of the keys of words (the program's own, not on the disc), the shadows of the keyboard's texts, KEYBOARD2's keys of codes above a byte (no label, and they type nothing), º's glyph (the engine draws the fonts' 186), and row 5's pass over `Exit`. `Shift` holds across `Switch1` in the engine, which was not watched. The save question is not asked, as its words are not on the disc; the engine goes on as the game does after NO, and keeps the profile at once in a file of its own format (`Ftb1Profile`: what the keyboards put into variables, with a version, the disc's ID and a checksum), `ftb1-profile` in the player's data directory, which is not the game's save. At the next start the name is in `PROFILENAMEVAR` before the first script runs, so cross on the title leads to the main menu, as PPSSPP's does with a save on the memory stick (above). The scripts also ask request `0057d46d` (the hash of `ProfileHandler`) and, once after Enter, `c6ed3ce8`; what either does was not traced, and the engine counts them as not done.

## The first fix

FTB1's meshes are read (`formats::Mesh180`); next, a profile of FTB1 that hands it over, and the levels, whose word 154 the reader of levels refuses.
