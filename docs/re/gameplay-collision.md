# Gameplay: what the player collides with

Evidence: static, `tools/re/check_gameplay_collision.py` on all 29 ISLE entries of FTB2, no exceptions; live,
`tools/harness/watch_gameplay_collision.py` in one mission, 17 of 17 claims on three runs, which walk different ways. Little-endian, offsets from the start of the
entry. Parts and second-table objects are in [parts.md](parts.md). FTB1's layout is the same; its differences are below the polygon table.

## Where it is

The level's ISLE entry itself, in the same scene nodes that hold the matrices and children. No separate file.

| Finding | Confidence |
|---|---|
| The world object is the only child of the last object of a part's second table, and has the part's hash; its children are nodes | used by the checker |
| A node has its 4x4 matrix at 10 (rows, position last), children at 50 and 54 (begin, end), **polygons at 60 and 64** (begin, end), a prototype at 88 or 0, and a box at B4 (lowest) and C0 (highest) | confirmed for lists and box |
| Polygons are in the node's coordinates; the node's matrix and its parents' apply | confirmed live |
| A node with a prototype also has the prototype's polygons, without the prototype's own matrix | `likely`: a player was stopped by such a wall twice, at 6.88 and 5.69, not at 6.3 |
| Raising the polygon under the player by 4 in memory raises the player by 4.00; raising another nearby polygon does nothing | confirmed |

While moving, the game reads a grid of 300-unit squares at the world's address + 2300, then lists of nodes, then only the
polygons it needs (one-off). It is an index; an engine can build its own. The words at 70 and 74 of a node and 134 bytes
between list and polygons look like another (`guess`).

## Polygon

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Class marker, one value | likely |
| 04, 08 | Unknown; 04 looks like a set of bits, 08 may say which word of it | unknown |
| 0C | Bits 2 to 9: number of corners, 3 to 8 in FTB2 (FTB1 below). Bits 10 to 17: material, 8 bits, a record of MATL. Bit 19: walked through (below). Bits 27 to 31: the record of the ambient palette that plays over it, 0 for none ([sound-list.md](sound-list.md)). Rest unknown | corners confirmed; the palette's bits confirmed; material's width and bit 19 likely |
| 10 | Unknown; a bit is set at run time | unknown |
| 14 | Offset of the corners: the next multiple of 16 after offset 18 of the polygon | confirmed |

A corner is three floats and a zero word. The next polygon starts where the corners end. 310,993 polygons; the two
controls (the count one bit up, 12 bytes per corner) match none. Every corner is in its node's box. 543 of the 62,449
polygons with more than three corners are more than 0.5 from flat, so treat them as triangles. Winding is not reliable
as up or down.

FTB1's polygons are laid out the same way, with two differences in what they hold. `check_gameplay_collision.py` run on its
disc passes every layout claim over 189,363 polygons in 61 worlds, the controls included, but these two:

| Finding | Confidence |
|---|---|
| One polygon has 11 corners: a flat floor at height 2.7 in MOROCCO_GRAND's ISLAND_G, its corners going round its edge. The rest have 3 to 8. So 8 is not a limit of the format; a reader takes the count's eight bits as they are | static: the next polygon starts where its 11 corners end, and they lie in their node's box |
| The fourth word of a corner is zero in only 454 of FTB1's polygons, against all of FTB2's. Most values are a few bits (1000, 10000000, 10001000 and the like, in hex), some look like leftover bytes. Whether the game reads it was not looked at; the engine does not | static, the count; what it is unknown |

Nothing in the polygon was found to say who collides with it. Walls with different values in bit 0 of word 10, in bits 0
and 1 of 0C, and in its upper half all stopped the player (one-off, 24 walls).

## Rules

