# ANMS entries: which clip an action plays

FTB2 (UCUS-98645) has one, in the file that the first BONE entry is in. Evidence: `tools/re/check_animsets.py` on it and on all BONE
entries, no exceptions; live, `tools/harness/watch_animsets.py` on two states of one mission. Little-endian; offsets
are from the entry's start.

## Header and tables

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | Begin and end of a list of 14 kinds of character, 16 bytes each, first a hash | list confirmed, meaning likely |
| 18 | Table of uses: where, number of buckets, number of nodes | confirmed |
| 2C | Another table of 9 nodes | unknown |
| 40 | Table of actions | confirmed |
| 54 | Table of styles | confirmed |
| 74, 78, 7C | Three lists, 240 (hex) bytes apart: perhaps numbers of actions | guess |

A table is its buckets, 12 bytes each, then its nodes, 16 bytes each: two links, a key and a value. All keys of a table differ (confirmed).

| Table | Key | Value |
|---|---|---|
| Uses (2,213) | Kind in the low half, number of an action in the high half | Offset of a record |
| Actions (317) | Hash of a name | Number of the action, 1 and up, with gaps |
| Styles (39) | Hash of a name | Number of the style, from 0 without gaps |

56 actions have the same hash as a clip. That the keys of kinds mean kinds of character is likely.

## Kinds of character

A character's kind is the one name of its vector at 2EC (FTB2's records) or 280 (FTB1's) ([characters.md](characters.md),
[missions-ftb1.md](missions-ftb1.md)): on FTB2, 1,462 of 5,881 characters name one of the 14 kinds and the other 4,419 the hash of `test`,
which stands for nothing there as in their lists of weapons (confirmed, static: every CHAR entry, `check_animsets.py`); on FTB1, 208 of 252
name a kind and 44 another name (static, one count). By hash, kind 1 is `SOLDIER`, 2 `SEAL` and 3 `GUARD`; 4 is FD7044E7, whose
people are civilians ([people.md](people.md), side C4000000 and D4000000).

What a kind plays for the same action differs, on both discs (static, the uses of all kinds, one count):

| Action, as the SEAL kind plays it (FTB2's numbers; FTB1's) | GUARD | Kind 4, civilians |
|---|---|---|
| Standing still, 4 or 5; 3 | 1 | 315; 306 |
| Walking ahead, back, right, left: 12, 44, 42, 40; 11, 43, 41, 39 | 11, 44, 42, 40; 10, 43, 41, 39 | 309, 312, 310, 311; 300, 303, 301, 302 |
| From standing, 73; 72 | 72; 71 | 319; 310 |
| Lying still, 81; 80 | 81; 80 | 320; 311 |
| Still with the weapon up 7, crouched walking 34 and the other crouched ways, lying ways 83 to 85 | the same | none |
| Falls 367, 368, 370, 374; getting up helped 323 | the same | the same |

Watched in VILLAGE_SP1 (FTB2, a state at the houses; the clip a character plays is the one its word 200 points at, as in
`watch_combat_falls.py`): three civilians of tasks (side D4000000), put beside the player, played 319 or 316 and then 315, standing
still with their arms down, for 4 s; six shots of the player's beside them changed nothing, so none cowered. All civilians far off,
asleep, played 320 (one-off, 3 near and 7 far). That they walk by 309 to 312 was not watched, nor FTB1's.

