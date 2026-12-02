# What a mission counts for its results

FTB2 (UCUS-98645). The page of results after a mission ([ui-missions.md](ui-missions.md)) shows 17 statistics that the program gives it as `uivar_Stat`
names: kills with a knife, in close quarters and unseen, head shots, rocket and grenade kills, enemies captured, team commands, the four kinds of
objectives, and grades of stealth, accuracy, teamwork, objectives and all. This is what is known of how they are counted, so that the engine can count
them in a mission's state; the page itself is the menus'.

## Seen

| Finding | Confidence |
|---|---|
| The names are strings in the data of the movie of results, in RAM before the page shows; the program answers them as the page opens, and writing into RAM afterwards changes nothing on it | one-off |
| A run of the first mission by `watch_gameplay_mission.py` (enemies killed by scripts, one charge planted, nothing fired): every kind of kill 0, primary objectives 5, secondary 0, bonus 0, crosstalk 0 of 1; stealth C, accuracy A, teamwork A, objectives B, final A | one-off, a picture |
| A word at 08CF5A2C went from 0 to 1 to 2 as two villagers of the second mission were restrained; its neighbours change with it, as a list of small numbers does, not as counters: it is not what the page shows | one-off |

## Where the program keeps them

As a mission ends the program gives each statistic by its name (without `uivar_`), as it is in the program's data, and works the grades out of them.
They are 16-bit numbers of one object, which the word 08D06218 points to (read: the code that gives them, which runs as the mission ends, before the
loading screen):

| At | Name, as the program gives it | Confidence |
|---|---|---|
| 73C | PlayerHeadShots: 1 as an enemy was killed by a shot (with 0.01 of health left, so the first hit killed; where it hit was not seen) | read; one-off |
| 73E | Kills through the torso (no name given; see below) | confirmed |
| 740 | PlayerCQBKills | read |
| 742 | PlayerStealthCQBKills | read |
| 74A | the player's shots: one more for each press that fires, 12 for 12 in six runs, also when nothing is hit | one-off, six runs of the second mission |
| 74C | EnemyShotsFired: rose with the shots of an enemy at the player | read; rising one-off |
| 746 | hits: 2 of 8 shots in a run where the enemy was hit twice, 2 of 2 in one that killed | one-off, two runs |
| 746, 74A | what the stealth grade is worked out of, so likely the accuracy too: hits of shots | read |
| 74E | TotalKills: 1 as the player shot an enemy dead | read; one-off |
| 754 | rose as 74C did while an enemy shot at the player, and by 1 as a man of the fourth mission was restrained (who had shot 3 times) | one-off |
| 766 | team commands: one more for each order given through the team's menu, 2 for 2 | one-off |
| 76A, 76C, 774 | rose as the man of the fourth mission was restrained (76C by 6, the others by 1) | one-off |
| EnemiesCaptured is worked out by code that also reads 774, not given as one counter; that 774 is the number of enemies restrained is likely, from the one capture | read, one-off |
| 76E | StealthKills: 1 as the player shot dead an enemy who faced away and had not noticed the player | read; one-off |
| 770, 79E, 7B0 | rose by 3, 2 and 1 with that kill | one-off |
| 7A6 | 2253 at the end of the first mission's run | one-off |

The program's data names some that the page does not show: AlarmsTriggered, EnemyShotsFired, TeammembersWounded and TeammembersDowned, and the
grades StealthPct, AccuracyPct, ObjectivesPct and OverallPct are worked out there too (read).

States to go on from (`.harness/states` of the gameplay-re worktree): `pre-res-02.ppst` to `pre-res-15.ppst`, every 2 s from the first mission's extraction on: the loading
screen at 02 and 03, the page from 04 on.

## Not known

What adds to each of those that are only read, where those of rockets, grenades, accuracy, alarms and objectives are, and how a grade is made of them.

## Grades

Each grade is a number from 0 to 100, handed with its name (StatStealthPct, StatAccuracyPct, StatTeamworkPct, StatObjectivesPct, StatOverallPct) to one routine
that turns it into a letter. To see them, the counters were written as the first mission's extraction ended and the numbers caught where that routine is
called (`.harness` probe from `pre-res-00.ppst`); with nothing written they were 100, 47, 90, 70 and 75.

