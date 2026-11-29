# Fog and sky

FTB2 only. Evidence: `tools/re/check_lighting.py` on all 29 UNIV entries; live, `tools/harness/watch_fog.py` on three
frames of one mission and against PPSSPP's graphics unit.

The word at 180 of a UNIV entry is the offset of an object. In it:

| Offset | Meaning | Confidence |
|---|---|---|
| 160 | Color of the fog, three floats from 0 to 1 | confirmed |
| 1AC, 1B8 | Distance at which the fog hides everything, twice | confirmed |
| 1B0 | A distance no smaller; perhaps how far is drawn | guess |
| 1B4 | Distance at which the fog starts | confirmed |

Live, all 7,529 draws had these values (start and end as the hardware's end and slope). Fog is on for a draw of a
level exactly if bit 0 of word 04 of its state block is set on disc: 3,084 of 3,084 (confirmed). The seen part
of a color is the end minus the distance along the view, divided by end minus start, from 0 to 1. PPSSPP draws 256
distances like that within 1 of 255 (confirmed). The hardware does it for each vertex (public, likely).

The sky is part of the level: the first region's meshes, without fog, which are drawn first (one-off, three frames).
They are in world coordinates like the rest. Regions are drawn in the file's order and node meshes near the end (one-off). Within a
region the order is not the file's; a walk from near to far is a guess. Meshes of a second group of state blocks do not come
in a pass of their own.