| Finding | Confidence |
|---|---|
| The body is a **sphere of radius 6** whose lowest point is the position: standing on a plane, the feet are at plane + 6 (1/ny - 1) | confirmed: 24 of 24 chosen slopes within 0.05; radius 5, 7 or 0: none |
| Walking about, that sphere touches the nearest polygon within 0.05: 147 of 149, 148 of 148 and 146 of 149 spots. 37 units off: 11 to 20 | confirmed |
| **Material 15** does not hold the player where there is ground below: it is waded through. Four such surfaces made material 11 or 12 in memory held it | confirmed |
| **Material 21**: the player rests 0.8 lower. The same ground made material 21 in memory did that, made material 12 not | confirmed |
| Slopes up to **40 degrees** (ny >= 0.7660) are ground. 0.7648 slides, 0.7666 stands | confirmed |
| Steeper: move state 5, the player slides down | confirmed, the speed was not measured |
| **How fast a slide gains, Fireteam Bravo 1**: 235 (sin − 0.8 ny) a second each second on every face too steep to stand on, with no face of no friction (Fireteam Bravo 2's player has none under 0.695 up, *The teammate on steep ground*). Put at the middle of the three largest real faces near CHILE_VILLAGE's start (ny 0.648, 0.605, 0.68), the game's player goes 8.4, 9.9 and 6.9 downhill in 2/3 s, gaining about 59, 74 and 46, against 57, 73 and 44; the engine's went 16.0, 30.1 and 13.2 with the second game's rule. Where on a steep face the feet rest also differs: sliding, the game's are on the face's plane, 0.00 to 0.02 over it every frame on all three faces, as the game pushes the body out level until its feet are on any face less up than 0.766, with no lower limit (a face of 0.603 held them all the way down); the teammate goes through the same pass. Fireteam Bravo 1's engine does so (`Rules::feetOnFace`), meeting walls there as a body whose sphere rests on the face would. On slopes that hold the player they rest 6.0 (1/ny − 1) over the plane, a sphere of radius 6 as Fireteam Bravo 2's: ny 0.773, 0.776, 0.868, 0.898, 0.931 and 0.980 gave 1.76, 1.74, 0.91, 0.68, 0.45 and 0.12, each within 0.03 of it, put on at 0.3 or at that height | confirmed for the gain and the feet on the plane, the game by `tools/harness/watch_ftb1_mate_steep.py`'s faces, the engine by `socom_play CHILE_VILLAGE --at` the same places with `SOCOM_TRACE=1`, one run each; the push out level from the reader's notes, from the code and one harness run (`likely`) |
| **Down to ny 0.44 (64 degrees) a face is slid down; from 0.435 it is a wall.** Put on a face 40 up, the player was in move state 5 on faces of ny 0.70, 0.60, 0.50 and 0.44, and in state 2, falling, on 0.435, 0.40 and 0.25; from 0.60 on, down at its foot within a second. Sliding, the feet stay 1.7 (0.60) to 5.1 (0.45) over the face, as the spheres that keep off walls hold the body, not the sphere at the feet. So the limit is between 0.435 and 0.44, likely cos 64 degrees (0.4384) | confirmed, `tools/harness/watch_gameplay_steep.py`, faces built in the first mission |
| Straight up a slope, speed is multiplied by **ny squared**; across and down it is not. Movement follows the surface | confirmed: 37 of 37; other angles unknown |
| Walking head on into a wall stops the player **6.3** from it | confirmed: 11 of 24 walls, the others had something in front or were walked past |
| Standing still the player is not moved to fit the ground. A raised player that does not move stays up | one-off |
| **Edges are stood on, in the air.** The sphere rests on the edge of what is lower than a step with its middle, and the feet, beside it: put still 2, 3, 4 and 5 in front of the top edge of a desk 5 high, at the height the sphere rests there (4.66, 4.20, 3.47, 2.32 over the floor), the player stayed for a second within 0.22 of it, and walking along the edge for 0.4 s did not change that | confirmed, `tools/harness/watch_gameplay_edges.py`, desks built in the first mission (UCUS-98645, PPSSPP at the pinned revision) |
| **Not on the edge of a face too steep to stand on.** In the first disc's MOROCCO_CONVOY, written at (961.30, -212.17, 4390.21), where the sphere would rest on the top edge shared by faces of ny 0.584 and 0.689, 5.9 beside the feet, the player was at -212.65 within a frame and stayed 1.5 s, written there or 0.3 higher: that is the sphere on the floor's own edge 1.6 away (ny 0.978, -212.666). The engine rests the sphere on an edge of faces under 0.766 only where nothing that can be stood on is within a step (6.5) below it, as on the seam of a steep ridge; without that, fuzzed players on such seams in POLAND_MINE and OLYMPIC_CAMP were put back at the start (a guess: the game was not watched there) | one-off (one spot, two writes); the second disc not tried |
| **A step is rolled up, not stepped up.** Walking at risers of 2, 4 and 5, the feet rise from about 6 in front of the edge, as high as the sphere resting on it, within 0.1 (a step of 5: 1.25 at 5.56 in front, 3.88 at 3.49, 4.86 at 1.29) | confirmed, the same script |
| **A step of 6 is not climbed**: the player rocks on its edge, 3.2 to 3.5 in front, its feet 4.9 to 5.4 high, back and forth twice a second. With the ledges of 8 and more of [gameplay-player.md](gameplay-player.md), what the sphere of radius 6 rolls up is lower than its radius. Where between 5 and 6 it ends was not measured | confirmed for 6 and 5, the same script |
| **Over nothing at all, the player is put back where the mission began them, at once**: in the third mission, put in a gap 16 wide between the two sides of a thick wall at (591, -1480), where no polygon is above or below, at 8 or 30 over the ground's height, they were at the mission's start (826.4, -31.8, -2490.4) within 0.03 s, not falling first. The engine does so (`Player::home`, set where the mission starts them; in `fallDown` when no polygon is below, however steep: over a face too steep to hold, as in VILLA at -5.5 54.1 -298.8 (ny 0.601), the game slides the player down it, and the engine has them fall down it, kept off it by the wall spheres); that their way is set back too is ours. Put 400 over the ground nearby, they fell as usual; put on the ground on either side of the wall, they stood. The same in the first mission: at 8 places with no polygon below (on the ridge near (277, 262, 223), and far off the map as at (0, 450, 600) or (1700, 290, -3895)) the player was at its start (-279.2, -23.9, 0.5) within 50 ms; with ground even 350 below, they fell and landed (at (100, 450, -300) on 104, the engine's 104.4). Only the start was seen as the target; a last safe place that happened to be the start is not ruled out | confirmed, `.harness/gp/gaptest.py` (not kept), one run each; the first mission one run each by the QA session's drop.py (not kept) |
| A spot of ground made material 15, with nothing below it, still held the player | one-off |

Each run left out 91 to 92 of its 240 spots: those on material 21 or within reach of something too steep. Both are decided
from the level, not from the fit. The few misses kept are 0.07 to 0.10 too low, where two slopes meet; why is unknown.
Material 9 behaved like 21 in one test; a number that no polygon of the level uses crashed the game.

## Along a wall

Met at a slant, a wall leaves the player the part of the step along it, as in the engine (contact.md). But **what a wall leaves
of a frame's step is not gone if it is shorter than 0.1**: met nearly head on, the player stops dead.

| Finding | Confidence |
|---|---|
| In FTB2's first mission, at walls built 25 ahead (contact_arena.py), the game's player stopped dead at 6.3 from an upright wall turned 5 and 6 degrees off head on at full stick (64.37 a second), 8 at 3/4 (44.2) and 15 at half (24.6), and went along it at 7, 10 and 20. So it is not the angle but the speed along the wall, 64.37 sin 6 = 6.7 stops and 44.2 sin 10 = 7.7 goes. Faces leaning back (ny 0.42 and 0.3) turned 5 the same | confirmed, `tools/harness/compare_walks.py` ("nearly head on"); the engine matches since the change |
| Per frame: walking at 6.5 degrees full and 17.5 half, near the edge, the player went along in some frames and not others. Every frame it moved, it moved 0.1001 or more; in frames it did not, its step along the wall would have been 0.095 to 0.104. So the limit is a length per frame, 0.1, and how fast along a wall stops the player depends on the frame's length | likely: two runs of about 170 frames each, frames of 12.5 to 15 ms under the harness |
| The engine's step is 1/60 s, the game's frame at its usual rate, so there under 6 units a second along a wall is not gone. Under the harness the game's frames are shorter (13.5 ms), its limit 7.4 a second, and walks between the two differ (turned 6 at full, 15 at half) | likely |
| FTB1 the same: held ahead from `qa-ftb1-o39-free.ppst` in CHILE_VILLAGE, the player meets a face of ny 0.42 about 5.5 degrees off head on at (2221.9, -35.8, 2487.5) at 6 s and stays within 0.1 for 4 s; met at about 26 degrees it goes along it and up over the rocks to (2220.7, -25.8, 2442.3). Walked west from there along z 2496 the game's player stops at (2132, -51, 2496), 6.2 from an upright face of material 2 at x 2125.8; the engine's stops at (2132.2, -50.8, 2496.0) from x 2150 and from x 2170 (`socom_play CHILE_VILLAGE --at X -45 2496 270 --do 300,0,1,-`) | confirmed, `tools/harness/watch_ftb1_rock_face.py` for the first; the second one-off; the west walk one run each, the game's turned by hand |
| FTB1 at walls built 25 ahead in CHILE_VILLAGE, frames of 16.7 ms: at full stick the player stopped at 4 and 5 degrees and went along from 6 (along the wall 0.094 and 0.112 a frame); at half (24.2 a second) it stopped at 10 and went along from 15 (0.070 and 0.104). Every frame it moved along a wall it moved 0.1026 or more | confirmed, `tools/harness/watch_ftb1_rock_face.py` (5 and 6 full, 10 and 15 half) |
| FTB1's player stops **6.20** from an upright wall, not FTB2's 6.3: at all 13 built walls, and 6.2 from a face of the level at x 2125.8 in CHILE_VILLAGE. The engine has it by game (`Rules::wall`) | confirmed, the same watch |
| Whether the same limit holds for the teammate and other people is not known; the engine gives it to the player only. `sim::slideAlong` is that walk for anyone, at their own distance from walls. The game's teammate is held otherwise, by one probe (*The teammate at walls*) | open |

**Looking ahead along a wall.** The game moves a body by a swept sphere of radius 6.1 (FTB1) with a skin of 0.1, which is
why it rests 6.2 from a wall. What a wall leaves of a step is moved along it in a second pass, and that pass looks ahead along
the slide by its length and 10 more. If the sphere would meet another face within that, the slide becomes
min(slide - 0.1, along - 0.1 / (across + 0.001) - 0.001), `along` how far the sphere goes before it touches and `across`
how squarely the face meets the way; what is then left of the slide is dropped, as it is 0.1 or less. So along a wall that
bends towards the player each step is 0.1 shorter, and they stop 6.2 from the second face. The 0.1 limit above is the same
pass: a leftover of 0.1 or less is not moved.

| Finding | Confidence |
|---|---|
| In FTB1's MOROCCO_CONVOY, held ahead from the start, the player slides along an upright face A (normal -0.153, 0, 0.988) at 0.157 a frame, the whole of the step's part along it. A bends 5 degrees into face B at (4316.9, 4783). From the frame where the player is 7.0 from B's plane (B's polygon still 11 away), every step is the whole minus 0.1, within 0.0003 over 156 frames (a scale of it fits ten times worse), until they stop 6.2 from B | confirmed, `tools/harness/watch_ftb1_creep.py` |
| With B made material 5 in memory (walked through), no step is shorter; moved 3 away, none is before the corner | confirmed for walked through, the same watch; moved one run |
| The radius 6.1, skin 0.1, the look ahead of 10, the formula and at most 4 passes, each going on only while what is left is over 0.1 long | likely: the reader's notes from the code (resolver, FTB1) |
| The engine looks ahead along what the wall leaves (`Ground::reach`) and takes the same min; faces it already slides along, by their plane, are left out. MOROCCO_CONVOY in `socom_play`: shorter steps from x 4325, as the game's, stopping at (4316.3, 4789.2) against the game's (4316.12, 4789.17) | likely, one run; the FTB2 course is the same before and after |

At 0.3 of the stick (8.2 a second) the game's player stops 3 to 4 short of where the engine's does at walls turned 30 and 45,
before and after this change; why is not known.

**The teammate at walls.** It is not held by walls as the player is: it has no spheres. Each frame, in both games, it sends one
level probe from its feet raised 6.5 to where its step takes it and 4.9 on along its way (1.4 × 3.5; 1.4 × 8 prone in some acts,
1.4 in move mode 11), then cuts its step, then moves, all in that frame. Where the probe meets a face less up than cos 40 (0.766),
that face counts as a wall by its normal made level, and the step loses all of its part into the wall; what was along it is kept,
with no drop under 0.1 and one pass. So the teammate stops at the last place whose probe had not reached the wall: from 4.9 to 4.9
and one step times the cosine of its way to the wall's normal from it, where in that range depends on where it began. It then
creeps along at the sine of that angle, and near a wall re-plans ([gameplay-ai.md](gameplay-ai.md), *On edges, steps and walls*,
has how it follows). The engine has it as `sim::probeWall`.

| Finding | Confidence |
|---|---|
| The probe, its height, reach and wall slope, the order of a frame, and the step's whole part into the wall taken away: Fireteam Bravo 2's mover and contact pass, and Fireteam Bravo 1's mover (the same 1.4 × 3.5) | the reader's notes, from the code and harness breakpoints (`likely`); Fireteam Bravo 1's cut from the code only |
| Fireteam Bravo 2: a wall 300 wide and 40 high built 12 ahead, turned 0, 20 and 45 degrees, the player put 10 beyond it walking on, the teammate 14 before it: it first stops at 5.36, 5.34 and 5.30 times the cosine, with a step of about 0.57, so in 4.9 to 5.47. At 70 degrees it walks nearly along the wall, comes to 0.96 of it and is never stopped. After the first stop it goes to and fro along the wall, 1.98 from it at the nearest, as it re-plans | confirmed, `tools/harness/watch_gameplay_mate_walls.py`, every frame |
| Fireteam Bravo 1: walls built 12 ahead in CHILE_VILLAGE the same way, turned 0, 10 and 20 degrees: it first stops at 5.02, 5.01 and 4.99 times the cosine, with a step of 0.632, so in 4.9 to 5.53. Its later 3.82 head on is after a re-plan. At 45 degrees it walked through the built wall, which reaches past the node's own box (the player's walls there were built near it) | confirmed, `tools/harness/watch_ftb1_mate_walls.py`, every frame; through the wall not looked into. Its contact pass also scales something by (1 + n·d)/2, not traced |

