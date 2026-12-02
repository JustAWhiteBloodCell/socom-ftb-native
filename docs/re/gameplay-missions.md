# Missions: objectives, tasks and who is in them

FTB2. Static: `tools/re/check_gameplay_missions.py`, all 30 MSNd entries, no exceptions. Live:
`tools/harness/watch_gameplay_mission.py`, 19 of 19 claims, plays the first campaign mission from its start to its end and
saves a state in the second; `watch_gameplay_mission2.py` (24 to 25, as many as the run has items) `watch_gameplay_mission3.py` (15 of 15) `watch_gameplay_mission4.py` (16 of 16) and `watch_gameplay_mission5.py` (18 of 18, with nothing drawn) play the next four, and `watch_gameplay_mission6.py` (24 of 24, twice, with nothing drawn) the one that the menus offer first after them; three campaign missions are open then (one-off). `watch_gameplay_mission7.py` (27 of 27, twice, with nothing drawn) plays the one they offer after that, VILLAGE_SP1, and `watch_gameplay_mission8.py` the next, OLYMPIC_CAMP_SP (42 of 42, with nothing drawn), and `watch_gameplay_mission9.py` WATER_RIG_SP (27 of 27), `watch_gameplay_mission10.py` VILLAGE_SP2 (24 of 24), `watch_gameplay_mission11.py` FORT_SP (26 of 26), `watch_gameplay_mission12.py` SOVIET_BASE_SP (26 of 26), `watch_gameplay_mission13.py` BORDER_TOWN_SP (36 of 36), `watch_gameplay_mission14.py` RIVERBED_SP (24 of 24), the last.
Little-endian, offsets from the start of the entry. `one-off` means seen by hand with no script kept, and is at most `likely`.

## MSNd: the entry

Seven sections, described at 1C, 16 bytes each: begin, end, the end again, and the size with everything that belongs to it.
The first begins at 90; the size of each reaches the next, and the last one the end of the entry (confirmed). Section 1 holds
objectives, 2 tasks, 3 areas, 4 groups (confirmed as records of A0, F0, 44 and 100 bytes; other strides fit almost none). The others are unknown.

A **vector** is begin, end, the end again and a size in bytes, of words. Some are vectors of vectors.

| Record | Offset | Meaning | Confidence |
|---|---|---|---|
| Objective | 00 | **How many of its tasks are in a run**: the low half at least, the high half so many more at most; or all there are, if those are fewer. They are dealt one to a set, and a set gets a second one only when the others have had one. For kinds 1 to 3 and 5 to 8 | confirmed at 17 starts, 85 of 85 objectives (`watch_gameplay_mission_amounts.py`; one of each set is wrong for 33). Among the sets and in them, at random: likely |
| | 30 | CRC-32 of the name of its variable | confirmed live for five |
| | 34 | Hash of a variable, 1 when the objective **can be done**. Its objects' own variables are 3 while it is 0, and then nothing can be used or planted at them | confirmed in the fifth mission; in three more by hand, 20 objectives without exception |
| | 38 | Hash of a variable that makes the objective active. 1 for those the tactical map lists (one-off); 0 and then 1 for two that became active in the second mission | confirmed that they change; likely for the meaning |
| | 3C, 40 | x and z on the map | guess |
| | 44 | Flags: bit 0 secondary, bit 4 bonus, neither primary. 40 and 4 unknown | likely |
| | 60 | Vector of vectors (sets) of task numbers. **All** sets must be done, as far as their targets are in this run | confirmed for two objectives; a set reads as a sub-objective |
| | 84 | Vector of **the objectives that come first**: by the hash at 30 of each, in one mission by the one at 08. With all of them done the objective becomes active and can be done (34 and 38 go from 0 to 1) | that they name other objectives confirmed static, in all that have one, none of which has bit 2 of the word at 98; what it does confirmed in the twelfth mission for four after one, and in the eleventh for one after four |
| | 80 | What it earns when it is done: command equity in the low half, local influence in the high one, signed ([ui-missions.md](ui-missions.md)) | confirmed there; missions 2, 3, 4, 6, 7 and 13 left the player 40, 45, 40, 10, 65 and 140 more, the sum over what was done of this, the tasks' 00 and their 44 |
| Task | 78 | Low 5 bits: its kind (below). The rest is usually 7FFFE0 | confirmed |
| | 00 | What it earns, as an objective's 80 | the same |
| | 44 | **What its person is worth**, the same two halves, earned with the task: 5 and 5 mostly, 5 and 10 in MOUNTAIN, 100 and 100 for the man to capture in BORDER_TOWN, 0 in VILLA, VILLAGE_SP1 and VILLAGE_SP2. Only tasks of kinds 2 and 3 have it, 46 of the 54 in the story's missions | static; that it is earned confirmed by the same, six missions: 35, 15, 0, 0, 0 and 100 of both in those above |
| | 7C | Of kinds 5 to 8: the hash of a node of the level, which is where it is done | confirmed static, 184 of 184 in the missions for one player; live for a charge and for intel, whose places were found by names that hash to it |
| | 80 | Of things to find, the same word for those of which one is in a run (as A01 to A03), 0 for those that are all there | superseded by the word at 00 of the objective; what it is for is not known. Before: likely: the three of eighteen seen in the second mission do not fit. One set of 15 has one word too |
| | 54 | Vector of regions, of kind 12 only | confirmed |
| | D8 | Vector of areas, of kind 11 only | confirmed |
| Area | 04 | How many of the listed groups are in a run: 1 and 2 of 4 and 4 gave three groups with six characters | confirmed for the third mission; in the second the groups have one character each |
| | 10 | Vector of vectors of group numbers | confirmed that they exist |
| Group | 04 | Name | confirmed |

