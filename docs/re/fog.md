# Fog and sky

FTB2 only. Evidence: `tools/re/check_lighting.py` on all 29 UNIV entries; live, `tools/harness/watch_fog.py` on three
frames of one mission and against PPSSPP's graphics unit.

The word at 180 of a UNIV entry is the offset of an object. On FTB1 that word is at 150, 140 after the lights'
start as on FTB2 ([lighting.md](lighting.md)): in all 27 of FTB1's entries it leads to an object whose color at 160
is from 0 to 1 and whose distances at 1AC and 1B4 are 300 to 500 and 615 to 800, the start below the end (`likely`:
a survey of the disc, not compared with PPSSPP). There, unlike FTB2, 1B0 equals 1AC and 1B8 is up to 20 less
(`guess` that 1AC is still the end). In it:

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
They are in world coordinates like the rest. The order of everything else is in [order.md](order.md).