**The teammate on steep ground.** It slides down a face too steep to hold it, as the player does (*Rules*), down to the same 0.44
up. In Fireteam Bravo 1 it slides exactly as the player. In Fireteam Bravo 2 its slide gains 235 (sin − 0.8 ny) a second each
second on every such face, the friction that the player has only from 0.695 up, so it slides slower than the player below that.

| Finding | Confidence |
|---|---|
| Fireteam Bravo 2: faces of ny 0.80 to 0.44 built 25 ahead, someone put on each 40 up, first the player, then the teammate with the player at the face's foot. At 0.80 both stand. At 0.70, 0.60, 0.50 and 0.44 the teammate's slide gains 35, 75, 107 and 123 a second each second, against 36, 75, 110 and 128 by 235 (sin − 0.8 ny); the player's 175, 208 and 224 at 0.60 to 0.44, without friction (188, 204, 211). From 0.60 on both are at the foot within 1.5 s | confirmed, `tools/harness/watch_gameplay_mate_steep.py`, every frame, two runs alike |
| Fireteam Bravo 1: faces built in memory hold nobody there (who is put on one drops to the level's ground below in a frame), so the level's own were used: the three largest within 150 of CHILE_VILLAGE's start that are 0.45 to 0.74 up and over 12 high (ny 0.65, 0.60 and 0.68). Put at the middle of each, the player and the teammate go the same way downhill, within 0.14 for 2/3 s, 6.9 to 9.9 of it | confirmed, `tools/harness/watch_ftb1_mate_steep.py`, two runs alike |

## The end of a slide

Fireteam Bravo 1 sets the feet's height twice a frame: on the plane of the face under them, then again from one of two looks at
the ground, the plane under the feet (A) or a sphere of radius 6 (B). **B is taken when it is more than 0.1 above A and less than 4
above the last frame's feet.** A slide ends the first frame the chosen normal is more than 0.766 up: at under 100 a second the
player stands, after moving one more frame. Above 100 it goes into another state, not yet seen.

| Finding | Confidence |
|---|---|
| The choice of A or B, the 0.1 and the 4 (2 in one state not yet named), and the end of a slide at 0.766 and 100 a second | likely, the reader from the code, with one harness run each of the cases below |
| On CHILE_VILLAGE's 0.68 face B is empty until the feet are 5.92 across the ground from the edge the face shares with a 0.814 face, at frame 27; then it gives the sphere's rest on the 0.68 face, 6/ny − 6 = 2.82 over it, and the feet slide on at that height onto the 0.814 face and stop 3.5 into it | confirmed for this case, `ps1.json`'s rows and the reader's trace of frames 26 and 27 |
| On the 0.648 face B already answers at frame 44 with an edge between a 0.751 and a 0.929 face, 4.2 off across the ground, normal straight up and 4.28 over the edge (√(6² − 4.2²)); A wins until the feet cross onto the 0.751 face at frame 46, B then, and the player stands | confirmed for frames 44 to 47, the reader's trace |
| Why B answers only near some edges, why it left out the 0.648 face it touched, and why its height over an edge is not that of a sphere resting on it with its middle 6 over the feet | unknown |

## From behind

A wall stops only who comes at it from its front, the side its normal points to. **Who is behind a face goes through it** and is
not pushed out of its front once over. The engine leaves out a face the body was behind at the start of its step.

| Finding | Confidence |
|---|---|
| Fireteam Bravo 1: in CHILE_VILLAGE an upright face of material 2 (normal −0.94, 0, −0.34, from y −13 to −80, one of a set whose normals point out) stands across a slope of ny 0.55 to 0.62. Put on the slope behind it, the player slides through it and on to flat ground 8.5 in front; the same set's face at x 2125.8 stops a player walking at it from the front 6.2 off (*Along a wall*). The reader, with the stick on flat ground at a face of the same kind: from the front it stops 6.22 off and goes along it, from the back it walks through | confirmed for Fireteam Bravo 1's player, `--at 2023.69 -23.82 2570.79` and `.harness/gp` one-offs, the reader's one run each way |
| Standing 3 or 5 from that face on either side, the player is not pushed off it | confirmed for Fireteam Bravo 1, one run each |
| Fireteam Bravo 2 the same: in MOUNTAIN_SP's arena a wall 300 wide built 12 ahead of the player walking on stops it 6.3 off; the same wall with its corners in the other order, so that the player comes at its back, it walks through and on | confirmed, a one-off with `contact_arena.py`'s `face` and `Arena.walk`, one run each way |
| Fireteam Bravo 2's teammate the same: with the player 10 beyond a built wall walking on, the teammate 14 before it stops 5.4 off its front, as at *The teammate at walls*; with the wall's corners in the other order it walks through and on, 72 past in 3 s. The engine's probe ahead (`probeWall`) meets a face only from its front | confirmed, a one-off after `watch_gameplay_mate_walls.py`, head on, one run each way |
| Fireteam Bravo 1's teammate the same: after `watch_ftb1_mate_walls.py`, head on, it first stops 5.0 off the built wall's front; with both triangles' corners in the other order it walks through and on, 118 past in 5 s | confirmed, a one-off, one run each way |

## Materials walked through

Whoever moves, player or teammate alike, walks through a polygon whose word 0C has bit 19 set, or whose material's
MATL record (in GLOBAL.ZDB, 92 bytes each, behind a list of their offsets) has bit 2 of word 58 or bit 0 of word 54 set.
On both discs that is materials 3, 5, 6 and 7 (word 58) and 1, 27, 46, 47 and 48 (word 54). Material 2 and 4 walls stop
everyone. No polygon of either disc has bit 19 set.

| Claim | Confidence |
|---|---|
| In FTB2's test arena a wall made material 5 in memory let the player and the teammate through; made material 2 it stopped the player at 6.3 and the teammate slid along it. One run each | confirmed for FTB2 |
| A memory read trap on that wall's word 0C fired in the routine that decides it, which reads the material as 8 bits and looks at those two words of its record | likely |
| FTB1 does the same: its routine reads the same bits, and its MATL words match FTB2's. Not run in FTB1 | likely |
| The floor a player stands on goes by the same rule: not checked, and the engine applies the rule only to walls | open |

What a shot goes through is decided apart from this (bit 4 of word 58 is set in exactly materials 2 to 7, `guess`).

## Wrong turns

- A first walk of 81 spots fitted without exception. A rerun took another way, through a pond, and 20 of 149 did not.
  Material 15 is what it had missed. Changing solid ground to 15 seemed to disprove that, but nothing was below it.
- Radius controls on gentle slopes cannot fail: an error of 1 moves the gap by only 1 - ny. They are done on steep ones.

## Unresolved

- **Steps**: between 5, walked up, and 6, not, where the highest that is rolled up lies; and why a step of 6 rocks rather than stops.
- **Wedges**: between slopes too steep to stand on, the player jams and hangs up to 6 units above the lowest polygon.
- Put down by hand from close above, the player sometimes climbed to 2.6 above the plane and stayed there, mostly on
  material 21, and when its material was changed under a player already standing on it. Not seen when walking there or
  dropped from 6 above. Probably an effect of the test (`guess`).
- Height of the body, ceilings, other characters, doors and other moving things, and what the camera collides with.
- What the other materials stand for. What the fourth word of FTB1's corners holds.
