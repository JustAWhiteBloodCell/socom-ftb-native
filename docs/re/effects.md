# Effects: flashes, smoke, and what shots do to walls

FTB2 (UCUS-98645). Evidence: static, `tools/re/check_effects.py` on the WEAP and MATL entries of `GLOBAL.ZDB` and all 11,419 commands
with particles; live, `tools/harness/watch_effects.py`, 18 of 18 claims, shots of the player's rifle in the second mission at a wall whose
material is changed in memory. Little-endian, offsets from the start of the entry. Names are the CRC-32 of a text; none was looked for.

What a weapon shows is a script of the language in [gameplay-script.md](gameplay-script.md), which each of the 27 levels has a copy of.

## Which effects a weapon has

WEAP has a list of 297 effects, begin and end at B4. One:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Its own offset | confirmed |
| 04, 06 | For how far away from the viewer, from and to, 16 bits each | confirmed that the first is less; the meaning likely, from a flash to 150 and another from 150 to 1000 |
| 08 | Begin and end of a list of names out of three, which are the same for all weapons. Not used | unknown |
| 18 | The low ten bits are the sort (below); the rest is left over from something else | likely |
| 20 | Name of the script. 70 of 297 are scripts of some level; others are probably sounds | confirmed count |
| 30 | Name of a material, or 0: 71 of 74 are in the list of materials | confirmed |

| Sort | Meaning | Confidence |
|---|---|---|
| 18 | Flash at the barrel | likely, from its light and particles |
| 14 | Smoke from it | likely |
| 80 | What is shown where a shot strikes that material | confirmed |
| C0 | When something goes off | likely; the cloud of M7-A3 begun so looks like the game's in a picture (one-off) |
| others | 0, 10, 20 (with moving objects, perhaps shells), 40, 140, 149, 14A, 144 and 200 | unknown |

A weapon's parameters ([weapons.md](weapons.md)) have at 40 begin and end of a list of numbers of effects (confirmed, all 53 weapons). Rifles have
effects 9, 10 and 11 (flash near and far, smoke) and one for each material; none of them looks like a tracer.

With the rifle of the second mission, which has a suppressor, no flash and no smoke is drawn (one-off, 30 frames of three shots). Attachments 13 to 15 have
6B0C6607 at 1A0 and their points at the end of barrels, so those are taken for suppressors (likely). **An unsuppressed shot was not seen live**: enemies could not be brought to shoot in this
session, so the flash is drawn as the numbers say and was compared with nothing.

## Materials

MATL: the offsets of 51 records of 92 bytes from 28 up to the offset at 1C, where they begin. The first word of a record is its name.
The number of a material, as polygons have it ([gameplay-collision.md](gameplay-collision.md)), is its place in the list (confirmed: seven materials, each showing
only textures of the script that it has in the list; 15, which is waded through, has one that splashes).

**Shots go through materials 2, 3, 5, 6 and 7**, which have no effects: a wall made of one shows nothing, and what is behind it is struck
(confirmed). These are the walls that nobody sees. 4 is like them by its record (likely). The last word of their records is different for each; perhaps a mask of whom they let through. Words 30 and 34 of a record are from 0 to 1 and by their values how much of a shot is
stopped and let through: 1 and 0 for rock, 0 and 1 for these, 0.9 and 0.7 for one (guess).

## Particles

Command 1E, PARTICLE_SOURCE. Operands by their number, in words from 0. Floats if not said otherwise.

| Operand | Meaning | Confidence |
|---|---|---|
| 0, 1 | Flags, not used | unknown |
| 2, high half | How many | likely |
| 3 | Bytes from the lowest: the texture's symbol, 1 in most, the number of colors, the number of sizes | confirmed; the first live too |
| 4 | Shape: 1 a square that faces the viewer, 2 flat, 3 a streak, 5 a square too, 21 | confirmed that it is one of these; the meaning of 1 live, of the rest guess |
| 5-7 | Offset | guess |
| 8-10 | Velocity; the first is to the front, along the barrel or away from what is struck | likely: 100 of one at a wall was 116 at the start, with 15 at random to each side |
| 11-13 | Velocity in the world | guess |
| 14-19 | Least and most of what is added to each part of the velocity | likely |
| 20-25 | The same for the place | guess |
| 32 | Seconds between two of them | guess |
| 33-35 | Acceleration | guess |
| 36 | Drag. With 20 the speed went down by 0.77 in 26 ms, so as e to -10 t: half the number | one-off |
| 40, 41 | Least and most of half the edge of a square | likely: 0.55 to 0.75 was 0.563 |
| 44, 45 | Seconds that one lives | likely: 0.2 to 0.4 was 0.30 |
| 50 | Low half: where a box is, in bytes as the lists, 0 in most; high half 1 then. Six floats: a corner, and the size, in the world, as they look in pictures. Only gas, smoke and one other script (B53459E8) have one | likely for gas and smoke |
| 48, 49 | How far away it begins to fade and is gone | likely |
| 51, high half | Where the colors are, in bytes from the start of the command: each a time from 0 to 1 and red, green, blue, alpha. The last is at 1 | confirmed |
| 52, low half | Where the sizes are: each a time and by how much the size is multiplied | confirmed, but for one command of each level |
| 52, high half | Of shape 1: least and most of how fast it turns, in radians a second | likely from pictures |
| 53, low half | Of shape 3: 100, 10, 14 or so, perhaps how long it can be | guess |

