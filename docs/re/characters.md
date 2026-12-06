# Characters: what they wear and hold, and where the player starts

FTB2 (UCUS-98645). Evidence: static, `tools/re/check_characters.py` on all 137 CHAR entries, the WEAP entry and the scripts of the disc;
live, `tools/harness/watch_outfit.py`, 11 of 11 claims on the player of one mission. Little-endian, offsets from the start of the entry.
Names are the CRC-32 of a text; many of the texts are in the same files. Nodes as in [levels.md](levels.md), bones as in [skeletons.md](skeletons.md).

A vector is 20 bytes: begin, end, end of its room, bytes in all, and its own offset.

## CHAR entries

| Offset | Meaning | Confidence |
|---|---|---|
| 24 | Vector of characters, 4D4 bytes each (a table of their places; *All of an entry*) | confirmed |
| 38 | Vector of gear, 24 bytes each | confirmed |
| 4C | Another vector | unknown |
| 60, 64 | Mounts and how many, 128 bytes each | confirmed |

### All of an entry

`tools/re/check_dsl_char.py` reads all 137 entries (5,881 characters) into the parts below and writes them anew, with every place worked out again,
to the same bytes; with a word added to one character's weapons everything after moves and reads back the same (confirmed):

| Where | Meaning |
|---|---|
| 00 to 70 | The head. 24, 38, 4C: vectors, each of a table of places, one for each record, and the records right after it: characters of 4D4 bytes, gear of 24 bytes, records of 10 bytes (unknown). Their end and room are those of the table; their size counts table and records. 60: the mounts, 64 how many (13 in all), 68 and 6C the tail and its size, to the end |
| A character's 2C4, 2D8, 2EC, 300, 314, 32C, 340 | Vectors: begin, end, room, size (the end less the begin), and the vector's own place. The room can reach beyond the end, over what follows (32C) |
| A character's 4B8 | A table of places and records of 14 bytes, each with its own place at 10; its size counts both; the vector's own place is at 4CC, a word later than the others |
| A character's 368 | Begin, end and room: the end of the character, in all |
| A character's 4D0 | The character's own place |
| A piece of gear's 20 | Its own place |

The order: the head; the table of characters; each character's data in the order of its characters, its vectors' in the order 32C, 2C4, 340, 300, 314, 2EC, 2D8 and then 4B8
(an empty one points where its data would be); the table of gear; at the next 16 bytes the table at 4C; at the next 16 the 13 mounts of 80 bytes and a block of 890 bytes after them
(unknown, the same size in all); the tail, of 1C2 bytes in all.

A character:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Name | likely |
| 04 | Model: the hash of an object of the second table ([parts.md](parts.md)), or 0 | confirmed |
| 2D8 | Vector of textures in pairs: the second in place of the first | confirmed pairs; that it is drawn so was only seen (one-off) |
| 2EC | Vector with one name: its kind of character in the ANMS entry, as SEAL, or `test` for none ([animsets.md](animsets.md), *Kinds of character*) | confirmed, `check_animsets.py` |
| 300 | Vector of weapons and attachments by their names. The CRC-32 of `test` stands for nothing | confirmed |
| 32C | Vector of numbers of gear | confirmed |
| 3B8 | Its own part of concealment, a factor (below) | confirmed for the player in the first mission: set to its range alone, the game's concealment is it (`.harness` probe, one-off); on the disc 949 characters have 1, 4,790 0.5, 28 0.3, 113 0 and one 50 (static) |

A piece of gear: name at 0C, model at 10, name of its mount at 14, its own offset at 20 (confirmed). The models of a file `X.ZDB` are in
`VCOMMON_X.ZDB` of the same directory, or in `GLOBAL.ZDB`: 13,290 of 13,294 pieces (likely). The other 4 are one piece, in four levels for
several players, whose model was not found.

A mount: name at 00, 1 at 04, the hash of a bone at 0C, a position at 10 and three angles at 1C (confirmed). What is on it has the matrix
Rx Ry Rz, in row vectors, and that position, relative to the bone: 7 of 7 of the player's within 0.000003, and no other order or sign of the
angles fits (confirmed).