| Finding | Confidence |
|---|---|
| **Letters**: 75 and over A, 50 and over B, 25 and over C, under that D | read; A for 75 and 77, B for 61, C for 47 seen |
| **Stealth**: 50, and 4 for each stealthy close-quarters kill (742), 3 for each stealth kill (76E), 2 for each close-quarters kill (740), less 1 for each of 76C and 25 for each alarm, from 0 to 100. Alarms are the mission's variable 52C32394, which scripts count | the sum confirmed by seven cases of the counters (742 3: 59; 740 5: 57; 76E 5: 62; 76C 0: 50; 76C 60: 0); alarms read |
| **76C grows by 3 for each enemy who notices the player**: three enemies of the second mission that noticed the player 40 away, 5 s after, wrote it three times, 3 each, one for each of them; 3 at the end of the first mission's run, 6 as the man of the fourth mission was restrained and his mate noticed | the writes one-off; that it is noticing likely |
| **Teamwork**: 90 with no team command, one more for each (5: 95), up to 100 (30: 100); with any shot of the player's counted (74A over 0) it was 40 less, whatever else was written | seen, eight cases |
| **Accuracy**, of the player's side (the player's object is the one 08D06218 points to, and the teammate's block counts as well): 100 if nobody of it has fired; else 25, 4 more for each head shot (73C), 3 for each kill through the torso (73E), 5 less for each of 748, from 0 to 100. How many shots does not matter: 1, 10 or 100 gave the same | confirmed, nineteen cases of the counters, the player's and the teammate's (5 head shots: 45 with 5, 10 or 20 shots; 10 of 73E: 55 with 10 or 40; 2 and 2: 39; 20 head shots: 100; 748 3: 10, 5: 0) |
| Every character has a block of these counters at 73C of its object; the routine goes through the list of characters and takes those of a side. Whether 746, 770, 79E or 7B0 matter (they did not, alone) | read |
| **748 counts the player's hits on hostages**: five shots that killed a hostage of the second mission added 5 to 748 and to 746, which counts every hit; that death added 1 to 75A | one-off, two runs |
| **73E counts kills through the torso.** Where a character dies the game keeps why at 9AC of its object, and as it is killed by someone of the side the reason picks the counter: a head that runs out gives 73C, a torso that runs out 73E, and a third reason the close-quarters kills of 740. With the head and limbs of an enemy of the second mission given 1000 points and the torso 0.01, one shot killed it and added 1 to 73E, twice; the other way round, two shots added 1 to 73C. A kill through a limb, whose overflow empties the torso, has another reason and counts in neither, which is likely why 73E did not move as an enemy was killed from behind (5 shots) | confirmed for 73E and 73C, three runs (`.harness/gp/t73e.py`, not kept); the limb read, not run |
| Rocket and grenade kills are not in these counters: the program sums a table of kills by weapon (16 bits for each of the game's sorts of weapon, at 7AC of the block) for five sorts, 79, 87, 97, A4 and B9 (hexadecimal), which are likely the grenades and launchers; which is which was not looked at | the first seen, two runs; the table read |
| Teamwork's 40 less is for any shot of the side, the teammate's too | seen |
| **Objectives**: 70 for all primary ones done, in proportion to how many are (4 of 5: 56, 3 of 5: 42), and 23 in proportion to the secondary ones done (those with bit 1 of word 44 of their record, 4 in the first mission: 0, 1, 2, 3, 4 gave 70, 75, 81, 87, 93), the sum rounded down. A primary one at 2 (failed) counted as one done. The campaign's own bonus ones (bit 10) done added nothing | the primary and secondary parts confirmed by twelve cases of the variables, written as the first mission ended |
| **The last 7 are for bonus objectives of the place's template** (the one dynamic missions are made of, [gameplay-missions.md](gameplay-missions.md)): the game makes it up in a mission of the campaign too, and of its records in memory those chosen as bonus (bits 200000 and 10 of the word read as 44 of a record) are a third kind, 7 in proportion to those done. A record with only one of the two bits is not counted at all: so are the campaign's own bonus ones and the template's primary and secondary ones. Of the first mission three are chosen; setting their variables to done one by one gave 72, 74 and 77 | confirmed, four cases; read for the bits |
| **A kind that a mission does not have gives its share to the primary ones**: 23 with no secondary one, 7 with no bonus one. The sum is in single precision, the fractions times 0.70 (with what is added), 0.23 and 0.07, then times 100 and cut off; that reproduces all sixteen measured cases | read; the cases confirmed |
| A primary or secondary one is only counted where its variable of being active is not 0, or it has none; whether that is our `active` is likely | read |
| **Overall**: 5 % of accuracy, 5 % of stealth, 25 % of teamwork and 65 % of the objectives', rounded down | confirmed: the only whole weights that give all nineteen cases seen |

## In the engine

`State::tally` counts, 16-bit and saved with the state: the player's shots and hits (`sim::count`, from the shots of each step), kills by them, of those
the ones where the head was hit through and those of someone who had never noticed anything (ours: also not one who had been alarmed before and had
forgotten), and orders to the team (`sim::tell`; one that has nothing under the crosshair to be about does not count, which is ours), and knife kills, which are only for who has not noticed,
as stealthy close-quarters kills (that they count as kills and as close-quarters kills as well is ours). `sim::stealthGrade` and `teamworkGrade` work
the grades out as above, with 3 less for each enemy who is alarmed for the first time (`Tally::noticed`; others are not counted, ours), `objectivesGrade` from the mission's objectives as above, in single precision: the campaign's
bonus ones are left out and its template's are taken as there and not done (likely: seen in the first mission), and a made-up mission (`Mission::madeUp`)
counts its own bonus ones (likely; how the game counts the primary and secondary ones of such a mission was not looked at), `accuracyGrade` of the player's and the teammate's shots and kills through the head, less 5 for each of the player's hits on someone who
is no enemy (`Tally::innocentHits`; the teammate is not counted as one, ours), 3 for each kill through the torso, the player's and the teammate's (`Tally::torsoKills`, `mateTorsoKills`: one dead with the head left and no limb, which is how a torso that ran out leaves the parts; likely), `overallGrade` of the four, and `letterOf` makes letters. `Tally::captured` counts enemies the player restrains (likely), and `blastKills` those the player's own grenades and rounds kill where they go off (as kills too, ours; strikes are not counted). Nothing shows any of it yet.