A character of a group is called after it, with `_Dyn_` and a number; the hash of that is its name in the list of characters
([gameplay-ai.md](gameplay-ai.md)). 58 of the 60 characters of the first mission are called so (one-off).

## Kinds of task

On the disc, 1,971 tasks: 0 49, 1 195, 2 200, 3 244, 5 461, 6 194, 7 391, 8 127, 11 78, 12 32.

| Kind | What the first mission says of it | Confidence |
|---|---|---|
| 0 | A script's name, and the variable the script sets | confirmed for one: pobj4 |
| 3 | Characters to be restrained, with a tap of Square beside them; they get stance 3, later 1. Killing one sets the objective to 2 | confirmed for two objectives; the killing is one-off, seen in two missions |
| 5, 6 | Items to pick up, with a tap of Square; things to photograph, through the binoculars | confirmed for one objective |
| 7 | Things to destroy or put out of use. A boat, by an order to the teammate beside it | confirmed for one objective |
| 8 | Demolish a node of the level. Five of one set are all needed | confirmed for three |
| 11 | Kill everyone in its areas | confirmed for four |
| 12 | Be in one of its regions. The low six bits of a region's number are the map it is on | confirmed for three |
| 2 | Take a character alive: done by restraining it. Killing one in the second mission set its objective to 2 | restraining confirmed for one; the killing is one-off |
| 1 | Kill one person | confirmed for one, in a dynamic mission |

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
| Intel: three of eighteen places are in use in a run, of maps and of photos in changing numbers. Done with the last | confirmed for runs of one map and two photos; a run of two maps and one photo is one-off |
| Stash: the charge, 14 to 20 units away | confirmed |
| Villagers: with the first one restrained, locating is done and the rescue becomes active. Done with the last of seven | confirmed |
| Ten seconds after the last active primary objective the mission ends on its own and is saved | confirmed for the level leaving memory; the seconds are one-off |

Objectives that never became active and the secondary one were not done and did not prevent it. A mission does not simply
end when all its active primary objectives are 1. In the third, with its two active ones done and no hostage touched, the level was still there
90 s later (one-off). What else it needs is not settled; in the third the extraction is an objective of its own, not active then.

**Score**: a word at 0986D4DC in the second mission, elsewhere in the third, which a photo raises by 5, and by 55 when it also completes the objective (confirmed); the display calls it CE (one-off).

**Controls** (one-off): hold Left for the inventory (Triangle binoculars, Square medkit); in them Circle takes a photo when
the light is green, hold Triangle to leave; Right turns free look on and off. Square held for 250 ms reloads.

## The third mission, as played

| Step | Checked before and after |
|---|---|
| Warehouse: the groups that areas choose, done with the last guard | confirmed |
| Civilians (secondary): with everyone else dead still 0; done with the second one restrained | confirmed |
| Equipment (secondary): done with a photo | confirmed |
| Charges: done with the fifth, not the fourth | confirmed |
| Hostages: not active until one is restrained, then active and not done. Entering a region that a script waits for completes it | confirmed |
| Extraction: then active, done in one of its three regions, and the level leaves memory | confirmed |

In that region the script tests two variables for 2. One was 1 here, so it set the objective by itself and would have put the hostages to
sleep. In another run the list on screen read 3 of 3 with the objective still 0, until the region (one-off). Probably the
variables hold what was done before in the campaign (guess).

## The fourth mission, as played

| Step | Checked before and after |
|---|---|
| Boat (secondary): Square does nothing, an order to the teammate (Circle, Right, Cross) does it | confirmed |
| Villa: its region counts on the ground floor, not one floor up | confirmed |
| Capture: kind 2, done by restraining the man | confirmed; a try that misses him is taken back, and about half of them do |
| Stash: not active at the start; active after the capture, done when the charge has gone off | confirmed |
| Extraction: being in its region before the charge has gone off does nothing; after it, done, and the level leaves memory | confirmed |

**Earlier missions matter**: a script makes the stash an objective only if two variables are 2, and both are. A radio message says it is
because of the two earlier targets (one-off). One of the two is also tested in the third mission, with another one that was 1 there.
So a variable of 2 probably means an earlier mission was done (likely).

The capture needs luck: the man runs or shoots, differently in each run. An armed one is struck down first by Square (stance 16, RIFLE
BUTT on screen, one-off), thrown up to 40 units away, and gets up after 1.8 s (one-off). A second press beside him in that time restrains him.
Between the two the mission also fails if the teammate dies (one-off).

## How a mission fails

`tools/harness/watch_gameplay_mission_failed.py`, 8 claims, in the second and third missions. What is on screen was seen in pictures of one run each, taken with the software renderer (one-off).

