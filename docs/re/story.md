# How a mission runs: which scripts start, and what objectives set off

FTB2 (UCUS-98645). Evidence: static, `tools/re/check_story.py` on all ZANM and MSNd entries; live, `tools/harness/compare_story.py`, 26 of 26 claims on
four missions: it compares where every block of every script is with the engine's after the same time. The commands are in
[gameplay-script.md](gameplay-script.md), objectives and tasks in [gameplay-missions.md](gameplay-missions.md). Little-endian, offsets in bytes.

## Scripts

Those that run in a mission are the mission's own (`SP.ZDB`), the level's (`ISLAND_*`) and those of the directory's file with the UNIV entry (confirmed: all
that ran were theirs, besides the scenes of `*_INS`).

| Word | Meaning | Confidence |
|---|---|---|
| 0 of a script | The low byte is the number of the symbol that is its name | confirmed: in range for 12,963; live the game had that hash at 18 |
| 4 | The low half byte. 1: it starts with the mission. 2: when it is called. 3 is unknown (328) | confirmed for 1: 58 of 58 had started; of the others over 90 % had not |
| 4 of a block | 104: waits for CALL_SEQUENCE. 102: starts with its script; 2, in 28, is taken for the same | confirmed for 102: 148 of 148. 104: 6 of 9 in scripts that had started had not, and the 3 that had are called (one-off) |

**What runs at all.** A script with 2 in word 4 runs only when a script that runs reaches it: by CALL_ANIMATION (32), or by CINEMA (73), which
shows it as a scene. Of a script so reached the blocks with 102 run; one with 104 runs when a block of its script calls it by name with
CALL_SEQUENCE, and the last of them when the scene it is ends (as the engine has it, [scenes.md](scenes.md)). The first mission's insertion goes so: a
script of the mission that starts by itself calls the insertion's first script, whose CINEMA shows the second; the player is placed in that one's
block of 104. A script added to the end of the entry that nothing calls did not run in the game: its state stayed at 1 while all six of the disc's had
started (`.harness/gp/grow1.py`, not kept: a copy of the ISO with the entry compiled by `socom_mission`, booted, the scripts' first words read in memory).
Called with CALL_ANIMATION from where the place was, a copy of the second script, whose place is in a block of 104, did not place the player either
(the action-table session's runs, both with the player at -354.1, -21.2, -134.4). Confirmed for the uncalled script, one-off for the called copy; the
rule for scenes and CALL_SEQUENCE is read from the engine's runner and these runs, likely.

**A call goes by the caller's links.** Each script has a table of links: its count is the byte at 3F of its record, the table at the offset in
word 58, and each link is 12 bytes, the first the number of one of the script's own symbols, the second a kind (0 in 7,895 of the disc's 8,047
links), the rest zero in all but 442. A CALL_ANIMATION finds what it starts among the caller's links by that symbol; a link is resolved once, by
the name's hash, among the scripts the game has loaded. A symbol without a link can be given one while the game runs only if bit 100000 of the
caller's word 4 is clear, and the game sets that bit as it loads: so a call to a script that the caller has no link for does nothing. On the disc
9,115 of 9,247 CALL_ANIMATION commands have a link of kind 0 for their symbol; 764 links are of symbols that a STOP_ANIMATION of the same script
names, likely for it; what the other kinds and the 132 calls without a link are is not known. A script's table cannot grow: with the second script's count raised from 1 to
2 and the added script's link second ([3, 9]), the call did nothing in the game, while the same entry with the count left at 1 and the one link
changed to the added script ([9]) began the player where it placed them (the engine session's boots of copies of the ISO, one each, with the
entry otherwise the same byte for byte). Likely the game reads only as many links as the disc had there, or makes the running copy of a script
by the disc's sizes; so a call that a source adds can only take the link of one that it drops. CINEMA needs none: the first insertion script shows the
second with no link at all.

Evidence: read in the game's code, then three boots of copies of the ISO with the first mission's insertion entry compiled by `socom_mission`
(`.harness/gp/grow4.py` to `grow6.py`, not kept). A script added to the end of the entry and called by the second script, at its start or where its
place was, stayed at state 1 both times; the entry's list of scripts in memory had it all the same (seven, as the header's words at 40 and 44 say).
With the second script's one link changed from its symbol 3 (the disc's script that it calls) to 9 (the added one), the added one ran to its end and
the player began 40 to the side, and the disc's script, now without a link, did not start. Confirmed for CALL_ANIMATION; the rest read. The engine
does not keep links: it finds a called script by its name, which gives the same on the disc (where every call that matters has its link) and runs an
added script whose caller has no link for it, where the game does not.

