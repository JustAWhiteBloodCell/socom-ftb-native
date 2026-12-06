# Skeletons and skinning

FTB2 only. Evidence: `tools/re/check_skeletons.py` on all 741 weighted meshes of the disc, no exceptions; live,
`tools/harness/watch_animation.py` on two frames of one mission (7 characters). Nodes and lists as in
[levels.md](levels.md).

A weighted mesh is the mesh of a node that is a child of an object of its part's second table. No mesh has two such
nodes. Below that node is one child, the root, and below the root all bones. In file order, a node before its children
and these before its sisters, the first node carries the mesh, the second is the root, and the others are the bones.
All 741 have 19 bones.

**A bone's number**, which the mesh's bone bytes name it by: word D4 of each bone leads to a word whose high half is 2 and whose
low half is the number, 0 to the count less one, once each. The first two nodes have none (word D4 is 0, or leads to a word
whose high half is not 2: 100FF for the first). Confirmed: `check_skeletons.py` on all 741, and on FTB1's 890. On FTB2 the
numbers are always the file order, so bone i is node i + 2; on FTB1 285 skeletons have them in another order, and the engine
goes by the number. With the file order those characters' skin tore apart under a clip; with the numbers it does not (seen,
the viewer, `VCOMMON_P323.ZDB` mesh 2 under clip 12). A bone has no mesh, and its matrix is a rotation and a position relative to its parent: the
rest pose (confirmed).

The vertices of the mesh are stored in the rest pose. The bytes before them ([meshes.md](meshes.md)) say for each list
which bones its weights are for. The matrix the game gives the hardware for a bone is the inverse of the bone's rest
pose times its pose, both in the space the first node is in. Live: no bone had two matrices in a frame, and with the
rest pose undone every bone was as far from its parent as at rest, within 0.0003 units (confirmed). A wrong order of bones
is off by 8 units. Weights are in 128ths and are not made to add up (public hardware behaviour, likely).
