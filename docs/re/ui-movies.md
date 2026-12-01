# Interface: movies (FSHl entries)

FTB2. Every menu and most of the HUD is a **Flash 4 movie** (the language and timeline model of public SWF 4), compiled into
flat records. Static: `tools/re/check_ui_movies.py`, all 5 libraries and 100 movies, no exceptions; wrong strides and jump bases fail.
Live: the game loads an entry as it is and turns stored pointers into addresses, in the order given here (one-off, one movie, all 375 changed words);
drawing is in [ui-drawing.md](ui-drawing.md). Little-endian. Stored pointers are rests of the build tool: **never follow them**,
everything lies in the order below. FTB1 not looked at.

## Library

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Zero bytes at the end of the entry; work memory for the player | zeros confirmed, use a guess |
| 04 | Where those start | confirmed |
| 08, 0C | Number of movies, offset of their list of offsets | confirmed |
| 10, 14 | Number of textures, offset of their list (28) | confirmed |
| 18, 1C | Offset and number of fonts ([ui-text.md](ui-text.md)) | confirmed |
| 20, 24 | Offset and number of pairs, in one library only (18): 80000000 plus a number, a hash | unknown |

Textures are records as in [textures.md](textures.md), 24 of 225 with the formats **9 and 10** (DXT3 and DXT5). All libraries have their own textures; a surface names one by its number in the list.

| Library | Where | Movies |
|---|---|---|
| `flash_sp_items` | `UI_FLASH/FLASH_SP.ZDB` | 66: menus, multiplayer lobby too |
| `flash_items` | `FLASH.ZDB` | 18: HUD and in-mission screens |
| `flash_mp_items` | `FLASHMP.ZDB` | 14: the same for multiplayer |
| `loadscreen_items` | `LOADSCRE.ZDB` | 1 |
| `flash_movie_items` | `UI_MOVIE/FLASH_MO.ZDB` | 1 |

100 movies, 85 different hashes. A movie's hash is the **CRC-32 of its name with `.swf`**: names in the data and code match 59
(one-off; used by every live script here). The popup is one of the unnamed ones (8737774D).

## Movie

Head, 32 bytes: hash; size S after the head; own address twice (offset + 20 on disc); size F of the first part; S << 8; two zeros. Then the first
part (F bytes), then meshes (the rest). All confirmed. Offsets from here on are from the first part.

| Offset | Meaning |
|---|---|
| 00 | 4, the version; high half: frames a second times 256 (5 to 80, 30 in 70 of 100) |
| 04 | Stage, width 9600 and height 5440: 480 by 272 pixels of 20 units |
| 08, 10, 18, 20, 28, 30, 38 | Numbers (a stored pointer follows each): dictionary, shapes, fonts, kind 4 (always 0), texts, buttons, clips |
| 40 | Stored pointer: the main timeline |
| 44, 4C, 54 | Numbers, 16 bits (high half is rest): matrices, colors, bytes of strings |
| 68 | Number of hashes, 16 bits |

A clip or button only holds things that the dictionary has before it (one-off: all 2,528; the engine asks for it).

Then, from 6C, with no gaps, each aligned to 4:

1. Dictionary: 16-bit kind and 16-bit index. Kinds: 0 nothing, 1 shape, 3 font, 5 text, 6 button, 7 clip. Each thing is named once.
2. Shapes, 8 bytes: number of its mesh (n + 1), number of layers, pointer. Then their layers, 8 bytes: color, FFFF, 0.
3. Fonts, 40 bytes: word 4 is the string of a name. They have no glyphs; texts use the library's.
4. Texts, 36 bytes ([ui-text.md](ui-text.md)).
5. Buttons: heads of 12 bytes (pointer, pointer, number of handlers), then for each its timeline of four states, its handlers (16 bytes:
   size of the code, pointer, condition, rest) and their code. A condition is one bit ([ui-menus.md](ui-menus.md)).