320 is also civilians' clip for action 8076f318, for which SEAL and GUARD play 8 or 9, crouching still (static). Everyone asleep
who has not been awake yet crouches so: in four states near the start of missions (`.harness` states of other watchers),
all 120 asleep enemies and friends that were not mid-way played 8, five more GUARD's 72 (getting down), and all 16 asleep civilians 320
(likely: live, by the word at 200, a scratch run not kept). Woken, civilians rose by 319, their clip of getting down played back, or 316, then stood by 315. Watched again
(VILLAGE_SP1, a state at the houses, the player put 30 from one asleep civilian and the clips read every 50 ms for 4 s, two
runs): those woken got up by their kind's clip of getting down played backwards, its time going down from the end at speed
-1 (the words at 0C and 18 of the entry at 200), in 0.55 to 0.65 s, then stood: civilians 319 then 315 (3 of 3), GUARD 72 then
220 and 7 with the weapon up (1). 316, action 43b9fe3c (SEAL's 6), was played once, by a civilian 485 away whom no one was
near, and why is not known (likely for the clip played backwards, one-off for 316). Asleep again later,
some kept 315 and 316, and some enemies 7, standing with the weapon up: who has been awake keeps what they last played (likely,
two states of VILLAGE_SP1).

FTB1 differs: in CHILE_VILLAGE most of those asleep stood (by 66, civilians 306) and five crouched by 7. Which ones comes from
when the mission's script puts their team to sleep, set against how often their AI is updated, which is by their distance from the
camera; not from any field of theirs (open-items O52):

| Finding | Confidence |
|---|---|
| Every enemy is built in a starting state of its AI (the word at +628 of its AI object, the enemy's object +88, is 2) doing action 27, whose clip crouches. The enemy object's +274 bit 0 is the crouch of the clip it plays: set while one that crouches plays, clear otherwise | confirmed: from a state at the restart of CHILE_VILLAGE (`.harness/ft/o52confirm.py`, the AI objects' places from the reader), all 30 crouch with action 27 until about 1.05 s |
| The AI's second update moves state 2 to state 1, which stands still with action 22 (clip 66). Updates stop, enemy after enemy in groups in the order they were built, between 1.045 and 1.150 s after the restart, when everyone is asleep. An enemy whose updates stop before its second one keeps state 2 and action 27, and crouches. In CHILE_VILLAGE those are the 1st to 3rd (stopped at 1.046 s) and the 6th and 7th (stopped at 1.070 s, whose second update came only then) | confirmed: 29 of the 30 as predicted; the 30th, still in state 2, does action 26 and stands, so the stance is the action's. The groups and their times are the reader's (code, likely) and were seen in one run |
| What stops the updates is the mission's team command `ai::COMM` (FTB1's 73, shared 7C, by the CRC-32 of its name): 16 bytes, its number, 0, a team (0 to 31), an operation. 24 makes dormant everyone whose team word (+D8 of the character, which TEAM sets) has that team's bit, 23 makes them active again; 25 and 26 are the same pair against a second word of the character's record. One such command runs per frame. CHILE_VILLAGE's opening script has eight back to back, teams 6 to 11, 13 and 14, all 24, and holds a 23 for each of those teams, not seen run | likely: the reader, from the code; each of the eight seen run, one per frame from 1.021 to 1.142 s, in that order (breakpoint, one run from the restart state); the record is the same on the disc |
| An AI is not updated every frame. After each update it counts how many of 1000, 1600 and 2000 its distance from the camera reaches (in three dimensions, times a factor of the camera's, 1 here), and skips that many frames: every frame nearer than 1000, every 2nd to 1600, every 3rd to 2000, every 4th beyond. With no camera, or for a body that must always be updated (not decoded; likely the player and the teammates), it skips none | likely: the reader, from the code; at 1.04 s after the restart the count it predicts from the distances (549 to 2009) is the live one for all 30 enemies (13 with 0, 10 with 1, 6 with 2, 1 with 3) |
| So, with frame 0 the one in which everyone is first updated and the first sleep command runs, and the j-th command of the run in frame j, its team is dormant from frame j+1, and a member's second update comes in frame (skip + 1). It keeps the crouching start when j is at most its skip: in CHILE_VILLAGE the three of team command 0 (skip 1) and two of command 1 (skip 2), where the others of command 1 skip none and those of commands 2 to 7 skip less than their j | likely: exactly the five seen crouching; the one doing action 26 is outside the rule |
| Waking does not restart them: after a shot heard by all 32 (radius written to 3000), over 4 s the five keep action 27 and the bit, the others action 22 | confirmed, `qa-ftb1-m1`, `.harness/ft/o52wake2.py` (one run); when a woken enemy is updated again was not watched |

In the engine the crowd shows who has not been awake yet, as far as it has seen, crouching, by their kind's clip of crouching still, and
once awake as the simulation has them (`apps::poseShown`). In FTB1 who has been awake means who has had their second update
(`sim::noteAwake`): the team commands (`Waking::teams`) run one a frame from the first, whose tick is kept, and someone counts as
updated again as many frames after it as `Rules::skipsFrom` (1000, 1600, 2000) their distance reaches, from the player, where the
game's is from the camera. CHILE_VILLAGE from its start in `socom_play` has exactly the five above crouch and the others stand.
Not done: the skips between later updates, which make far AIs act less often.

Standing still is not the same action in both games. FTB1's guards standing still, awake or asleep, play 66, GUARD's clip of action
43b9fe3c, where its civilians play 306, of 64b918b6 (CHILE_VILLAGE, every 100 ms for 20 s, one run). In FTB2 the one guard seen
standing still played 1, of 64b918b6, and 67 (43b9fe3c) only came between steps of two who were walking (five states, 6 s each;
likely, one guard). The engine gives a kind its own action standing still where the game's rules list one (`sim::Rules::stills`,
read by `apps::ofKind`): FTB1's GUARD 43b9fe3c, nothing in FTB2. Not watched: FTB1's teammate and SEALs standing still. Whether they have been is kept in the saved state (`sim::Person::woke`, set by
`sim::noteAwake` after each step), so a save loaded mid-mission shows them as before. Between standing and crouching the crowd plays the kind's clip of getting down (`sim::Clip::FromStanding`), backwards getting up
(`apps::PoseChange::intoStance`); a disc without it blends in 0.65 s. In VILLAGE_SP1 a civilian beside the player rose so in about
0.5 s and then stood (`socom_play --picture`, one-off).

In the engine the clips are named by the SEAL kind's ([animations.md](animations.md)), and `apps::ofKind` gives each other kind,
by the character's name at 2EC or 280, what it plays for the same action: for a clip, the first action, by number, that the kind
whose clips the names are plays it for (in its record or among its styles), and this kind's clip for that action. Where it has none,
the named clip. Every character is shown so, the player too, whose kind is SEAL, and the crowd's falls, flinches and clips of the
restrained and surrendered by the numbers of each one's kind. In VILLAGE_SP1 (FTB2) the civilians stood with their arms down where
they had held empty hands up as with a rifle, and so did CHILE_VILLAGE's (FTB1) (`socom_play --picture`, one-off each).

## Records

From 170, 16 bytes; 419 are used.

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Offset of its styles, or 0 | confirmed |
| 04 | 16 bits: number of a clip | confirmed |
| 06 | 16 bits: FFFF; the game writes the clip's place in its BONE entry here | confirmed, live |
| 08 | 16 bits: number of an action; 18 uses are of another action than their record's | confirmed |
| 0C | Low 7 bits: number of styles, 1 if there are none. Bit 7 is unknown | confirmed |
| 0D | FF; the game writes the file here | confirmed, live |
| others | Unknown, or left over | unknown |

The styles of a record: for each, a byte with the style's number, a byte FF (the file, as at 0D), a byte with the number of clips
and an unused byte; then for each clip 16 bits of number, FFFF (the place, as at 06) and its weight. The weights of
a style add up to 1 (confirmed). All 36 records with styles have style 0 first, and their own clip is one of its clips (confirmed).

How FTB2 picks a clip each time an action starts one (`formats::AnimationSet::choices` and `formats::pick`):

| Finding | Confidence |
|---|---|
| It takes the character's style among the record's, by number, in order. It draws r from its random stream: seed = seed × 214013 + 2531011 (32 bits), r = ((seed >> 16) & 7FFF) × 3.05213e-5, so 0 ≤ r < 1. It takes the first clip whose running sum of weights is at least r, and the last clip if none is | confirmed: the reader, from the code; at a breakpoint 81 of 81 predicted picks were the game's, with styles of up to 8 clips and a style that is not listed |
| A style that is not listed gets style 0, and a record without style 0 or without styles its own clip at 04 | likely: from the code |
| It draws anew at every start of a clip and keeps nothing. Which events start one was not read | likely: from the code |
| The seed is one the whole game shares (AI, effects and more, about 260 places), so its picks follow the order of every draw in a frame. A stream of the engine's own gives the same odds, not the same picks | likely: from the code |
| Bit 7 of 0C is masked off by every reader of it | likely: from the code; what it means is unknown |

FTB1 picks the same way, and only its draw differs: its C library's generator, state = state × 1103515245 + 12345 (32 bits),
r = (state & 7FFFFFFF) / 2^31, from a state the whole game shares (confirmed: the reader, from the code; at a breakpoint in
CHILE_VILLAGE 40 of 40 predicted picks were the game's, styles 0 and 2 of a record with 11 and records of two clips). Its
fallbacks and binding of files are the same code as FTB2's (likely: from the code).

Which style a character has, and when a clip is drawn (FTB2):

| Finding | Confidence |
|---|---|
| A character's style is a signed 16-bit number at +604 of the character, not read from its record on disc. It changes only to a style of 0 or more that differs from the one it has, and a change starts the playing clip anew | likely: the reader, from the code |
| What sets it, by the hash of a style's name: the script command `ai::SETANIMSET` (95), a change of stance (one style for each of five), being in water deeper than about 10.5, and an AI task. Two other places set it back to 0. Command 96 (`ai::SETANIMSTATE`) was not read | likely: from the code |
| A clip is drawn when an action starts or the style changes, not each time it loops: in 4 s of walking (state `mission-stand`) the starts came 2 to 4 times a record, at uneven times. The same pick is also asked 2 to 4 times a frame for each record, and every one of those steps the shared generator, as does the teammate stepping aside when stuck, so the game's draws cannot be matched one for one | likely: from the code, timing one run |

The engine has the pick and the fallbacks, but no character plays by style yet: each plays its record's own clip (open-items O16).

## Clip numbers

A clip's number is the low 10 bits of its word at 58 (see [animations.md](animations.md)). Every clip has another number, except for one
that is in two files (confirmed). In memory the game had filled in 565 clips, and all 565 were the clip with the number
beside it, in both states (confirmed, live). 99 were not filled in; 26 of those have a number that no clip has.
Of the 375 numbers used, 351 are of clips on the disc, and 16 clips are used by no record.

When a file of clips is bound, the game goes through its clips in order and writes the file's slot and the clip's place into every
record and style clip with that number (the bytes at 0D and 06, and those of a style). So the file bound last wins; a full binding
goes through slots 0 to 7, so the higher slot wins; and in one file the later clip. Unbinding a file clears what points at it, and
playing a clip searches nothing (likely: the reader, from the code, not run). In ten FTB2 states, of five missions and more, and three FTB1
states of CHILE_VILLAGE, two files were bound: the general one (`AUX_GZAN.ZDB`) in slot 0, the single player one (`AUX_SZAN.ZDB`)
in slot 1, and neither the multiplayer one (`AUX_MZAN.ZDB`) nor `AUX_VZAN.ZDB`, whose records stay unfilled. The one number in two
files, of FTB2's multiplayer and single player files, had the single player one's clip (confirmed, a scratch watch of the places the
game filled in, as `tools/harness/watch_animsets.py` reads them). FTB1 has no number in two files. The engine reads those two files
in that order (`formats::boundClipFiles`) and takes the last clip with a number (`formats::clipOf`). Every clip it names is in one
of them.

Found by stopping at the write to one record's place while the game started.

## Names

The hashes of clips, actions and styles are CRC-32 of plain lower-case names (confirmed, by the counts below). The names are not on
the disc as such: one clip's, and some of the actions' and styles', happen to be words in its other texts.

`tools/re/name_clips.py` puts names together from ordinary words and words of the disc's text entries, and
searches for random hashes at the same time to count chance matches. It names 282 of 654 distinct hashes: 140 of
367 clips, 136 of 317 actions, 17 of 39 styles. At most 7 of them are expected to be chance. Each name by itself is `likely`; a name from the passes with three words is the least sure.

The links above check it in a way that the hashes do not enter: of the 127 clips that have a name and are used for an action
that has one, 105 share a word with it. With the actions shuffled, 7 do. The others are mostly synonyms.

A clip's name is who, perhaps how, and what, with underscores between. Names are the game's text, so they are kept out of this
repository: the tool writes them to a file that the viewer takes with `--names`.

## In the engine

`formats/animset` reads an entry, and `assets` finds the clip of a number. `disc_animsets` prints what all kinds play for all
actions in all styles: 133,766 lines, the same from ISO and CSO and the same as the checker's reading (one-off). FTB1's
entry is read without an error too; whether it is read rightly was not checked.

Of the 351 numbers used that are of clips, 61 are of empty ones, for example those of
walking forward. Those are played by speed, see [animations.md](animations.md).