Between two keys values are in proportion: the edges and alphas of one at a wall were those of its script in all 24 pictures of it, the edges to 1.5%
(one-off). 1 is 255, and what is more is cut off. How it is blended is of its texture.

### Sources of missions' own scripts

| Finding | Confidence |
|---|---|
| The second byte of operand 2 says where a source is: an object of the script (1204 uses on the disc), FA what the run is for (283), F9 the place of the last call through the binoculars (167), 0 as weapons' have it (4280), where what the script is begun at is the place | read, static: the objects are what the script's other commands name |
| In the engine's runs of the eighth mission a script fires bursts of three sources at the anti-aircraft gun from 6 s on, every 1 to 8 s, without anyone noticing the player | engine, `disc_story course` and a run by hand |
| Whether the game shows them there: in 1.8 s, 12 pictures, nothing was seen; a second look ended as the mission failed | one-off, not settled |

In the engine the sources of mission scripts are shown where the byte says, going upwards, for as long as the wait after them; one of a run with no place (0 or FA where the run is for nobody, which is most) is not
shown (ours). Nothing of the simulation depends on them.

## Hits on people

Pictures and draws of frames, shots of the suppressed rifle at an enemy's head, torso and legs in the second mission, three shots, scripts not kept (one-off).

| Finding | Confidence |
|---|---|
| Two squares of texture 6AB5FC4 begin where they were hit: half edges 0.67 to 0.84 at first and 3 to 3.5 a tenth of a second later, 7F7F7F, alpha 201 and fading. That is the script FF5555C6 of material 17, the one of the mission's scripts with that texture and these colors, and no other texture was drawn there | one-off; likely |
| They are gray, and **there was no blood**, at once or within half a second | one-off |
| Why there are two: entering and leaving, perhaps | guess |
| A shot that goes on strikes the wall behind them too | one-off |
| The ticks of the reticle are red while it is on an enemy, whether or not anybody shoots ([ui-hud.md](ui-hud.md)), and nothing else on screen marks a hit | one-off, 6 views |

## Script commands of light and blur

The game keeps a table of its script commands, each with the CRC-32 of its name, its number and what it does; so the names are the game's
own: 23 is `LIGHT`, 24 `BLUR3D`, 40 `FIRE_WEAPON` (confirmed: the CRC-32 of each name is in the record of that number, read in memory in a
mission). Operands are counted from 0, the words after the command's first.

**BLUR3D (24)**, 7 operands, read in the game's code:

| Operand | Meaning |
|---|---|
| 0 | Flags in its low byte: 1 sets the blur's amount from operand 1, 2 its color from operand 3 |
| 1 | The amount, a float |
| 3 | The color, four bytes |
| 4 | Low half: how many keys a list of colors over time has; high half: where that list is, from the command's start |
| 6 | Seconds it lasts; the command is over when they have gone by |

All 756 on the disc are seven zeros: none sets anything, and each is over at once. Confirmed in the harness (`.harness/gp/blurtest.py`, not
kept): in a state of the fourteenth mission where they run, the blur's amount and color were the same before and after one of them, and with flag 1
and 0.5 written into the command as it ran the amount became 0.5.

**LIGHT (23)** turns on, moves, colors and turns off one of the game's few lights, read in the game's code. Operand 0 has the light's number in
its third byte (the game keeps a light for each number that a script uses, while there is room) and flags in its low half:

| Flag | What it does |
|---|---|
| 2 | The place is that of operand 1's object of the script (its low byte), turned with it |
| 4 | Operands 4 to 6, x, y and z, are added to the place |
| 8 | The place of whom the script runs for is added |
| 10 | Operand 3, a float, is the light's reach |
| 20 | Its reach changes over time by a list of keys: operand 12's low half is how many, its high half where the list is from the command's start; a key is 12 bytes, a time and two floats |
| 40 | Operands 7 to 9 are its color, red, green and blue from 0 to 1 |
| 800 | The light is let go when the command is over |
| 1000 | The script's object is marked so (what that does is not known) |
| 4000 | Its color changes over time by a list of keys: operand 15's halves as operand 12's, keys of 32 bytes, a time and the color at 16 |

Operand 14 is how many seconds the command lasts. What flags 80 and 400 and operands 2, 10, 11 and 13 do was not read. On the disc a blast's
light is two of them a frame apart: one with flags 2, 10, 40, 80, 400, 1000 and 4000 and 0.1 s, then one with 800 and 1000 that lets it go (162
of the second). Confirmed in the harness for light 1 of a fire in the tenth mission's church (`.harness/gp/lighttest.py`, not kept): the light
was taken (its slot named 1) with operand 3's reach, 40, and 77 when 77 was written there as it ran; its color came from the keys; with flag
4000 cleared and operand 7 made 0 it was red 0, green 0.45 and blue 0.3, as operands 7 to 9 say; and its slot was let go and taken again as the
script went round. Flags 2 and 1000 and the place were not looked at.