6. Clips: all heads, then their contents one by one.
7. The main timeline, head and contents.
8. Matrices, 20 bytes: a, b, c, d as 16.16, then x and y, 16 bits. A point goes to (a x + c y + tx, b x + d y + ty).
9. Colors, 8 bytes: red, green, blue, alpha, 256 is 1. They multiply; there is nothing to add.
10. Strings, zero ended. Places in them are 16-bit offsets.
11. Hashes of texts ([ui-text.md](ui-text.md)).

A **timeline** head is 24 bytes: frames, layers, frames with code (16 bits each), a box (4 x 16 bits: left, top, right, bottom, likely), 16 bits of unknown, two pointers.
Contents:

- Layers, 8 bytes: depth, number of keys, pointer. Depths ascend.
- Keys of each layer, 12 bytes: frame, dictionary number, matrix, color, string of its name or FFFF, 0. Frames ascend. A key holds until the next; number 0 (kind nothing) ends what was there (likely).
- Frames with code, 12 bytes: frame, number of codes, pointer, label string or FFFF, 0; then heads of 8 bytes (size, pointer) and the codes, per frame.

There are no masks and no morphs (confirmed: no such field or kind is used).

## Code

Instructions are one byte; those from 80 on have operands, **without** the length that SWF stores. All 3,254 codes parse to their end and end
with 0, all 5,722 jumps lead to instructions (confirmed).

| Opcode | Operand |
|---|---|
| 81 | 16 bits: frame |
| 83 | Two 32-bit strings: what to call, its argument |
| 8B, 8C | 32-bit string: target, label |
| 96 | Type byte 0, then 16-bit string and 16-bit **text number** (one of the two is 0); or type 1, a float |
| 99, 9D | 16 bits, signed, from the end of the instruction: jump, jump if true |
| 9A, 9F | One byte |

The others on the disc: 6, 7, 0A to 0F, 10 to 15, 17, 18, 1C, 1D, 20 to 23, 26, 32. Their numbers are SWF 4's, and reading them with
its meanings (play, stop, arithmetic, compare, get and set variable, properties) gives sensible programs. The engine runs them so, and seven movies
play as in PPSSPP ([ui-menus.md](ui-menus.md)), which confirms those that these use; not each was tested alone.

Not as in SWF 4, **a text that is no number is true if it has letters**, and 0E takes one that has letters as equal to the same text only, and to no number, while nothing is 0 (likely: the armory's movie asks `selectionSuffix` for being there and for being one of its words, and with SWF 4's numbers every two words are the same and none is there, so no item could be changed; and with 0 for a slot that has no such word it asks whether that is one of the words, and where it is, strikes could not be changed. In the game both can).

## Meshes

Offsets from their start. 3; number of meshes; 10; filler. Then a list of offsets. A mesh: an id (the SWF one, not used here), number of surfaces,
offset of the list of their offsets, EEEEEEEE. A surface, 24 bytes: primitive, vertex type, offset of vertices, their number, texture or
FFFFFFFF, color (alpha, red, green, blue from the top byte). All confirmed. Mesh 0 is the stage's rectangle; of it no draw was seen.

| Vertex type | Bytes |
|---|---|
| 180 | x, y, z floats in units of 1/20 pixel, z 0; no texture |
| 182 | u, v (16 bits, 8000 is 1), then the same |

A shape has at least one surface for each layer, in order and with its color. Surfaces may be more: the tool split some.

## Wrong turns

- The shapes' first word was taken for a dictionary number. It fails in 98 movies: it is the mesh.
- Counts were first read as 32 bits: in 20-odd movies the high halves are rests (bits of other text).
- A pushed string above FFFF looked like a bad offset. It is a text's number in the high half.

## Unknown

Pairs at 20; 16 bits before a timeline's pointers; `MINl`, `MSNl` and `CCCD` entries, which menus surely read; what the four word-18 names of fonts are for.