| Finding | Confidence |
|---|---|
| The player's death, by the script command, fails it. The level leaves memory 7.75 s later, twice. A health of 0 that is written into memory does nothing | confirmed; the last one-off |
| On screen: within 1 s a message that it has failed and that the player needs to be taken out. The camera is over the body and looks down. From about 2.5 s it gets dark, at about 5.5 s it is black, under the HUD. Then the screen with the results and the worst grade | one-off |
| The teammate's death is first told as incapacitated; the mission goes on. The level leaves memory 26.75 s after it, twice, so it fails after about 19 s | confirmed for the first time; likely |
| Setting the teammate's health to 1 after 10 s changes nothing of that, nor does Square held for 6 s beside them. A tap of Square helps them up: [gameplay-ai.md](gameplay-ai.md) | confirmed |
| A hostage's death in the second mission sets its primary objective to 2, which is told within a second. The level leaves memory 13.5 s later, twice, so the mission fails about 6 s after the objective | confirmed for the time |
| With the software renderer it was 14 to 15 s, with the failure told at 7 to 8 s | one-off |
| A secondary objective that fails, in the third mission, ends nothing in 32 s | confirmed |

Not looked at: who else's death counts, scripts that fail a mission by themselves, and whether one that is already won can still be lost.

## The fifth mission, as played

| Step | Checked before and after |
|---|---|
| Photos: done with the last of three. The variable that says so also makes the plane an objective | confirmed |
| Plane: an objective then, but its object's variable is 3 and using it is not offered. Being in the hangar's region (04883EC0) changes nothing | confirmed |
| An object in the hangar (node BEE943C9, a door on screen) is used with Square. Its variable becomes 1 | confirmed |
| A script waits for that, for the photos and for the player in the region. Then the plane's variable becomes 0, and the last objective active | confirmed |
| Last objective: a script waits until each of five characters is dead or restrained; three of them were there. Done with the last of them | confirmed |
| Plane: using it is offered (action 1000, on screen PLANT SATCHEL), though none of the items of the inventory is a satchel. The player has one for such a place all the same: see the seventh mission. Its variable becomes 1 at 13.2 s, the objective 1 at 18.2 s after the press | confirmed |
| Then the level leaves memory, 36 s after the press | confirmed |

The crew comes to the plane and kills a player who plants there, so it was killed first. On screen a countdown runs from 0:09. A satchel from the inventory that is
laid down beside the plane goes off and does nothing to it (one-off). A script objective (killing a man and his guards) became 1 while it was not active, and 36 guards in areas made
a secondary one 1 (one-off). Objectives that stay at 0, secondary and bonus, do not prevent the end.

Word 98 of an objective has bit 4 where nothing makes it possible later: of 129 objectives 31 are without it, and of 15 of these a script of the mission sets the variable at 34 to 1 (one-off, static). The engine
takes those that nothing sets for possible from the start.

### Objects that can be used

From reading the routines that offer the prompt, and where said from trying it. A node with a record in ACTN ([actions.md](actions.md)) is used with Square when:

| Finding | Confidence |
|---|---|
| its variable is not 2 or 3. At the plane 0 and 1 offer it, 2 and 3 do not | one-off, at one place; 0 and 1 confirmed for three doors |
| the crosshair is on it, and the point where is nearer on the ground than the float at 44 of its record (30 for all read), and in height than the one at 48 (-1: any) | likely; the crosshair one-off for a door, where it was 40 and not 30 ([actions.md](actions.md)) |
| the low four bits of word 3C say how it is used; 2 here, with action 1000 | likely |
| A charge is another case: the crosshair's object must have one to take, and be nearer than 19.9 (the square below 396) in space. It has nothing to do with the variable | likely. This explains why only some hits nearer than 40 had a prompt, below |
| Variables: 0 to be used, 1 done, 2 not used in this run, 3 not yet (above), 4 not in this mission | 0, 1 and 3 confirmed in the fifth mission; 2 and 4 likely |

### Beside someone armed

`tools/harness/watch_gameplay_mission_armed.py`, 3 of 3 claims, at the starts of the eighth and the thirteenth mission, with other enemies dead.

| Finding | Confidence |
|---|---|
| Someone who has not noticed the player, from about 11: action 40, and Square has them dead 0.2 to 0.3 s later. The player is held to them for about 3.4 s | confirmed for two people; the last one-off |
| Someone who has had the player beside them for 4 s: action 100. Square strikes them down (stance 16) 0.8 to 1.2 s after the press, for 1.4 to 1.7 s, and takes no health | confirmed for three people |
| **Struck down again and again they give up**: the man of the thirteenth mission's capture is offered for restraining (80) after 5 to 6 presses while 100 was offered, never before, and the first press of 80 restrains him and does the objective | confirmed, 4 of 4 starts that differ by 150 ms. All took 21 presses, as the routine that presses has a rhythm of its own: presses that were not offered may have counted, so the number of blows is **not** known |
| Giving up is stance 43, and 80 is offered when they stand again | one-off: two of three runs showed 43; 4.7 s from it to the press in those |
| Two people of no task gave up too, after four blows each | one-off; in some twenty further tries nobody did, as the player was felled or the blows went on missing, so it is open whether all can |
| What brings it about: the number of blows, the time, or chance | unknown |
| Stance 3 is not only of the restrained: one man stood in it before anything was pressed. `Mission.restrain` takes it for success, so its result is only good with the objective's | one-off |

In the engine four blows make anyone give up who is on the enemies' side and nobody's task of kind 3, once they are up again; that number, whom it holds for, and how far it reaches (18 and 22)
are ours; what they look like is in [animations.md](animations.md). Both prompts are offered to the sides too, as restraining is.

