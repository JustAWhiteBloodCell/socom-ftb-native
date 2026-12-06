# Levels: what an ISLE entry draws, and where

FTB2 only. Evidence: `tools/re/check_levels.py` on all 29 ISLE and 315 ASST entries, no exceptions; live,
`tools/harness/watch_levels.py` on two frames of one mission. Offsets are from the start of the entry unless said
otherwise; the world object, regions and cells are in the part ([parts.md](parts.md)). Little-endian.

## Scene nodes

The second table's objects, the world, and the nodes below the world start alike. The table is for the nodes below
the world, 37,548 on the disc; the world itself differs in its later words.

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Class marker | likely |
| 04 | Hash. The CRC-32 of a name for at least 78 nodes of one level, whose names the level's ZRDR entry has as text (one-off) | likely |
| 10 | 4x4 matrix relative to the parent, rows of four, position in the last row; the last column is 0 0 0 1 | confirmed |
| 50, 54 | Children: begin and end of a list of offsets | confirmed |
| 60, 64 | Collision polygons: begin and end of a list of offsets ([gameplay-collision.md](gameplay-collision.md)) | confirmed |
| 88 | Offset of a second-table object this node is an instance of, or 0 | likely |
| 98 | Bit 0: shown. The other bits are unknown | confirmed |
| 9C, A0 | Meshes: begin and end of a list of offsets. No node has more than one | confirmed |
| B4-C8 | A box, lowest then highest corner, around the node's collision polygons as stored | confirmed for nodes with polygons |
| D0 | Color, alpha red green blue from the high byte; becomes the ambient light | confirmed |

A mesh of a node is drawn with its node's matrix times those of all its parents. It is drawn only if the node and
all its parents are shown. No node has two parents, and the world's are the only ones without (confirmed). The
list at 110 of the world repeats some of its children. 256 nodes are hidden on disc; with their children that is
303 of the 1,991 nodes with a mesh.

## World

The last object of a part's second table has one child with the part's hash: the world. Exactly one part of every
ISLE has one, and no ASST part (confirmed).

| Offset from the world | Meaning | Confidence |
|---|---|---|
| 154 | 64, the most regions | confirmed value |
| 158 | Number of regions | confirmed |
| 160 | That many offsets of regions, **from the world** | confirmed |

Regions ascend, are aligned to 16 and lie between the world and its list of children (confirmed).

## Region

Offsets in this section are from the start of the region.

| Offset | Meaning | Confidence |
|---|---|---|
| 10 | Center and radius of a sphere | likely |
| 20 | 40, the start of the cells | confirmed |
| 24 | Start of the mesh list, or 0 if it is empty | confirmed |
| 28 | Start of the placements, or 0 if there are none | confirmed |
| 00 | Bit 2: drawn before the others ([order.md](order.md)) | confirmed |
| 04-0F, 2C-3F | Unknown | unknown |

Cells are 24 bytes, up to the mesh list, or to the placements if there is no list (with less than 24 bytes of
padding). The mesh list is one offset (from the start of the entry) per mesh. Placements start at the next multiple
of 16. The region ends with them, rounded up to 16, where the next one starts (confirmed, 562 of 562).

## Cell, twelve 16-bit words

| Word | Meaning | Confidence |
|---|---|---|
| 0 | First of its meshes in the region's list | confirmed |
| 2-5 | Children, see [order.md](order.md) | confirmed |
| 6 | Number of its placements | confirmed |
| 8 | First of its placements | confirmed |
| 10 | Low byte: number of its meshes | confirmed |
| 11 | Bit 11: it has meshes | confirmed |
| others | Unknown, probably visibility | unknown |

The cells' ranges follow each other, so they use up both lists in order (confirmed).

## Placement, 60 bytes

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | 4x4 matrix as in a node; the last column is 0 0 0 1 | confirmed |
| 40 | Offset of a mesh of the part | confirmed |
| 44 | Color, alpha red green blue from the high byte; becomes the ambient light | confirmed |
| 48 | FFFFFFFF, or a small number | unknown |
| 4C | Byte: 01, 05, 0D, 15 or 1D. Bit 2: only alphas above 196 are drawn, see below. The other bits are unknown | confirmed |
| 4D-4F | Leftovers | likely |
| 50-5F | Unknown | unknown |

**Alpha test.** Pixels of a placement with bit 2 are drawn if their alpha is greater than C4 (196) of 255; those of one without
it, of listed meshes and of nodes if it is greater than 0 (confirmed, all 2,808 draws of placements and 3,265 of others in one frame each of four missions,
`watch_levels.py`; where the list had not set the test yet it was left out). 4,215 of the 6,749 have the bit. Placements that the game fades, seen as an ambient alpha below FF,
have the test of 0: 12 draws of one mesh, with byte 0D, in the frame of one of the missions (likely). On the disc the alpha of
every placement's color is FF (confirmed); what fades which of them, and how far, is unknown. 15 was not seen drawn. It matters as textures of plants have faint pixels all over: one of a bush
has an alpha of 6 in 3,992 of its 8,192, which would else hide what is drawn after it (one-off).

