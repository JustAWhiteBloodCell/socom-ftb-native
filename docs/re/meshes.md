# Objects of the first table: meshes

The objects that the first table in [parts.md](parts.md) lists. Evidence: `tools/re/check_meshes.py` on every
one (18,237 on FTB2, 11,073 on FTB1, no exceptions). For FTB2 also live, see below. Offsets are from the start of the object.
The graphics commands are the PSP hardware's public ones; a command's code is its top byte.

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Class marker | likely |
| 08 | Hash | confirmed that scroll records use it |
| 0C-6B | Eight points, the corners of a box (bounds of the mesh: likely) | confirmed |
| 80 | A command list that ends with a return (0B) | confirmed |

## FTB2 only

| Offset | Meaning | Confidence |
|---|---|---|
| 6C | 80 | confirmed |
| 70 | Two 16-bit counts of state blocks: first group low, second group high | confirmed |
| 74 | Start of the second group, or 0 if it has none | confirmed |

State blocks are 140 bytes each and start at 80, the second group right after the first. Every block starts
with command 20. After the last block come the draw lists, one per block (both groups), each at the next multiple of 64. The
bytes between two lists are not always zero, so find a list by its alignment and never by scanning. A list is
a vertex format (12) first, then only vertex, address, base, offset and draw commands, at least one draw in
the first list, and a return (confirmed). What the second group is for is unknown; it is not a pass after the others ([order.md](order.md)).

## Vertices, FTB2

After the last list, at the next multiple of 64, come the bones of the weighted lists: for each list one byte per
weight, in list order with no gap, then padding to a multiple of 4. The bytes of a list are distinct (9,324 of
9,324 weighted lists). Unweighted meshes have none. The vertices follow directly, packed in list order with no
gap, also where the format changes. The number of vertices in a list is the sum of the counts of its draw
commands. The vertex address (01) and base (10) are zero on disc in every list: the game fills them in. They do
not mean "start of the data" (confirmed).

The vertex format command is the hardware's public one. Every list has float positions, 16-bit texture
coordinates and 8-bit normals (confirmed); colors are 8888, 4444 or absent. Weights are bytes that add up to
about 128 (confirmed). All positions lie in the mesh's box, within a small tolerance (confirmed, 51,515 of 51,515
lists), so weighted vertices are stored in a pose of the whole mesh, not relative to bones (likely). In every mesh
that is not the last of its table, the vertices end within 64 bytes of the object's end (confirmed, 17,924 of
17,924). Draws are strips, some triangles, and 44 lines.

`tools/harness/compare_vertices.py` has PPSSPP draw random vertices in each of the 16 formats on the disc and
compares the texel and color used with our decoder: all equal (confirmed). Texture coordinates are unsigned
divided by 32768, then scaled and offset. Coordinates within 1/16 of a texel border were left out: there the
graphics unit's rounding decides, and it differs from ours in v. Normals have not been checked that way. In
unweighted meshes more than 98% of triangles that are counterclockwise from the outside agree with their normals
(one-off, about a sixth of the files), so the front is counterclockwise (likely).

## State block fields used for drawing

| Offset | Meaning | Confidence |
|---|---|---|
| 04 | Command 1F: fog on | confirmed |
| 0C | Command 1D: hide back faces | confirmed |
| 14 | Command E7: 1 stops depth writes | confirmed |
| 74 | Hash of the texture ([textures.md](textures.md)) | confirmed |
| FC | Color, alpha red green blue from the high byte; the material color of unlit draws ([lighting.md](lighting.md)) | confirmed |
| 100, 104 | Texture scale, floats; become commands 48 and 49 | confirmed |
| 108, 10C | Texture offset, floats; commands 4A and 4B start there | confirmed |
| 110, 114 | How far the texture has moved ([scrolls.md](scrolls.md)) | confirmed |

Live: 291 of 291 blocks at the first menu (`watch_textures.py`). In a mission 14 of 1,934 blocks had another
offset than their floats, because their textures move.

## How the game draws them

One frame of a mission, read from its display list (one-off, likely). Pixels with alpha 0 are dropped (alpha test
greater than 0), and of many placed meshes all up to 196 ([levels.md](levels.md)). Level meshes with 8888 colors: white ambient light, usually no lights, and
the vertex color as the material, so the result is the vertex color times the texture. The others, and all weighted ones, ignore vertex colors and are lit by two lights.
Front faces are the hardware's setting 0 except for some instances. Fog is on.

Compared as pictures (one-off, likely): our picture of a level, drawn with the view and projection of that frame,
against PPSSPP's screenshot, as the correlation of edges outside a message box and the player. It is 0.74. With
the picture mirrored, the camera moved by 20 units or turned, or another level, it is 0.04 or less. So level
vertices are in world coordinates with y up.

## Live evidence, FTB2

`tools/harness/watch_meshes.py`, at the first menu: 199 meshes with 291 lists in RAM. The only words of the
lists the game changed are the address and base. In every list they are the address predicted above, counted
from where the first list's vertices are: in place for 77 meshes (GLOBAL), copied to video memory for 122
(VCOMMON_DEFAULT) (confirmed).

One recorded frame of a mission, a one-off whose script is not in the repository (likely): of 2,815 vertex
blocks given to the graphics hardware, 1,392 (1,063 distinct) equal a draw's predicted bytes on disc. 231
distinct ones are from a second or later list. The rest is unexplained; effects and skinned characters are
guesses. Blocks of types 180 and 182 are interface (confirmed, in another frame: [ui-drawing.md](ui-drawing.md)).

## A mistake to remember

An earlier version took the zero address to mean that each list starts at the vertex data. It passed the box
check on every mesh, because a later list then re-read the first list's vertices, which are in the box too.
The game's own addresses showed it. Of the 231 blocks above, the old rule explains one. Do not trust a check
that a wrong layout can pass.

The same happened with weighted meshes. The vertices were said to start 64-aligned, because the box check was
skipped for them, and the parser read every one of them from the wrong place. The weights, which must add up, and
then the box, found the bones in front.

## Unknown

- Where FTB1 keeps its draw lists. Word 70 is 80 plus a multiple of 180 for 10,183 of 11,073 objects, but no
  clean draw list starts there.
- Word 04 and words 7C to 7F. Word 78 is a color ([lighting.md](lighting.md)). FTB1 vertices.
- Most of the second table's objects. They are scene nodes ([levels.md](levels.md)).