**Corrected**: that a second press while they lie restrains them (fourth mission) was not seen again, in three people; there too it was probably the blows before.

## The sixth mission, as played (the dam)

Seven objectives are active from the start and can be done; the extraction can not.

| Step | Checked before and after |
|---|---|
| Gun: its set has a region and a crew to kill. **Being in the region behind it is enough**, with the crew of 2 alive | confirmed |
| Complex: two regions in its set. One is enough | confirmed |
| Charges: done with the third, not before. Each went off before the next was planted | confirmed |
| Photos (secondary), of what the charges blow up: 2, failed, after the third. A script does that when the charges are done and the photos are not | confirmed that it fails; the script read |
| Intel: one of three places is in use, taking it does it | confirmed |
| Helicopter to demolish: Square, and it goes off | confirmed |
| Extraction: can be done later than those, within 90 s, after a script has waited until the radio is free, so that it varies (within 20 s in one run, not in another). Then in its region | confirmed; the reason read |
| The level leaves memory | confirmed |

The patrol (secondary) was left alive and did not prevent the end. The gun's set and the complex's have the word 2 at the start of the objective's record, and the charges' 3, the
intel's 1: it is how many are in the run (see 00), not how many are needed, as the first two need one (confirmed for these). Alternatives may be the kind 12 (guess). **A charge and the satchel kill the player beside them**, with health at 1000.

## The seventh mission, as played (the first in the village)

| Step | Checked before and after |
|---|---|
| Three houses: nothing starts until the player is in the region `rebel_intro1`. One of them is the rebels': word D8 of the two in it is 84000000, of those in the others 40000000 | confirmed for one start; always the third there |
| In the other two, both people dead (or, by the script, restrained): done. The rebels' is done by going into its region | confirmed, each before and after |
| The wife: an objective only once the player is in the region `NIGHTOWLobj` after that | confirmed |
| Done with her three guards dead **and** her restrained; not by the guards alone | confirmed |
| Convoy: it comes when the player is in `convoyout`, but only after `rushtrig1` and then `NIGHTOWLobj`. The vehicles' node is hidden until then | confirmed |
| Its crew of 4 dead is not all; the vehicles, which stand by the objective's place on the map and not where their node begins, are blown up with Square | confirmed |
| Bridge: using it is offered, and Square does nothing: on screen, that there are no more charges and the teammate has to place this one | confirmed that it does nothing; the text one-off |
| Circle, Right, Cross: the teammate plants, walks off, and it is done. The order was not offered with the teammate before the crosshair | confirmed; the last one-off |
| **A script kills whoever is on the bridge or under it** when it goes, also one who cannot die otherwise | read, and seen once |
| With the houses, the wife, the convoy and the bridge done the level leaves memory | confirmed |

The word D8 of those people is 84000000 for the rebels that were looked at (four) and 40000000 for their enemies (five): one-off. The other mission in this village is another file
(the tenth). The other four objectives, all bonus, stayed at 0.

So **one satchel per mission can be placed by the player, further ones by the teammate** (confirmed in two missions, this and the eleventh; in the sixth the only one). Charges are another thing: five in the eighth.

## The eighth mission, as played (OLYMPIC_CAMP_SP)

The guns are the only objective at the start.

| Step | Checked before and after |
|---|---|
| Photos and hostages: objectives once the player is in a region (2681D80), and the photos' variables then go from 3 to 0 | confirmed |
| A photo of each of three nodes, and not before the third. Each is a set of its own, so all sets are needed here | confirmed |
| Four of the eight hostages **are wounded**: stance 11, health 0. Scripts make them so at the start, with PARAM 15 set to 1, then health to 0; a script that sees health above 0 sets 15 to 0 | confirmed that they are; the script read |
| **Healing**: beside someone wounded the prompt is action 200. Square gives health 0.75 and they get up (stance not 11); then the prompt is 80, restraining. The prisoner, whom a script sets to full afterwards, has 1.0 | confirmed for five |
| Healing is offered up to about 25 on the ground (24.0 yes, 25.3 no; less where something is between), has its effect as soon as Square is let go, and gives 0.75 four times of four; CE55F006 counts it | confirmed, `watch_gameplay_mission_heal.py` and one-off for the count |
| Who can be healed: not PARAM 15 (off and on make no difference). A hostage killed by the command had it offered, two others not | one-off |
| A hostage's variable is 1 when restrained, the wounded after healing; with all eight the objective is done. By the script 2 if one dies after that | confirmed; the death read |
| Prisoner: an objective in region 1902680. Then region 2E813C0, and healing them. Restraining is not needed | confirmed |
| Two things that are no objective to begin with: blowing up one makes it one, the other does it (bonus) | confirmed |
| Three guns, with a charge each, then the level leaves memory. **Five charges in all were there to plant** | confirmed |

An objective that counts those hostages as characters to be restrained (8 tasks of kind 3, word 98 is 628) has 2 at the start: likely one wounded person counts as dead for it. Its variables say it is not shown, and did not matter.
A run in another order (photos and guns first) ended while the rest was not done: those two were the only primary objectives active then, which ends a mission (one-off; the engine ends it there too).

## The ninth mission, as played (WATER_RIG_SP)

