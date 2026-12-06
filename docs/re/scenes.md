# Scenes and things that move: motion tracks

FTB2 (UCUS-98645). Static: `tools/re/check_scenes.py`, 2,038 tracks in 80 ZANM entries ([gameplay-script.md](gameplay-script.md)), 133,378 keys. Little-endian, offsets in bytes.

## Tracks

Header words 24 and 28 of an entry are begin and end of a list of offsets of tracks (28 and 2C where the header has a word more).

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | High half: a number, ascending | unknown |
| 08 | A hash, the same for all parts of an actor | unknown |
| 10, 14 | Bytes of a position and of a rotation in a key: 18 and 20, or 48 and 50 (hexadecimal); 0C is as 10 | confirmed, 2,038 of 2,038 |
| 18 | 1/30, 0.1, 0.04 and others: seconds a key, as it was made (guess) | unknown |
| 1C, 20, 24 | Number of keys, their bytes, where they begin (28 to 34 on, aligned) | confirmed: the keys are used up |

A key: flags, the seconds it begins and ends, then a position if bit 1 is set, then a rotation if bit 2 is. 1,492 have neither.

| Finding | Confidence |
|---|---|
| A position of 18: where, and its speed: it goes straight to the next one | confirmed, 9,452 of 9,452 that go more than 0.5 |
| Of 48: the same six, then for each axis four coefficients of a cubic in the seconds since the key began | confirmed that the cubic goes to the next, 3,194 of 3,194 |
| A rotation is a unit quaternion (x, y, z, w) and then, of 20, a vector and 0: after t seconds it is exp(vector t) times the quaternion, so the vector is half the turn's speed | confirmed, 67,908 of 67,908 |
| Of 50: the quaternion, four more, then for each axis four coefficients of a cubic, whose value is that vector times t | confirmed, 1,886 of 1,886 |
| Keys of positions and rotations are lists of their own, with gaps (1,555) | confirmed |
| A cubic's powers can be large where its key is short: FTB1's `b_bunker.src` (B_BUNKER.ZDB) has a key of 1/30 s whose t cubed is 1,153,430, which over the key is 43. The engine bounds what a curve reaches over its own key, not each power | static, one entry; the cubic goes to the next as above |

## Who has them do it

OBJECT_MOTION_SI_SCRIPT (1D): the number of parts, then fifteen words each, the first F00000, the second the track of the entry in the high half and the object of the script in its second byte
(confirmed static: 277 of 277 commands). 161 have one part, 78 twenty-one. In 35 of 39 files with scenes the object `camera` (3B1CEE05) has one to seven tracks one after the other, of 1.3 to 20 s: the cuts. Scripts
called `player` and 62CF6A4E (the teammate) have twenty-one, which by their hashes are the parts of a body (`weapon` among them), in space of their own but the first (one-off, read).

The first object of a command is all of a thing. Where it is a node of the level ([levels.md](levels.md)) the others that are there are below it, and their tracks are in the space of their parents
(one-off: rotors on three helicopters, the parts of an explosion and of a tower; names recur in other things). Boats and people are no nodes of a level. In four levels of multiplayer the parts lie side by side (one-off).

PLACE (15) and ROTATE (16) with a low half of 1 put the object of the high half of the first operand there, on its parent, and turn it by three angles about x, then y, then z, as the level's matrices turn
(likely: two nodes of VILLAGE_SP1 are put, at a scene's end, to 0.000 degrees and the same place as their tracks end, with the other five orders 0.26 to 18 degrees off for one of them, and with one of WATER_RIG_SP
0.58 off, near where two axes are the same). A track begins with the matrix of its node in two of two that begin where it is.

Names recur between the files of scenes of a mission: the scripts of the player, the teammate and the boat have the same in each. A call means the one of its own file (the engine: otherwise nobody is in the boats of two
opening scenes, as pictures show; in the game only one such file is loaded at a time, read).

Seven files of scenes have an ASST entry with one object of the second table that has a mesh below it ([parts.md](parts.md)), a tree of nodes as a level's, whose nodes have all meshes of the entry once (one-off, static): boats, a truck. A script
moves its first node and those below it as of a level.

START_CINEMA (73) names a script of the same file. Most such scripts turn the HUD off, let the camera go and stop everyone (9B) in one block, in another call the scene and set the variable
D86F06CD when it is over, and have a block that nothing calls, which turns all that on again and puts the player and the teammate where the mission begins: so the program runs that at the end, or when one
skips it (read; not watched).

## Things that move by themselves

