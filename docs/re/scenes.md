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

## Who has them do it

OBJECT_MOTION_SI_SCRIPT (1D): the number of parts, then fifteen words each, the first F00000, the second the track of the entry in the high half and the object of the script in its second byte
(confirmed static: 277 of 277 commands). 161 have one part, 78 twenty-one. In 35 of 39 files with scenes the object `camera` (3B1CEE05) has one to seven tracks one after the other, of 1.3 to 20 s: the cuts. Scripts
called `player` and 62CF6A4E (the teammate) have twenty-one, which by their hashes are the parts of a body (`weapon` among them), in space of their own but the first (one-off, read).

START_CINEMA (73) names a script of the same file. Most such scripts turn the HUD off, let the camera go and stop everyone (9B) in one block, in another call the scene and set the variable
D86F06CD when it is over, and have a block that nothing calls, which turns all that on again and puts the player and the teammate where the mission begins: so the program runs that at the end, or when one
skips it (read; not watched).

## In the engine

A scene runs as its scripts do: 13 of the 14 missions begin with one, of 11 to 23 s, at whose end the player and the teammate are where the mission starts (the engine; POPPY_FIELD_SP has none that starts). While one
is on nobody else does anything. Cross ends it, with what comes at its end (which button does in the game was not watched). The camera looks along its own -z: of the six axes, both ways, the one that has an
actor nearest the middle of the picture, 24.6 degrees off at the median of 160 moments (the next 63.6); how it leans is left out, and the picture is as wide as usual (ours). Who acts is posed by the
tracks of the bones' names, and others stand where they are. FADE_SCREEN, letterbox, lights and titles are not shown, and OBJECT_MOTION_SI_SCRIPT moves nothing of the level.
Pictures of three missions were looked at (one-off), none beside the game's.