In memory, the high byte of a script's word 0 is 1 before it starts, 4 while it runs and 5 when it has ended, and word 8 the seconds since it
began. Of a block's word 4 the second byte is 4 while it runs and 5 when it has ended, and word 8 is the address of the command it is at (confirmed by the comparison).

- `END_WHILE` goes back to its `WHILE` and rests there until the next frame (confirmed: blocks were seen at it).
- `LOOP` (10) with 1 and FFFFFFFF begins its block anew, for ever (likely: scripts that end with it still ran after more than 43 s).
- 7E prints a text and nothing else (likely: its operands are text).
- A call of a script that runs does nothing, whether its flag is 0 or 200, and with 200 the caller does not wait (confirmed, `tools/harness/watch_story_calls.py`, 5 of 5; that it
  goes on at once was reported, within 6 ms). Stopped and called again it starts anew (confirmed). That a block that runs is not called again either is a guess.
- `INSTATE` other than 16 and 6 is not in the engine; the disc uses no other in the 14 missions.

**The variable a script is for.** A `VALVE` with 3 in the second byte of its kind means a variable that the script does not name: symbol 0 in all 1,494 uses (confirmed).
It is the one of the task or objective that the script was started for (likely): scripts of tasks set it to 1 at their end, and those that are called when a task is done ask whether it is 1 or 2.

## Objectives and tasks

| Offset | Meaning | Confidence |
|---|---|---|
| 44 of an objective | Bit 3: a way out, of one task that is a region (30 of 30). The mission goes on until it is done | confirmed static; the meaning likely: missions 1 and 3 have one and end there, 2 has none and ends 10 s after the last objective. With its two active ones done and no hostage touched the third was still there after 90 s ([gameplay-missions.md](gameplay-missions.md), one-off) |
| 7C | A script: 354 of 355. Called when the objective is done | confirmed that it is one; the call likely: in mission 2 the second one's makes the third active, as was seen |
| 98 | Bit 1 without bit 5, and nothing listed at 84: active from the start. Bit 2: can be done from the start. If one variable is both, the first decides | confirmed at the starts of 13 missions, 116 of 117 objectives, the other having failed by then (`watch_gameplay_mission_starts.py`; without any of the parts 5 to 23 are otherwise) |
| 84 | Objectives that come first | [gameplay-missions.md](gameplay-missions.md) |
| 74 | Another script, in 273 objectives, none of them of missions 1 to 3 | unknown |
| 6C of a task | A script in 1,817 of 1,881; called when the task is done or has failed | likely |
| 74 | The script of a task of kind 0: 24 of 24; starts with the mission | confirmed static; live 4 of 4 |
| A4 | Its variable: 1 when done | likely: live there was one for every task that was in the run and for no other that names people |