| Step | Checked before and after |
|---|---|
| Deck: two groups to kill, 4 and 5 people. Done with the last of both | confirmed, one by one |
| Power: an objective in the region `controlroom1`, not by the deaths alone | confirmed |
| Its object (kind 7) is used with Square, and it is done | confirmed |
| Then an ambush: people with stance 11 and no health are its reserve. It ends when eight are dead or the player is in `RaidEnd`. **Left alone they shoot the teammate down within 50 s; the teammate is up again once, and then the mission is lost** | confirmed that going on with them dead works; the teammate one-off, from pictures |
| After it a countdown, told on screen: 600, 330, 270 or 210 s for the four difficulties, the last 60 of them in another phase | read; 330 one-off on screen |
| Guns: an objective on the top (`skytop`), but only after `RaidEnd` and then `civhelp1` | confirmed, also that before those the top does nothing |
| The five people there dead, and two charges: done with the second charge, not before. In a run where it was not yet an objective it was done the same | confirmed; the last one-off |
| Intel, a photo, and a door that is used to let someone out: bonus, each, before the power | confirmed |
| With the guns the level leaves memory. The countdown stops | confirmed that it leaves; the stop read |

Three objectives of kind 12 have the same region, none is ever done, and scripts show one after the other: they are what is told next, as "go there" (likely).
What the script at 7C of an objective ([story.md](story.md)) does was seen after two of them.

## The tenth mission, as played (VILLAGE_SP2)

| Step | Checked before and after |
|---|---|
| Wounded villagers have the bit 80000 in word D8 of their object, stance 11 and no health (ten in this run). Healing them is as in the eighth mission: 0.75 | confirmed |
| Helping is done with the fifth that is healed | confirmed, one by one. A script counts them, and another one at ten is for the other mode of the second objective (read) |
| The place to rescue somebody at, an objective once in region 60815C0: of two objectives with one variable, one is active (a variable says which, set by a script at the start). Going there is none any more | confirmed for the slums; the plaza not seen |
| His three guards dead out of sight is not enough; then he must be in the player's view. Both objectives are done, as they have one variable | confirmed |
| **Standing before him with the guards alive loses the mission** (a script waits for him to die, sets 2 and ends it) | two runs; the script read |
| Church: done with the third of three rebels restrained. Those were friends in stance 2 and 94000000. Then the raid is an objective | confirmed |
| Raid: the player in `CHURCHMAIN` starts it, twelve raiders come in waves by a counter. With all twelve dead it is done, and the level leaves memory | confirmed |
| A photo (bonus) | confirmed |

Also wounded, but without the bit, and lying with the guards, is one that the first run went to: the mission was lost.
Of the raid, two regions have a warning and two fail it when the player leaves by them (read).

## The eleventh mission, as played (FORT_SP)

Five primary objectives are active from the start, in any order; the extraction is not and cannot be done.

| Step | Checked before and after |
|---|---|
| Getting in: one set of two regions. Being in one is enough | confirmed |
| Control room: its three people dead, not before the third | confirmed |
| Four generators, a charge each, done with the fourth | confirmed |
| Tanks: a satchel with Square (action 1000). It goes off, done | confirmed |
| Radar: the same prompt, but **after the first satchel Square does nothing**: on screen the player is out of charges and the teammate has to place this one. Told to (Circle, Right, Cross with them beside) they plant it, it counts 5 s down, and it is done | confirmed, as in the seventh mission; the text and the count from pictures |
| It may take two orders: the teammate does not always get to the place | two runs of three |
| Three intel objectives: one of three places each is in use, the others' variables are 2. Taken with Square, and a photo (all bonus) | confirmed |
| With those five done the extraction can be done; being in its region does it, the player is walked off and the level leaves memory | confirmed |

## The twelfth mission, as played (SOVIET_BASE_SP)

| Step | Checked before and after |
|---|---|
| Valley: four people to kill, done with the last | confirmed, one by one |
| Radar: two sets, two people and an object of kind 7. The people alone are not enough | confirmed |
| **That object is the teammate's**: no prompt for the player from 32 places or angles, but an order to the teammate (Circle, Right, Cross, with the crosshair at it and them beside) is offered, and they put it out of use | confirmed |
| With the radar's done **four objectives whose record names it** (84) become active and can be done; the intel's variable goes from 3 to 0 | confirmed |
| Hostage restrained (one of three was in the run): done. Base: three sets of people, done with the last. A region: done | confirmed |
| In a run in which the radar was not done the hostages' and the base's were done all the same: "can be done" holds back objects only | one-off; not seen for the region, which was not done then |
| Intel: one of fifteen places in use; two charges for a bonus one; a satchel for the last primary one | confirmed |
| The crosstalk objective stays out. With the valley's, the radar's, the base's and the last one done the level leaves memory | confirmed; that it is these four read |

## The thirteenth mission, as played (BORDER_TOWN_SP)

| Step | Checked before and after |
|---|---|
| Informer restrained: the one primary objective at the start, done. Then the four that name it at 84 become active and can be done (charges, capture, evidence, depot) | confirmed |
| Injured: an objective in the region `InjuredCivs`. Three lie wounded; healed and then restrained, done with the third | confirmed, one by one |
| Depot: being in a region | confirmed |
| A man to be taken alive, restrained. Killed, the mission is lost | confirmed; the loss one-off |
| Papers: two of twelve in the run, one of each of two sets; evidence: a thing and a photo, one of each of two sets | confirmed |
| Four charges (secondary) | confirmed |
| Tank: an objective, and can be done, a while after evidence, informer and capture, when the script of one of them has spoken | confirmed that after them; the script read |
| Kind 7, use 2 and radius 30, and the player is never offered to use it (24 places): the teammate is told to, and the level leaves memory | confirmed |

