# Skeletons and skinning

FTB2 only. Evidence: `tools/re/check_skeletons.py` on all 741 weighted meshes of the disc, no exceptions; live,
`tools/harness/watch_animation.py` on two frames of one mission (7 characters). Nodes and lists as in
[levels.md](levels.md).

A weighted mesh is the mesh of a node that is a child of an object of its part's second table. No mesh has two such
nodes. Below that node is one child, the root, and below the root all bones. In file order, a node before its children
and these before its sisters, the first node carries the mesh, the second is the root, and **bone i is node i + 2**.
All 741 have 19 bones. A bone has no mesh, and its matrix is a rotation and a position relative to its parent: the
rest pose (confirmed).

The vertices of the mesh are stored in the rest pose. The bytes before them ([meshes.md](meshes.md)) say for each list
which bones its weights are for. The matrix the game gives the hardware for a bone is the inverse of the bone's rest
pose times its pose, both in the space the first node is in. Live: no bone had two matrices in a frame, and with the
rest pose undone every bone was as far from its parent as at rest, within 0.0003 units (confirmed). A wrong order of bones
is off by 8 units. Weights are in 128ths and are not made to add up (public hardware behaviour, likely).