There are 6,749 on the disc, 6,065 of them pure rotations, the rest scaled or sheared, none mirrored. No mesh is
listed twice. **Every mesh of a level is exactly one of listed, placed or on a node**: 3,815, 611 and 835 (confirmed,
29 of 29 levels).

## Fireteam Bravo 1

FTB1's levels have the same parts, scene nodes and world as FTB2's ([ftb1.md](ftb1.md): one part with a world in each of its 61 ISLE entries),
but **no regions**. Static, all 61, by the parser of `tools/re/check_levels.py` (one-off scripts, not kept):

| Finding | Confidence |
|---|---|
| The world's words 140 to 150 are as FTB2's: 0, then three times one offset, then 0 | static, 61 of 61 |
| Word 154 is not 64: it differs in each level, and in 33 of 61 it lies between 08000000 and 08800000, as if it were an address of memory left in the file. Word 158 repeats word 14C in 57, and word 15C is 0 in 57 | static |
| There is no table of regions: words 164 to 190 are 0 in all 61, where FTB2 has the offsets of its regions from 160 on | static, 61 of 61 |
| So none of a level's meshes is listed in a region or placed by one: all 8,213 are on nodes ([ftb1.md](ftb1.md)) | static |

So for FTB1 a level is its tree of nodes alone: what [Region](#region), [Cell](#cell-twelve-16-bit-words) and
[Placement](#placement-60-bytes) say is FTB2's, and a reader of FTB1's levels must not ask for them. What FTB1 has in their place, and how its
game decides what to draw, is below.

In the game (one-off, `.harness/gp/ftb1world2.py` and `ftb1cull.py`, not kept: FTB1 booted into its first mission, CHILE_VILLAGE, through a new
profile and the campaign's menus): the level's world is in memory, found by its hash and its matrix, the identity. **Word 154 is as in the file**
(08536B78) while the mission runs, so the game neither writes it nor counts by it. Words 140 and 150 have become addresses, 144 to 14C (in the file
three times one offset) are 0, and word 160 has gained bit 200000; the words where FTB2 has its regions stay 0.

Which meshes the game draws was not seen. Its tree of nodes, walked in memory (2,283 nodes, 470 with a mesh), changed but in matrices of moving
things and in two words, as the player turned round: word 7C of 126 of the nodes with a mesh, whose values grow (0, FFFFFFFF, or a number like
27582 that is later 28661), and word 0C of 167. Word 7C is likely a mark of when a node was last seen or drawn, so that the game would choose
nodes by the view; that is a guess. For what is on the screen, drawing every node that is shown with its parents, as FTB2 does with its nodes'
meshes, is likely the same.

FTB1's nodes have **no color**. Word D0, FTB2's ambient color, is 0 in 8,475 of the 8,732 shown nodes with a mesh
in the 61 levels; the other 257 are all in the `UI/` levels and the multiplayer `OCN_2.ZDB` entries, and hold floats
such as 1,000,000 and 3,000,000, not colors. In the first campaign level no other word of the node from 60 to 11C
has the alpha of a color, where FTB2's D0 has it in all 959 (static, one-off scans over the engine's reader, not kept).
Multiplying by D0 as FTB2 does draws every FTB1 level black, so the engine leaves FTB1's vertex colors as they are.
That this is how the game draws them is likely: the level then looks as PPSSPP's picture of the same mission does,
in its colors and its baked shading (one-off, by eye; the same camera was not matched).

## Live

One mission, three places in it, one frame each (`watch_levels.py`). All of: 1,904 draws of listed meshes used the
camera's matrix alone; 1,068 draws of placed meshes a matrix and an ambient color of one of their placements; 112
draws of node meshes a node's composed matrix and its color, with the node and its parents shown in RAM. So listed
meshes are in world coordinates. The colors multiply the vertex colors. In eleven more views of one place (one-off)
all 1,382 draws of node meshes matched. One object differed from its node when the player was put down next to it, so it probably moves.

The third place was reached by writing the player's position to RAM (one-off), because no node with a mesh was in
view where the mission starts.

## What the game shows

A mission hides some nodes when it starts ([actions.md](actions.md)). Of the nodes with a mesh near the player, the 13
drawn have the shown bit on the way up in RAM and the 36 never drawn do not (one-off).

## A mistake to remember

An earlier version said the game places these meshes at run time, because their nodes' matrices are at the origin.
They are relative to parents that had not been followed.