- A task that is not in a run has no variable (confirmed for the people's, in four missions).
- An objective that waits becomes active with the first of its tasks that is done or has failed, of whatever kind but 12 (confirmed for kinds 3, 5, 6, 8 and 11 in missions 2, 3, 8, 9 and 12, each by what came of it; that it is by this rule is likely).
- A place (12) counts only when its objective is active and can be done, and then is enough for its whole set (confirmed in missions 4, 6 and 11).
- CE55F006 counts the healed (confirmed: 0 to 3, one by one, and not with one restrained).
- 17C97491, 3925310E and 94FB1CED are 1 in every mission, though no VALV entry says so (confirmed for four). FFAF352A counts the civilians that are restrained,
  25509E5F the enemies: [gameplay-script.md](gameplay-script.md), *What the program tells scripts*.
- 2FE5852A is 1 in VALV entries and 0 in all four missions: unknown.
- Variables with tag 0A stay for the campaign: those of missions 2 to 4 that the engine lacks are such ones (likely).

## What the engine makes of it

After 28 to 43 s, 155 of 156 blocks are at the same command as the game's, and one script ends early, which depends on variables of the campaign. Two scripts are left out: they name
people who are in only one of the two runs. `disc_story IMAGE course` takes the steps that the harness took in the game in all 14 missions
(`watch_gameplay_mission*.py`; not all of them, and by the commands, not by hand), and after each compares what the objectives are with what they were there: 14 of 14 missions
are as in the game throughout, and end (confirmed as far as the steps go; where the harness did not look, a step does not ask). Three things differ from the runs: people of tasks are
killed, healed and restrained by what those do to them, not by the player; which people and things a run has; and how long things take is only asked as "within so many seconds".
RIVERBED is after someone who surrenders when a script that waits for their health to be under 0.95 says so; the engine does what [gameplay-ai.md](gameplay-ai.md) says of STATE 6, and that they can be restrained then, and do nothing any more, are ours. In VILLAGE_SP1 a bridge is used, whose script is in one of the files `Z*.ZDB` that come with the scenes: they have 9 to 40 scripts in a directory, none of which starts by itself, and the engine has them too, after the others. Without them each of the 14 missions met code that could not be run, with them six do. VILLAGE_SP2 waits for someone to be in the player's view (INVIEW, with the wedge of [gameplay-ai.md](gameplay-ai.md); of a character as viewer the engine takes whether they are alarmed). The course compares how objectives stand, and not who settles them: in the third mission the engine's own judging does the hostages' objective, which the game's script does, and that shows only in what is earned ([ui-missions.md](ui-missions.md)).

Scripts show and hide nodes of the level: their objects of OBJECT_ACTIVE_STATE, by the node's hash. At the same time as above, 15 of 16 such nodes of the four missions are
shown as in the game, or not, 10 of them switched by then (confirmed, the same checker); the other is hidden by a script that asks for a variable of the campaign. With a node goes what is
below it, and what is collided with. What an animation does with itself (F9, FA), with characters and with what scenes bring is not done.

## Wrong turns

- Only scripts with 1 in word 4 were started at first. Four more ran in the game: those of tasks.
- The player's start was taken from whichever script of the insertion placed them, whether it ran or not; a script that nothing calls was so
  taken by the engine and not by the game.
- `END_WHILE` was made to go on at once. A snapshot of the game had 14 blocks standing at their `WHILE`.
- A script that is called while it runs was started a second time by one of the two runners there were, and the call was ignored by the other. Both were guesses.
- Ten seconds without an active objective were taken to end every mission. The third would end before its hostages are found.

## Messages, and how a mission is lost

| Finding | Confidence |
|---|---|
| Command 3C (MESSAGE, 785 in the missions for one player) names a text: its key begins at the operand 10, counted from 0, and ends with 0; CRC-32 of it is the text's hash. All 785 are in the table | confirmed for the table, static, by a listing that was not kept: one-off |
| Operand 0 is where it is shown and operand 4 for how many seconds: [ui-hud.md](ui-hud.md#messages). 0 is 1 in nearly all, and 0 for those that tell what is said; 4 is 5 in nearly all | one-off, as there |
| The second byte of operand 2 is how many numbers go into the text: 2 or 4, in 70, all in one script of every level. Operands 5 on are where the name of each one's variable is, in bytes from the command's own word, after the key and zero ended; `$1v` in the text is the first, and so on | static: in 70 of 70 the places are in the command, by a listing that was not kept, so one-off; such a line with numbers was seen on screen in three missions (9, 12 and 13), and not compared with the variables: one-off. That 1 to 4 bytes of junk follow the names is why the zero ends them |
| A script of every level (9DDAC750) tells that the mission has failed and, by variables, why: hostages (5A4BFBF6, text 6B8A5060), VIPs (FE0DA1DF, text 0555932B), others who are not to be shot, or it does not say. It first waits for the variable 694CB448 to be 0, which is 1 while someone speaks | read |
| A hostage's death in the second mission: 694CB448 is 1 at once, "failed" and the reason 6.5 s later, both lines in one picture; 9DBE0F56 becomes 2 at 12.0, the level leaves memory at 13.5 | one-off |
| The player's, 694CB448 at 1.5 and 9DBE0F56 at 7.5, gone at 8.0. The teammate's: 17C97491 becomes 0 at 17.5, 9DBE0F56 is 2 at 23.5, gone at 25.0 | one-off |
| The wife's in the seventh mission, where she is no objective yet, fails it: the objective's variable is 2, "failed" without a reason within 1.5 s, 9DBE0F56 2 at 6.5, gone at 10.5 | one-off |
| 9DBE0F56 is the result: only one script of a level sets it to 2 (400EF1F4) | read; that it is 2 before the level goes, 4 of 4 one-off |
| Somebody in a house, and a civilian, killed in that mission: it goes on | one-off |

In the engine a primary objective that has failed, active or not, fails the mission 6 s later, when 9DDAC750 starts; a result of 2 ends it in 1.5 s. The 6 s stand for what is said, which the engine does not
have: the wife's death is told that late too. With the people of tasks killed, in a mode that `disc_story` no longer has (one-off): the hostages of two missions, told as in the game; others, only that it failed.