That photo was only counted from nearer than in other missions (28, in a small room), not from 45.

**A crash of the game's own**: an order to the teammate is given the point the crosshair is at; if that is in no cell of the grid, the search for a place near it starts from cell FFFFFFFF, which has no map, and
reads address 1C. Done from inside the tank's wall, where no player gets, PPSSPP stops (seven times of seven, read and by breakpoint). An engine has to refuse such a point.

`08D3DC88` is 1 while the screen says what the teammate can be told to do with what the crosshair is at (confirmed for the radar and the tank; not so in a dynamic mission at the dam).

## The fourteenth mission, as played (RIVERBED_SP)

The last that the menus offer.

| Step | Checked before and after |
|---|---|
| Clearing: four sets of people, done with the last of the last | confirmed, set by set |
| Guns: an objective in region `r_ShipReveal`. Three charges, done with the third | confirmed |
| Vehicles: an objective in `r_AtVehicles`, and their variables then go from 3 to 0. One satchel by the player, the other by the teammate | confirmed, as in missions 7 and 11 |
| A photo and a charge (bonus) | confirmed |
| The man: with all else done the mission goes on for him. Beside him, unhurt, nothing happens in 8 s | confirmed |
| With health 0.9 he surrenders (a script waits for less than 0.95 and orders STATE 6), and a script sets his health to 0.01 | confirmed; 0.95 read |
| Restrained then: his objective is done, and the level leaves memory. By the script his death does it too | confirmed; the death read |

His stance after surrendering is 42, the one that people in the eighth mission had for 2 s while being restrained, before 3.

## All fourteen

The menus offer them in this order: MOUNTAIN, POPPY_FIELD, HEROIN_COMPLEX, VILLA, AIRPORT, DAM, VILLAGE_SP1, OLYMPIC_CAMP, WATER_RIG, VILLAGE_SP2, FORT, SOVIET_BASE, BORDER_TOWN, RIVERBED
(one-off: the first three by their folders in the scripts; after the sixth, three were open, and the first on offer was taken each time). Each was played to its end from what its files say.
How each ends: by an extraction (kind 12) where one has bit 3 at 44, else with the last primary objective. Played were the commands and the buttons that the objectives need; people were killed
with the script command and the player was kept alive and put from place to place, so nothing here says how hard or how long they are.

## Air strikes and supply drops

`tools/harness/watch_gameplay_mission_called.py`, 12 of 12 claims in the fifth mission. Through the binoculars ([weapons.md](weapons.md)), where each has a bar and says how many there are and were.

| Finding | Confidence |
|---|---|
| Cross held for 3.0 s calls a strike, Square a drop. The bar fills with the time; let go of sooner it is spent on nothing | confirmed; the drop's three seconds from its word and one call |
| One of each is there with nothing bought, in the lobby of the ninth mission and at the starts of five others | one-off, seen |
| Called, one is spent, the binoculars are put away, and the time of the bar is -16.9, from where it rises by a second each second, so that it is 20 s until it can be full | confirmed for the first and the number; the rest one-off |
| **The bar does not begin to fill** where the cell of the path's grid ([gameplay-ai.md](gameplay-ai.md)) at the target has bit 26, or there is no cell; with the player's own cell the rule is wrong more often (57 of 66 rather than 65) | confirmed, 23 of 24; by hand 65 of 66 in two missions |
| For a strike and a drop it is the same | confirmed, 24 of 24 |
| Too near is no reason: 23 away was taken | one-off |
| **Four kinds**, by the variable `ui_maAirstrikeType` that each mission sets: 1 in VILLA, DAM, AIRPORT and OLYMPIC_CAMP, 2 in HEROIN_COMPLEX, the villages, WATER_RIG, FORT and SOVIET_BASE, 3 in MOUNTAIN and POPPY_FIELD, 4 in RIVERBED and BORDER_TOWN | confirmed static |
| Each mission has one script of these: 6DD5113E with kind 1, 0332B307 with 2, 1967481B with 3 (and in FORT, whose variable says 2), which calls E513C680, and AD2C1AA5 with 4. Command 40 (FIRE_WEAPON) in it names the weapon, an object and where from it, in the fifth to seventh operand | static; that it is started by the call one-off, kinds 1 and 2 |
| Kind 1 waits 6 s and fires every 0.1 s, 80 times, as its object goes along a path; kind 2 fires 18 times in two rounds 2 s apart: at the target, 80 from it on four sides and 150 to both at four corners, and then at four corners of 80 and 150 on four sides. Kind 4 the same, some frames apart | the times of kind 1 confirmed (5.9 to 14.4 s after); the rest read |
| The weapons are 4B71CF1B and ADC93C65, whose ammunition is the same: blast 10,000 and radius 150 ([weapons.md](weapons.md)) | confirmed static |
| Enemies put round the target, dead of kind 1: 6 of 7 at 60, 7 of 8 at 120, 4 of 8 at 180, 0 of 6 at 240, 0 of 5 at 320, between 6.2 and 8 s after the call | confirmed |
| Kind 2, with enemies on uneven ground: some of those at 60 to 240 from 5.7 s on, more at 8.1 s, none at 320 | one-off |
| The teammate, some 200 away, went down, and then the mission had failed for that | one-off, seen |
| A drop: the armory opens over the picture 16 to 18 s after the call, though the player was 200 from the target; there is a crate (a node), and a use in ACTN for it | one-off, seen |
| **A drop has its own bar and time**: called, the drop's goes back to -16.9 and the strike's stays as it was | confirmed |
| The crate, the node `animated_supplycrate` that every level has, is shown 9 s after the call, high over the target, falls onto it, and is hidden again 17 s after, when the armory opens. Of one fall, as far aside (to -x and +z) and above where it lands: 335 and 803 at 9 s, 248 and 598 at 10.5, 153 and 525 at 12, 72 and 306 at 14, 21 and 95 at 16 | the times and the fall confirmed; the way it comes from one-off |
| Every mission has one script for it, CA4279A3, which calls the crate's; what it does there was not followed | static |
| While the armory is open the mission stands still: one who walked before did not move any more, nor anyone else. Up and down choose in it, and Circle asks whether to leave the drop, with Yes and No; Yes goes back to the mission | the first confirmed; the rest one-off, seen |
| What choosing there gives, whether rounds are filled up, and whether a drop can be called again | unknown |
| Nowhere in HEROIN_COMPLEX: all its cells have bit 26, 49,008 of 49,016 | static |
| Bought ones are what a mission begins with, 3 of 3; what comes of them afterwards is in [ui-missions.md](ui-missions.md) | one-off |
| How strikes are refused in other ways, and what weather does | unknown |

