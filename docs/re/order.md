# The order a level is drawn in

FTB2 only. Evidence: `tools/re/check_levels.py` on all 591 regions; live, `tools/harness/watch_order.py` on 15 frames from
three places of one mission, where every claim below that says confirmed held each time.

Cells ([levels.md](levels.md)) are a tree. Words 2 to 5 of a cell are how many cells farther on its up to four children are, or 0.
The first cell is the root, every cell has one parent, and the file's order is parents first and children in order (confirmed,
all 591). Words 1 and 9 are zero. Bit 2 of word 00 is set in the first regions of a level and in no later one (confirmed).

1. Regions in the file's order. In each, the tree is walked: where a cell is entered its meshes are drawn, where it is
   left its placements (confirmed). Blocks of a mesh come in order, the first group before the second (confirmed). What is
   out of sight is left out, which was not looked into.
2. After the regions with the bit, and before the others, the meshes of the nodes in the world's list at 110 and of nodes below
   them (confirmed for one node with one below it).
3. After the regions, other node meshes, and then characters (one-off).
4. At the end, the translucent blocks of listed meshes, the farthest first, by the distance from the camera to the mean of
   the eight points at 80 of the state block (confirmed, 106 of 106). Those of placements and nodes are drawn in their place.

A block is translucent if it is of the mesh's first group and has bit 24 of its word 118, or an alpha (low byte of 6C) below
FF, or a texture with bit 2 of byte 2A or blend mode 0 or 1. The game keeps this as bit 25 of word 118; it is what this
says for 1,714 of 1,714 blocks (confirmed). Read from the code: it looks at the first group only.
