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
| A word at 08CF5A2C went from 0 to 1 to 2 as two villagers of the second mission were restrained, enemies dead; its neighbours change too. Whether it is what the page calls enemies captured is not known: villagers are not enemies | one-off |

States to go on from (`.harness/states` of the gameplay-re worktree): `pre-res-02.ppst` to `pre-res-15.ppst`, every 2 s from the first mission's extraction on: the loading
screen at 02 and 03, the page from 04 on.

## Not known

How each statistic is counted, and how a grade is made of them. The engine counts none of them yet.