In the engine a drop is Square held through the binoculars, with one at the start (none can be bought yet), its own bar, and the crate falling between the times above, in a straight line from each to the next (ours); then the mission stands still until Circle leaves the armory, which is not shown and asks nothing (ours), and nothing is chosen there. Its script is not run. Where those with a path of their own land is within 80 of the target, as even as by chance (ours), and what a bomb does to whom is by the rule of grenades with its own radius (ours).
All 14 missions have their script fire in it: 86 times from 6.0 s on with kind 1, 18 times from 1.6 s with kind 4, 10 times from 4.6 s with kind 3, and 18 from 4.6 s with kind 2, where the game's first were dead at 5.7 s. The sky is asked of the first map of cells only.

## Dynamic missions

`DYNAMIC.ZDB`, 13 of them (WATER_RIG's in a directory of its own, VILLAGE_SP1 has none). The menus offer one at a place on the map that is won, and make it up anew: at one place and one time they offered demolishing and
a capture, later hostages and bombs (one-off). `tools/harness/watch_gameplay_mission_dynamic.py` checks four starts and plays their primary objectives to the end; which kinds come together is from 30 starts at three
places (rig, dam, airport; 10 each, the moment of deploying differing by 0.3 s), which is one-off.

| Finding | Confidence |
|---|---|
| The file is a template of all there can be. Objectives 0 to 11, in 11 of the 13 files: kill someone (tasks of kind 1), take someone (2), rescue (3), intel (5, and one of kind 0), photos (6), bombs (7), sabotage (7), an area (11), demolish (8, or 7), a thing that all have (5), small charges (8, bonus), the way out (12). FORT and VILLAGE_SP2 lack one of them, so their numbers shift | the kinds static, by a listing that was not kept: one-off; the names from the texts on screen |
| Objectives 12 to 22 are the same again but have no variables and are never chosen | confirmed for four starts; in the 30 none |
| **In memory the word at 44 says what is chosen: bit 20 that it is, bit 0 secondary, bit 4 bonus, neither primary.** In the file it has none of them but in the one bonus | confirmed for four: the list on screen has them as gold (primary), grey (secondary) and not at all (bonus) |
| Primary are one or two | confirmed for four; 30 of 30 |
| What is chosen can be done (34 is 1) and is active (38), a bonus is not active | confirmed for four |
| Tasks that are in a run have variables. Of a set of three alternatives there is one, seldom two, or none: a killing or taking has one set with one | confirmed for four (at most two); 30 of 30 |
| Rescue, intel, photos, bombs and sabotage had at least three sets filled | one-off, 30 starts |
| Only primary were: killing, taking, bombs, demolishing. Only secondary: photos, the area. Secondary or bonus: intel. All three: rescue and sabotage. Never killing and taking together | one-off, 30 starts |
| 0 to 3 secondary and 1 to 4 bonus ones | one-off, 30 starts |
| The way out (last flag) is neither active nor possible at first. **When the last primary one is done it opens**, the secondary ones not being needed; in one of its regions the level leaves memory | confirmed for four; with one left of two it stays shut, three of three |
| Kind 1: one person to be killed | confirmed for one |
| Bombs: the teammate's, by the order at the right of the wheel. Sabotage: as the record's mask (4C of [actions.md](actions.md)) says. Rescue: restraining each | confirmed for two, one and two missions |
| That objective 9, which all have, is for a joke mode that a script opens (99 of something) | read |

In the engine a mission is made up by a seed, with those that were only primary, only secondary or anything as in the table (so that bombs are the first, sabotage the second of kind 7), primary ones one or two of equal chance, 0 to 3 secondary
ones, and all that could be a bonus one is it: those shares are ours. How many things there are of each is as the word at 00 says.

Not known: what picks the kinds, what the menus' command equity adds up, and everything of the other 9 places but the mountain's. `told` in `watch_gameplay_mission12.py` had taken
the word 08D3DC88 for "an order is offered"; in the dam's it stayed 0 with the order on screen, so it holds only where it was found.

## What the progress of missions 1 to 4 hangs on

Read from the scripts that set an objective's variable or its activating one, and from those that call them (one-off, a listing not kept).

| Mission | Conditions in them | Orders in them that matter |
|---|---|---|
| 1 | INREGION, PARAM, variables | CALL_ANIMATION, CALL_SEQUENCE, PARAM, STATE, MAP |
| 2 | INREGION, variables | CALL_ANIMATION, CALL_SEQUENCE, OBJECT_ACTIVE_STATE, MESSAGE |
| 3 | INREGION, variables | CALL_ANIMATION, PARAM |
| 4 | INSTATE, INVIEW, INREGION, PARAM, variables | STOP_ANIMATION, GOTO, STATE, TEAM, SIGNAL, STOP and CALL of scripts |

All conditions used by all the scripts of the four missions are EXPRESSION, VALVE, PARAM, INREGION, INSTATE, INVIEW and RANDOM_WEIGHT. What the
orders do is in [gameplay-script.md](gameplay-script.md) and [gameplay-ai.md](gameplay-ai.md); of those in the table only SIGNAL, and the
other states of STATE, are unknown.

## Where and for how long actions work

`tools/harness/watch_gameplay_ranges.py`, 14 of 14 claims, in the third mission. 08D3D444 is 1 while the prompt of an action is on screen, and
08D3D44C is which one: 40000 for a charge, 80 for restraining (confirmed by those claims; that the prompt is what is drawn was seen by hand).

| Finding | Confidence |
|---|---|
| Restraining is offered within 25 units of the character and up to about 75 degrees off ahead: 33 of 33 within 24.5 and 70, none of 80 beyond 25.5 or 95. The limit angle is between 70 and 95 | confirmed |
| It takes 2.8 s from the press to stance 3, in which the player is in stance 8 | confirmed; the stance one-off |
| A charge is offered only if the crosshair is on the charge's own object: 64 of 69 prompts in a fit. None within 40 to 70 units | one-off for the crosshair; confirmed for the distance and for facing away |
| Of crosshair hits less than 40 from the eye, only 64 of 104 had a prompt; the limit of 19.9 (*Objects that can be used*) is probably why | one-off |
| It goes off 9.62 s after the press and its variable `gv_...` becomes 1 then | confirmed, two charges; a third one-off |
| A press of 40 to 150 ms plants; 200 ms and more does not. A 60 ms press was taken for doing nothing | confirmed |

`tools/harness/watch_gameplay_intel.py`, 10 of 10 claims, in the second mission, on the intel and photos one start had:

| Finding | Confidence |
|---|---|
| Action 1000 is taking intel. At level view it is offered if the place is 0 to 28 units ahead of the player and at most 6.5 to either side of a line 3 to the right: 124 of 130. Only its distance explains 87 | confirmed |
| From the view raised or lowered by up to 36 degrees the same; at 48 down about half as often, at 60 a quarter | one-off |
| A weapon on the floor has actions 400000 and 800000 and comes before the intel | one-off |
| 08D3EB58 is 1 while the light of the binoculars is green | one-off for the light; confirmed that it changes with the aim |
| It is green when the picture is near the middle of the view: for one picture within 4 to 7 degrees sideways at 45 and 60 away, for the other up to 13, and in a band of 15 degrees or more up and down (the sweep was cut at the top). At 30 degrees to the side it never is | confirmed for two pictures; whether it is the picture's own outline is a guess |
| How far it works: 80 away did | one-off |

Not measured: whether walls block restraining or photos, the farthest photo, and pick-ups other than intel.

## Wrong turns

- A variable set to 2 by a script with a failure message was taken for the mission's result. It is the ambush's.
- The first check of "the level is gone" passed while it was there. It has a control now.
- Put 26 units away from the crates, the charge was not offered. Coming from a height, the player landed on a roof.
- "Sets are alternatives" was wrong twice: one set of two done left the objective at 0.
- Angles and places of photos were fixed by hand at first, and the next run had others; so were the active objectives.
- A player put at the floor can hang 2.6 above it, where nothing it does works: no walking, no restraining. Dropped from
  higher, it lands. The button was blamed first.
- Two guards were put to sleep for fear of failing something; nothing depended on them.
- Mission failures during the capture were put down to the player's health; it was the teammate who died.
- A player put beside a charge died with it, and the mission failed behind a search for the next one. Pictures showed it.
- The plane was given up once: 40 places, two airstrikes. Its variable at 3 was the reason, which nobody had looked at.
- A boat's Square prompt was looked for in vain: only the teammate can be told to disable it (from the places tried).
- A run of the second mission's script showed things that fixed spots and single checks had hidden: another place for the map, two
  maps, a villager whose stance was missed, and once a rescue that was active before any villager was restrained (cause unknown).
- Kind 1 selectors ignore an index; kind 2 takes one ([gameplay-ai.md](gameplay-ai.md)).

## Not known

Secondary, bonus and crosstalk objectives; what chooses the places and groups of a run; `CHAR`, `AIMm` and the other sections; how the
results are counted; what a mission is like for a player who walks and shoots.
