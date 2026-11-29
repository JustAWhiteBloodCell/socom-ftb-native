# Missions: objectives, tasks and who is in them

FTB2. Static: `tools/re/check_gameplay_missions.py`, all 30 MSNd entries, no exceptions. Live:
`tools/harness/watch_gameplay_mission.py`, 19 of 19 claims: it plays the first campaign mission from its start to its end.
Little-endian, offsets from the start of the entry. `one-off` means seen by hand with no script kept, and is at most `likely`.

## MSNd: the entry

Seven sections, described at 1C, 16 bytes each: begin, end, the end again, and the size with everything that belongs to it.
The first begins at 90; the size of each reaches the next, and the last one the end of the entry (confirmed). Section 1 holds
objectives, 2 tasks, 3 areas, 4 groups (confirmed as records of A0, F0, 44 and 100 bytes; other strides fit almost none). The others are unknown.

A **vector** is begin, end, the end again and a size in bytes, of words. Some are vectors of vectors.

| Record | Offset | Meaning | Confidence |
|---|---|---|---|
| Objective | 30 | CRC-32 of the name of its variable | confirmed live for five |
| | 34 | Hash, probably of a title | guess |
| | 38 | Hash of a variable; 1 from the start for all but one objective of the first mission, which a script sets to 1 | likely that it activates the objective |
| | 3C, 40 | x and z on the map | guess |
| | 44 | Flags | unknown |
| | 60 | Vector of vectors of task numbers | confirmed that they exist; sets are alternatives is a guess |
| Task | 78 | Low 5 bits: its kind (below). The rest is usually 7FFFE0 | confirmed |
| | 54 | Vector of regions, of kind 12 only | confirmed |
| | D8 | Vector of areas, of kind 11 only | confirmed |
| Area | 04 | A number of groups, up to the number listed; one reads as "this many of these" | guess |
| | 10 | Vector of vectors of group numbers | confirmed that they exist |
| Group | 04 | Name | confirmed |

A character of a group is called after it, with `_Dyn_` and a number; the hash of that is its name in the list of characters
([gameplay-ai.md](gameplay-ai.md)). 58 of the 60 characters of the first mission are called so (one-off).

## Kinds of task

On the disc, 1,971 tasks: 0 49, 1 195, 2 200, 3 244, 5 461, 6 194, 7 391, 8 127, 11 78, 12 32.

| Kind | What the first mission says of it | Confidence |
|---|---|---|
| 0 | A script's name, and the variable the script sets | confirmed for one: pobj4 |
| 3 | Characters to be restrained; killing one sets the objective to 2 | one-off |
| 5, 6, 7 | Items, things to photograph, things to destroy, by their names | guess |
| 8 | Demolish a node of the level | confirmed for one: pobj3 |
| 11 | Kill everyone in its areas | confirmed for one: pobj2 |
| 12 | Be in one of its regions | confirmed for two |
| 1, 2 | Unknown | unknown |

An objective's variable is **1 when done and 2 when failed** (1 confirmed; 2 one-off, a villager killed). A script tests
and sets the same variables, so scripts and objectives meet there.

## The first mission, as played

| Step | Checked before and after |
|---|---|
| pobj1: in its region. Elsewhere nothing changes | confirmed |
| pobj2: done with the death of the **last** of the seven enemies its areas name, not with six | confirmed |
| pobj3: the charge planted with Square, about 20 units away; done when it has gone off, not when planted | confirmed |
| pobj4: killing the first squad is not enough; with the second, the script sets it | confirmed |
| Extraction: a script makes it possible once the four are done. Done in its region | confirmed |
| Then the level leaves memory; on screen are a closing scene and "mission success" (one-off) | confirmed for the level |

That is only one way through. Enemies were killed with the script command, the player was placed, and nobody was fought.

## Wrong turns

- A variable set to 2 by a script with a failure message was taken for the mission's result. It is the ambush's.
- The first check of "the level is gone" passed while it was there. It has a control now.
- Put 26 units away from the crates, the charge was not offered. Coming from a height, the player landed on a roof.
- Kind 1 selectors ignore an index; kind 2 takes one ([gameplay-ai.md](gameplay-ai.md)).

## Not known

Secondary, bonus and crosstalk objectives; how groups are chosen; `CHAR`, `MSNv`, `AIMm` and the other sections; how the
results are counted; every other mission.