**FIRE_WEAPON (40)** fires a weapon from a place, read in the game's code:

| Operand | Meaning |
|---|---|
| 0 | Low byte: flags, 1 adds operands 4 to 6 to where it fires from, 2 adds the place of whom the script runs for. Third byte: the number of the script's symbol that names the weapon, found by that name among the game's weapons |
| 1 | Low byte: the object of the script it fires from (0: none); second byte: the object it fires at (0: none) |
| 2 | A float given to what is fired, where it is not -1 (what it is was not read) |
| 4 to 6 | x, y, z, added to the place it fires from with flag 1 |
| 7 to 9 | With an object to fire at, a place from that object; without one, the way it fires |

Operand 3 is not read by it. On the disc the commonest first words are 00090900 (276) and 00120001 (162); none has an object to fire at. The
276 are in the scripts that every level has for a satchel that is placed, and their symbol is `SATCHEL` (its CRC-32, 838A01C6): FIRE_WEAPON is how a
placed satchel comes to be. Confirmed in the harness (`.harness/gp/sattest.py`, not kept): as the player placed one at the eleventh mission's tanks
it ran with these words, and with flag 1 and (0, 30, 0) in operands 4 to 6 written into it as it ran, what it made was 30 higher.


## Fireteam Bravo 1

FTB1 (UCUS-98615). Evidence: static, `tools/re/check_effects.py` with the first game's files as a second directory, on its WEAP and MATL;
one run of the engine in the first mission, where a shot at a rock shows what strikes it.

Its WEAP lists its effects at B4 as FTB2's does: 198 records, each with its own offset and a range of distances at 4 and 6 (confirmed, 198 of 198),
the sort at 18, the script at 20 and the material at 30 as above (likely: one flash of sort 18 and one smoke of sort 14, whose scripts have the names
of FTB2's flash far away and its smoke; 40 of sort 80, one for each material; 70 of the 73 materials are in its MATL of 51). A weapon's own fields are
near the start of its record ([missions-ftb1.md](missions-ftb1.md)), so its name is at 4 and the offset of its parameters at 18, and the parameters
have the begin and end of its list of numbers of effects at 38, not at 40 (confirmed, 27 of 27: each list is there and its numbers are in the list
of effects). An attachment's name is at 8 and its sort at 164; 3 of its 13 attachments have the sort of those that go to the end of a barrel (likely,
as in FTB2).

**Shots of the player's weapons in the first mission** (`tools/harness/watch_effects_ftb1.py`, 8 of 8 claims; one state, one shot of each;
likely): the M4A1 the mission gives has a barrel attachment, which the engine takes for a suppressor; the HK7, taken from the menu of weapons
(left, down, cross), has none to be seen. **Neither shows a flash**: no texture that only the flash's scripts have (076E6849, F6CA1CDE) is drawn
near the player, though all firearms have the flash (8) and smoke (9) in their lists. **Both smoke**: the smoke's two emitters, of 4 and 1
particles, are drawn near the player from the first picture after the shot, and are gone within the longest life of their script (0.5 s).
Where a shot strikes, the dust and sparks of the ground's script are drawn; a mesh of 61 vertices is drawn for 15 pictures of each shot
(perhaps the case that is thrown out, of sort 20; guess). FTB2's suppressed rifle was seen to show neither flash nor smoke (above). The shots of
others in FTB1 were not watched.

The engine follows this by the game's WEAP reader (`EffectsLayout`): in FTB1 a suppressed shot smokes (`quietSmokes`), and the player's own
shots show no flash (`ownFlash`); others' shots keep their flash, as nothing says otherwise.

## What is ours

A streak is from where it began to where it is. What stands at a barrel's end: the point of the weapon's model that is farthest along x. Of a script's
conditions only those by chance are asked; the others hold. Loops are gone through once. Lights, moving objects, sounds and marks on walls that stay are not made. Shape 21, which only the script of smoke has (39E2BF19), is shown as 5. A source of one, with 0.1 s or more between two of them, goes on while the wait after it in the block lasts (guess; so smoke, 0.2 for 16 s, and gas, 0.3 for 26 s, look as in the game). Of the 218 scripts that weapons have 24 have a source of one before a wait; 22 of those have 0.03 s or less between two, or more than the wait, and are shown as one: that of hits on people is one of them, and two squares were seen of it. Those of other scripts are not shown at all.

## Wrong turns

- The three names at 08 were taken for the suppressor and its absence, as 9, 10 and 11 have one of them. Another one written there in memory changed nothing.
- Sparks of material 29 go 160 a second by their numbers, and grew by 25 to 60 a second in frames 13 ms apart. The flags that are not known may say why; the engine draws them as the numbers say.