The player is the first character of a mission's story file (`SP.ZDB`, `SP1.ZDB`, `SP2.ZDB`). All 14 are SEALs with the same rifle among their
items (confirmed). In the mission the player was an instance of that model with exactly that gear, each piece on its mount (confirmed). One
piece, the satchel, was hidden. The teammate is the third character ([people.md](people.md)). Equipment can be changed before a
mission, perhaps by the CCCD entry of `CUSTOMCH.ZDB` (guess). Characters of other types have models 0 and lists that repeat one entry: room for such equipment (guess).

## Concealment of a level, MISN

Each level's story file has a MISN entry. Its word 44 is the offset of a record whose first number is the level's part of concealment: 0.55 in the
first mission, 0.4 to 0.65 in the 14 of the campaign, 0.5 in every other (static, all MISN entries). In the first mission, set to its range alone, the
game's concealment was 0.55 (one-off). How the parts make up concealment: [ui-hud.md](ui-hud.md#concealment).

## WEAP entry, in GLOBAL.ZDB

| Offset | Meaning | Confidence |
|---|---|---|
| 64 | Begin and end of a list of weapons | confirmed |
| 94 | Begin and end of a list of attachments, 19 | confirmed |
| 84 | Begin and end of a list of six, with names, texts and models where attachments have them; the third is the binoculars | one-off, static |

Both: name at 190, own offset at 194. What it is called, as a hash of [ui-text.md](ui-text.md)'s table, at 198: 71 of 72 (one-off count; the other is in no table). A weapon has its model at 1A0 (an object of `GLOBAL.ZDB`, or 0), its class at 1A4, as the CRC-32 of `PRIMARY` or `SECONDARY` (confirmed for those that people hold) and a
list of points at 1E0. An attachment has its model at 19C (17 of 19 in `GLOBAL.ZDB`).

A point is 20 bytes: its own offset, the number of an attachment (its place in the list at 94), a position and three angles (confirmed layout; live
for two attachments). An attachment for which a weapon has no point is not on it.

## What is held

The track `weapon` of a clip ([animations.md](animations.md)) is where the weapon is, relative to the right hand, the node with hash F708CF93: 253 of 296 clips
have it, and all of them move that node (confirmed). Live, the rifle was where 145 of those clips have it. It is the first of the player's items. The second hung at the
mount 80F960DE, on the thigh (confirmed for the player). With the second in the hand the first is at the mount 909BECC0, on 5E4CDCAC, at the place and turn that
the mount has, with its attachments (one-off, the nodes of the player in the second mission, before and after changing). How other classes of weapon are carried was not looked at. 13 clips have a track `rifle` and 7 a track `pistol`; they are not used.

## Where the player starts

A mission's `*_INS.ZDB` has scripts ([gameplay-script.md](gameplay-script.md)). Command 15 puts an object at a place and command 16 turns it:

| Operand | Meaning |
|---|---|
| first, high half | Number of an object of the script |
| first, low half | 1 or 2, unknown |
| then | x, y, z; of 16 angles in radians, y the turn |

A script's objects: 8 bytes each, from the offset at 44 of the animation, as many as the byte at 3A. Bits 8 to 15 of the first word are the
number of a symbol of the animation, whose own list of 16-bit numbers is at the offset at 28, 2C of them (confirmed: 354 of 354 commands name an object that is
there; counted from 1 it is another one).

The symbol `player` is placed once, with a position and a rotation, in 13 of the 14 missions (confirmed). None of
POPPY_FIELD_SP's insertion scripts does; it may begin with a scene of its own (guess). A character looks along its own -z, so the heading is the turn plus half a circle. Live: in the first
mission the player faced that way and had gone straight ahead from that place (confirmed for that mission). The height is a little off the ground.

Only a placing in a block that runs counts ([story.md](story.md), *What runs at all*). With none, the player stays where the insertion's scene
leaves them: the end of the track that the scene's OBJECT_MOTION gives the object `player` in the insertion's own scripts ([scenes.md](scenes.md)).
In the first mission that track ends at -354.11, -19.75, -134.43, and the game, with the place taken out of the insertion's script, began the
player at -354.11, -21.21, -134.43, on the ground below it (confirmed: two runs of the game, and the engine so begins them at -354.11, -21.20,
-134.43). Their heading is taken from the track's last turn (likely, not compared). No mission of the disc needs this; POPPY_FIELD_SP's
insertion neither places nor moves the player, and there the engine keeps the mission's own place of them (a guess).

## Wrong turns

- Mounts were first taken as 120 bytes: the first of each entry fitted and no other.
- The symbols of a script were first read from the wrong place, which made the objects seem to count from 1.
