# Missions: objectives, tasks and who is in them

FTB2. Static: `tools/re/check_gameplay_missions.py`, all 30 MSNd entries, no exceptions. Live:
`tools/harness/watch_gameplay_mission.py`, 19 of 19 claims, plays the first campaign mission from its start to its end and
saves a state in the second; `watch_gameplay_mission2.py`, 25 of 25 claims, plays that one.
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
| | 38 | Hash of a variable that makes the objective active. 1 for those the tactical map lists (one-off); 0 and then 1 for two that became active in the second mission | confirmed that they change; likely for the meaning |
| | 3C, 40 | x and z on the map | guess |
| | 44 | Flags: bit 0 secondary, bit 4 bonus, neither primary. 40 and 4 unknown | likely |
| | 60 | Vector of vectors (sets) of task numbers. **All** sets must be done, as far as their targets are in this run | confirmed for two objectives; a set reads as a sub-objective |
| Task | 78 | Low 5 bits: its kind (below). The rest is usually 7FFFE0 | confirmed |
| | 54 | Vector of regions, of kind 12 only | confirmed |
| | D8 | Vector of areas, of kind 11 only | confirmed |
| Area | 04 | How many characters or groups are used: the sums are the numbers of characters there are, 5, 3 and 4 | confirmed for the second mission's three tasks of kind 11 |
| | 10 | Vector of vectors of group numbers | confirmed that they exist |
| Group | 04 | Name | confirmed |

A character of a group is called after it, with `_Dyn_` and a number; the hash of that is its name in the list of characters
([gameplay-ai.md](gameplay-ai.md)). 58 of the 60 characters of the first mission are called so (one-off).

## Kinds of task

On the disc, 1,971 tasks: 0 49, 1 195, 2 200, 3 244, 5 461, 6 194, 7 391, 8 127, 11 78, 12 32.

| Kind | What the first mission says of it | Confidence |
|---|---|---|
| 0 | A script's name, and the variable the script sets | confirmed for one: pobj4 |
| 3 | Characters to be restrained, with a tap of Square beside them; they get stance 3. Killing one sets the objective to 2 | confirmed for one objective; the killing is one-off |
| 5, 6 | Items to pick up, with a tap of Square; things to photograph, through the binoculars | confirmed for one objective |
| 7 | Things to destroy | guess |
| 8 | Demolish a node of the level | confirmed for two |
| 11 | Kill everyone in its areas | confirmed for three |
| 12 | Be in one of its regions. The low six bits of a region's number are the map it is on | confirmed for three |
| 2 | Killing one character of such a task set its objective to 2, so perhaps take alive | guess |
| 1 | Unknown | unknown |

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

## The second mission, as played

| Step | Checked before and after |
|---|---|
| Village: done with the last of its enemies | confirmed |
| Plantation: two sets of tasks; with one set killed it is 0, with both 1 | confirmed |
| Facility: its region is on the second map, at a height of -150 | confirmed |
| Intel: three of eighteen places are in use in a run; which ones differs (the differing is one-off). One map taken, two photos; done with the last | confirmed |
| Stash: the charge, 14 to 20 units away | confirmed |
| Villagers: with the first one restrained, locating is done and the rescue becomes active. Done with the last of seven | confirmed |
| Ten seconds after the last active primary objective the mission ends on its own and is saved | confirmed for the level leaving memory; the seconds are one-off |

Objectives that never became active and the secondary one were not done and did not prevent it. A mission seems to end when
all its active primary objectives are 1; the extraction of the first is one of them (likely).

**Score**: a word at 0986D4DC, which a photo raises by 5, and by 55 when it also completes the objective (confirmed); the display calls it CE (one-off).

**Controls** (one-off): hold Left for the inventory (Triangle binoculars, Square medkit); in them Circle takes a photo when
the light is green, hold Triangle to leave; Right turns free look on and off. Square held for 250 ms reloads, 60 ms does nothing.

## Wrong turns

- A variable set to 2 by a script with a failure message was taken for the mission's result. It is the ambush's.
- The first check of "the level is gone" passed while it was there. It has a control now.
- Put 26 units away from the crates, the charge was not offered. Coming from a height, the player landed on a roof.
- "Sets are alternatives" was wrong twice: one set of two done left the objective at 0.
- Angles and places of photos were fixed by hand at first, and the next run had others; so were the active objectives.
- Kind 1 selectors ignore an index; kind 2 takes one ([gameplay-ai.md](gameplay-ai.md)).

## Not known

Secondary, bonus and crosstalk objectives; what chooses the places and groups of a run; `CHAR`, `MSNv`, `AIMm` and the other sections; how the
results are counted; every other mission.