OBJECT_MOTION (18, the game's name by the CRC-32 in its table of commands), 2,148 on the disc of 34 to 75 words, moves an object of the script
by itself: it falls, flies, spins and bounces. Its words do not move about with what it does: operand 0's bits say which parts are used, and the
others stay at their places. Some are filled by the game as the command runs, so a source should write the disc's words there. Read in the
game's code unless marked:

| Operand | Meaning |
|---|---|
| 0 | Flags: which parts are used (below) |
| 1 | Low byte: the object that moves (F9 the script's own, FA whom it runs for); second byte: another object, which flag 4000 takes a way from |
| 7 | Low half: where a list is, from the command's start, of how fast it sets off (flag 8); high half: another (flag 10) |
| 8 to 13 | Filled by the game as it begins (flag 8): two vectors, the way it sets off times the list's two speeds |
| 14 to 16 | Its velocity, which the game changes as it goes |
| 17 to 19 | Its acceleration: -98 in y in those that fall |
| 23, 24 | 0.25 to 0.35 in most; read where it hits something (likely how it bounces and slows) |
| 25 to 27 | Filled by the game (flag 200) |
| 28 | Low half: where a list is (flags 200 and 400); high half: where its list of turning is (flag 100) |
| 29 | Low half: another list (flag 1 and the others); high half: a list that flag 1 draws from |
| 30 | Its time, which flag 1 sets to 0 as it begins |

A list holds values with a spread: four floats and then four more, and what is used is each of the first plus a random share of the second
(from 0 to 1, by the game's own generator), so that things thrown from one place go a little differently each time.

Flags: 1 begins it anew; 8 sets it off from the lists of operand 7; 100 turns it; 200 and 400 use the list of operand 28's low half; 1000, 2000,
4000 and 8000 take the way it sets off from whom the script runs for or from the second object. What 2, 20, 40 and 800 do was not read. The commonest
form is 101 (773 of them, 40 words): an object that only turns. Others: 973 (324), 813 (270), 8F3 (270), 11 (94), 4B (81, things that fall), 49 (94)
and 2E80B (54).

**Turning** (flag 100) is confirmed in the harness (`.harness/gp/m18spin.py`, not kept), on a thing of the fourteenth mission that turns by a 101:
its list (at 80 from the command, by operand 28's high half) holds a turn as it begins at 0, how fast that changes at C and how fast it turns at 18,
each x, y and z in radians a second; the disc's (0, -0.1745, 0), ten degrees a second about y, turned it 0.17 in a second, and (0, 1, 0) written
there turned it 0.98. Writing operands 25 to 27 or 14 to 16 of it changed nothing, as the game writes them each frame (seen). That operands 14 to 19
are velocity and acceleration was seen in a thing that falls in the tenth mission, whose y velocity went down by about 98 a second; it was not
changed to see. The rest is read; how the lists of flags 8, 10, 200 and 400 are laid out past their first values, and flags 2, 20, 40 and 800, are not
known.

## Fading things in and out

OBJECT_OPACITY_FROM_TO (1C, the game's name by the CRC-32 in its table of commands, [effects.md](effects.md)), 5 operands, read in the game's
code:

| Operand | Meaning |
|---|---|
| 0 | Low half: the object of the script (F9 for the script's own) |
| 1 | Its opacity as the command begins, 0 to 1 |
| 2 | Its opacity as the command ends |
| 3 | How much the opacity changes in a second, from the first to the second; it stays between 0 and 1 |
| 4 | Seconds the command lasts |

On the disc: (F9 or a number, 1, 0, -0.5, 2) fades out in 2 s (78 and 82 more of other objects), (n, 1, 0, -1/3, 3) in 3 s, and (F9, 0, 1, 999.99,
0.001) is there at once (55). A script that every level has makes a thing appear so, sets it moving, waits 1 to 5 s and fades it out in 2 s; in
the first mission, five characters that reach one of four regions in a state are faded out in 3 s, 5 s after.

The opacity is the float at B0 of the object. Watched in the harness by writing one in place of a BLUR3D of the same length that was about to run in
a state of the fourteenth mission (`.harness/gp/fade2.py`, not kept), on the script's objects 1 and 2: with (1, 0.25, 0.75, 1, 0.3) the opacity
was 0.75 when it was over; with (1, 0.25, 0.75, 0.1, 5) it began at 0.25 and was 0.35 after a step of a second, as operands 1 and 3 say (the
script was not run again after that, so the end was not seen in that run). Confirmed for operands 0 to 3; how operand 4's seconds are counted is
read.

## In the engine

A scene runs as its scripts do: 13 of the 14 missions begin with one, of 11 to 23 s, at whose end the player and the teammate are where the mission starts (the engine; POPPY_FIELD_SP has none that starts). While one
is on nobody else does anything. Cross ends it, with what comes at its end (ours, below). The camera looks along its own -z: of the six axes, both ways, the one that has an
actor nearest the middle of the picture, 24.6 degrees off at the median of 160 moments (the next 63.6); how it leans is left out, and the picture is as wide as usual (ours). Who acts is posed by the
tracks of the bones' names, and others stand where they are. Letterbox, lights and titles are not shown. Nodes of the level go along tracks, or are put by PLACE and ROTATE, with all that is below them and with what can be walked into, and
stay where they end; of those whose name there is twice, only parts of a thing that is moved can be told apart, and the others stay (ours). What files of scenes bring along is there while a track moves it; what is not moved (two of the seven) and the aircraft of strikes are not.
A helicopter's landing at the end of BORDER_TOWN_SP was looked at (one-off).
The opening scene of the first mission was looked at beside the game's, one picture a second for 14 s (one-off, by eye): the cuts, where the camera is, how wide it sees, and how both men stand are the same. The game has no letterbox there, and
shows what is said in a box at the top ([sound-list.md](sound-list.md)), as ours does now, with the same lines. Near its end smoke rises behind a mountain in the game and not in ours.
In the game Cross, Circle, Square, Triangle, Start, Select, both triggers, up and left, each pressed for 6 frames some 5 s into that scene, did not end it within 2 s (one-off, a new profile), so that Cross does is ours.
