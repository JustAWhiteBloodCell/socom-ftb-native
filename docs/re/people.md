# Who is in a mission

FTB2 (UCUS-98645). Evidence: static, `tools/re/check_people.py` on the 30 files that have an MSNd, an AIMm and a CHAR entry; live,
`tools/harness/watch_people.py`, on one run each of four missions, 65 of 65 claims. Little-endian, offsets from the start of the entry. For vectors
and the sections of MSNd see [gameplay-missions.md](gameplay-missions.md), for regions [gameplay-ai.md](gameplay-ai.md), for types of characters
[characters.md](characters.md).

## In the MSNd entry

Section 6, kinds of people, 38 bytes each: a name, then three vectors at 4, 14 and 24 with names of types of characters (confirmed). In the 14
missions for one player just one of the three has any (confirmed). What chooses in the other files is unknown.

Section 5, line-ups, 18 bytes each: a name, then at 4 a vector of pairs: a kind, and an amount, which is at least the low half and up to as many more as
the high half (confirmed static; the more, live, for a line-up that had 0 of its 0 to 1).

A group ([gameplay-missions.md](gameplay-missions.md)):

| Offset | Meaning | Confidence |
|---|---|---|
| 04 | Name, 16 letters at most | confirmed |
| 30 | Vector of cells, x in the low half, z in the high half: where its people can stand, from the first cell of the region with the group's name | confirmed: 143 of 143 who had not moved |
| 40, 7C, B8 | Three slots | confirmed |
| FC | Height | confirmed to be in the map's box, and 142 of 143 people within 40 of it. Of the floors the engine finds at a cell, the one nearest to it was within 1 of the person for 90 of 143, the highest for 70 (one-off); most others were exactly at this height, over the ground |
| FC | **The game holds its people at this height**, over the floor: in the states of the first four missions 131 of the 143 at a cell were at it within 0.1, some 27 over the floor below, and none of them, unmoved, changed height in the next 8 s (first and fourth missions). The 12 others stood on a floor the engine finds within 0.4, the highest at most 1.1 above this height (19 to 52 below it for three of them). So the engine puts them on the highest floor no more than 1.5 above it, or at it where there is none: 13 of 13, the fourth mission's sbathroom at 522.4 2.52 -555.7 among them, where the only floors are 4.3 and 7.5 above it. When the held ones settle, and whether they are drawn so, was not watched. None of the 143 stood on an edge or in a wall, so the engine passes over a cell whose floor is an edge or within 4 of a wall and takes the next (ours): RIVERBED's thirtieth was put on an edge 21 under its group's 100.71, 6.5 into a sloped wall, where the game's stood held at 100.71 elsewhere (gameplay-re, mis-riverbed.ppst) | likely: one-off, read from the character list (`watch_people.py`'s) and from `disc_people cells` |

A slot:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | A kind, or a line-up, in the low half, and how many, or how often, in the high half | confirmed |
| 04 | Low half: up to that many more | confirmed live for groups of kinds: 2 of 1 to 2, 1 of 1 to 2 and 3 of 1 to 3 |
| 34 | Flags. Bit 2: a line-up, else a kind. Bit 3: nobody | confirmed |

A mission can have two regions with the name of a group. The cells are in the last one (3 of 3; in one of them not in the first), and live one group's people were there, not
in the first (confirmed). Word 14 of the group is the number of the first.

## Whose side they are on

Word D8 of a character in memory. Bits of it, by what has them:

| Finding | Confidence |
|---|---|
| 80000000 is of the player, the teammate and friends, 40000000 of enemies, and those that stand for neither have both. TEAM ([gameplay-ai.md](gameplay-ai.md)) sets, clears and asks for bits | likely, from who has which |
| People of groups that an area's first count takes have 40000000, the second's D4000000 | confirmed live in four missions; the second's in one, the only one of them with any |
| The third's are friends: 84000000 for who is armed (15 of 15), C4000000 for civilians (3 of 3), in VILLAGE_SP1. Those of the second there have D4000000 (4 of 7; the others 94000000, where scripts have cleared a bit). `watch_gameplay_friends.py`; an earlier version guessed C0000000 for all | confirmed, one mission |
| Characters of MSNv have the word at 13C of their record, friends with 04000000 too: all of them in four missions, and **all are there from the start** but the three of the teams who are not | confirmed |
| In the second mission the people of its tasks of kind 3 have D4000000. In the engine all of kind 3 do, and those of kind 2 have 40000000 (ours) | one-off |
| Single people for tasks have D4000000, all 14 whose type has FD7044E7 at 2EC, as those of civilians have; one armed one had 42000000. 02000000 was on two characters | one-off, meaning unknown |

## Who is there

- An area has three counts, at 4, 8 and C (the low halves). Together, so many of its groups are there, chosen at random: 58 of 58 areas (confirmed). Groups that the
  first count takes are made as their first slot says, the second's as the second (confirmed in one mission, the only one with any). The third's as the
  third is likely: 9 areas have one, none was watched.
- Tasks of kinds 2 and 3 have a group at 50 and a kind at 14, low halves: one person of that kind in that group (confirmed). Of a set of an objective, 1 of 2, 1 of 3, 2 of 3,
  3 of 3, 2 of 3, 1 of 3, 3 of 3, 2 of 2 and 1 of 1 were there. What decides is unknown.
- The people of a group are called after it and numbered, `_Dyn_0` and up, in the order of the line-up. A kind has a type for each person, at random
  (confirmed: all 118 groups).
- They look one of eight ways. At one spawn record in memory, a number from 0 to 7: the angle is half a circle less an eighth of a circle for each (one-off, 8 of 8).
- Word 650 of a character in memory leads to its type (confirmed). The player and the teammate have types of their own there, copied from the disc's.

## What they wear

- Everyone wears exactly the list of gear of their type: 151 of 151 (confirmed).
- They hold their first weapon, whatever it is: 134 of 134. A `SECONDARY` one that is not the first hangs at the thigh: 66 of 66 (confirmed). One that has not
  moved yet holds it at the hand itself, without a place.
- The teammate, `able2`, is the **third** type, with its list of gear (4 of 4; the second's list is another one).

## Fireteam Bravo 1: who is not put down yet

The first game keeps some named people at the height of their MSNv record plus 1, where they are put, and does not bring them down
to a floor until the player comes near. This is not being awake ([gameplay-ai.md](gameplay-ai.md): FTB1 wakes by hearing a shot,
and who comes near does not wake): in the watch below no shot is fired and no button pressed. Once put down they stand on the floor
under that point, the one the engine's `Ground::stand` finds from the record's height plus `rules::kClimb`, which is where the
engine puts everyone at the start.

| Observation | Evidence |
|---|---|
| In CHILE_RAIL's state, of the engine's 40 named people looked for in memory by their x and z, 30 stand where the engine puts them, within 0.03 (8 or 9 copies), with a second copy at their record's height plus 1 (2 copies). The 10 others are only at their record's height plus 1 (10 copies), and stay there 20 s on | one run, `.harness/states/ftb1-rail.ppst` |
| What sets the 10 apart is not their side, group or place: a bit (10) of a word of their object is clear, set in the 30 | one run, 4 of each; the word was not looked at further |
| `repairbay1`, at 3.22 at the start (record 2.22), and `repairbay3`, at 2.15 (record 1.15), are on the floor 0.1 s after the player is put 163 and 126 from them, with nothing fired: `repairbay1` at 0.00 among the barrels by the tank wagon, as in the engine, and `repairbay3` at 1.22 (engine 1.21) | confirmed: `tools/harness/watch_people_ftb1_rail.py` (6 of 6 claims) |

So nothing holds `repairbay1` up among the barrels: the game, too, stands them at 0 there once put down. How near the player must
come, whether they also wake then (word 3C was not read), and whether the game draws them at the raised height before, were not
looked at. The engine puts everyone down from the start.

## Where the teammate starts

The same script that places the player places `able2` in 13 missions ([characters.md](characters.md)).

## Not known

What chooses the places and types, so a run of the game
cannot be repeated; patrols, stances and what they do.

## Wrong turns

- The region was first taken from word 14 of the group: wrong for one group of 64, which stood elsewhere.
- What makes a group a line-up seemed to be its whole word 34, and then bit 2 alone. Groups of nobody have bit 3 and number FFFF.
- The servants of one mission were of a wrong kind as their first slot says. They are the second slot's.
- An area's count was read as one number: at most half of those with a second or third count were right.
