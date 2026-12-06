# BONE entries: animation clips

Both discs. Evidence: `tools/re/check_animations.py` on all 4 entries of each (466 clips; 8,343 tracks in FTB2, 8,440 in
FTB1), no exceptions; live,
`tools/harness/watch_animation.py` on two frames of one mission, `tools/harness/watch_walk.py`, 39 of 39 claims, and
`tools/harness/watch_changes.py`, 35 of 35. Little-endian.

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | Begin and end of a list of unknown things | unknown |
| 10, 14 | Begin and end of the clips, 60 bytes each | confirmed |
| 20, 24 | Begin and end of the blends, 40 bytes each. The clips of blends follow 10 bytes after the end | confirmed |

A clip:

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | Begin and end of its tracks, 16 bytes each | confirmed |
| 1C | Of an empty clip: offset of its blend. Else 0 | confirmed |
| 20 | Byte: number of frames | confirmed |
| 22 | Byte: number of tracks | confirmed |
| 24 | Hash of its name, different in all clips of an entry | confirmed, see [animsets.md](animsets.md) |
| 2C | Length in seconds | confirmed |
| 30 | 100 times the length by 34, where that is not 0 (checked for clips of blends) | confirmed, not used |
| 34 | How far one turn of it carries a character, 0 if it stays in place | confirmed, live, for clips of blends |
| 3C | How long changing to it takes, in seconds | confirmed, live, for the clips seen |
| 58 | Bit 20: it repeats. Set in all 98 clips of blends and in 78 others, by their names nearly all stances | confirmed, live, for the clips seen |
| 58 | Low 10 bits: the number that animation sets call it by | confirmed, see [animsets.md](animsets.md) |
| others | Unknown | unknown |

Of the 368 in the list 72 are empty: no frames, no tracks and no length. Each has a blend. 98 more clips are only part of blends; a
clip of a blend has the number of the first blend it is in.

A blend:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | D1D1D1D1; in memory, the address of the clip it belongs to | confirmed; address one-off |
| 04 | Number of its clips, 1 to 3 | confirmed |
| 08, 0C | Lowest and highest speed. The lowest is the first clip's, or above it in 3 of 72 | confirmed |
| 10 | 12 bytes for each clip: its offset, and its lowest and highest speed | confirmed |

Speeds go up; a clip's range overlaps the next one's, or touches it in 3 blends, and never the one after (confirmed).

A track:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Hash of a node of the skeleton | confirmed |
| 04 | Start of its positions, three signed 16-bit values each, in 256ths of a unit | likely |
| 08 | Start of its rotations, four signed 16-bit values each: x, y, z, w, of length 32767 | confirmed |
| 0C | Number of position values (low half) and rotation values (high half): of one key, or of one for each frame | confirmed |

253 of the 296 clips with tracks also have one with the hash 6933A7E6, which is no bone: where the weapon is ([characters.md](characters.md)).

## How it is played

Live, 5 of 7 characters were in the pose of a stored clip: half of their bones or more within 0.0002 in every element
of the rotation, between frames too (confirmed). The order x, y, z, w was right; the only other order tried was off by 0.5 and more. The other two were in
no clip's pose, perhaps between two. Single bones can be off in others: the game turns some itself (likely).

One-off, with one clip over 2.8 seconds: the frame is the time times the number of frames divided by the length, the last
frame leads back to the first, and between frames the rotations are mixed evenly and made to have length 1 again
(likely). That is of clips that repeat.

One-off, two characters in that clip: the first bone's position is its track's, within 0.001 units, as if the root were at zero. The other bones
keep the position of the rest pose, not their track's (0.0003 against 0.0035). The root's track has positions that
change; they are left out of the pose and probably move the character (likely).

## Blends: how walking is played

Watched on the player, walking forward, back and sideways at 4 to 64 units a second in three stances, 36 walks, 11 of them with two
clips at once (confirmed, in one mission):

- The speed picks the clips. In the part of two ranges that overlaps, both are played: with speed s, the second one's
  lowest speed a and the first one's highest b, the second's weight is (s - a) / (b - a), and the first's is the rest.
- Both are at the same place in their turn. That place advances by speed / distance (34) turns a second, for two clips the mean by their
  weights. All 36 rates were within 0.2%. Time of a frame as in [gameplay-player.md](gameplay-player.md).
- Crawling back plays the clip of crawling forward backwards. How the game knows is unknown.
- The pose drawn is the rotations of both mixed by weight, bone by bone: half of the bones within 0.0012 in three walks. Either clip alone
  or the weights exchanged are off by 0.026 and more.

The player's object has the clips being mixed from 1058 on, in steps of 24 (hex): the address of a clip, its weight at 4 and its place in its turn
at C (confirmed by the script's use). Standing still, one clip in its own length.

The ends of the ranges of walking forward and back are the player's top speeds, 65 and 37 (one-off), which were measured
on their own.

The speed that picks and weighs the clips is the one aimed at; the one that turns them is the actual one, the length of the
velocity, and no more than the blend's highest (all in `watch_changes.py`).

Not watched: other characters, swimming and the other blends whose clips stay in place (18 clips).

## How one animation changes to another

Watched on the player in one mission: 42 changes of starting, stopping, turning round, going sideways, changing speed and
stance. The rule below was followed from the clips the game chose, the speeds and the times of the frames, and compared with
the game in every frame: 2,145 places in the turn within 0.0005 and 862 shares of the new pose within 0.001 (confirmed, both
of the player only).

- At a change the pose that is shown is kept, and faded from. The new animation's pose moves on meanwhile. With the share x of the time that
  is over, the frame of the change included, a fade into a clip is 2 x^2 up to the middle and 1 - 2 (1 - x)^2 after it, and into a blend x.
  Rotations are mixed and made to have length 1, the first bone's position is mixed.
- Into a clip it takes the clip's time (3C). Into a blend 0.15 seconds; 0.3 if the player goes backwards before or after;
  0.17 prone. Those three were not found in the files, so others may have other ones.
- While a blend is played and the velocity is 10 or more off the one aimed at, on the axis where it is most, the fade is taken up again in every
  frame: from the pose shown, with 0.15 seconds. Not in the frame of the change. In all but 4 frames, too close to tell.
- Between two animations that repeat the place in the turn is kept. Else it starts at 0.
- A clip that does not repeat shows its first frame in the frame of the change, goes n / (n - 1) / length turns a second, n its
  frames, and stays at its last frame, (n - 1) / n. The game then picks the next one.
- Getting up from prone plays a clip from its last frame to its first. How the game knows is unknown.
- When the velocity goes through zero, the standing clip can be played for one frame. The blend after it fades as if it had gone on.
- Standing still is clip 4 when a mission begins, and 5 after a walk or getting up from prone, for as long as it was watched (5 s).
  While the weapon is up after a shot, for 5.5 s, the still clip is 7 standing, 221 crouching and 82 lying; then 5, 9 and 81
  (one-off each, `.harness/clay/still.py` and `still2.py`, scratch, from the saved states standing and lying in the first mission).
  The engine does the same. In clip 7 the hips are at 10.7, not 11.3, and the eye of the camera comes down as much, from 19.66 to
  19.06, and back with 5 (one-off, `.harness/clay/eye7.py`): the camera follows the hips there. The engine keeps the eye where it
  is, so the player is drawn some 12 pixels lower than in the game while the weapon is up ([gameplay-camera.md](gameplay-camera.md)).

Not explained: from going back to going sideways, the fade stopped being taken up again as if 62.15 were aimed at; the player ended at 64.37.

The player's object has the addresses of its 20 bones from 1140 on, in the order of the skeleton. A bone: its position at 0, the
one it fades from at 10, its rotation at 20 and the one it fades from at 30 (confirmed by the script's use).

Not watched: when the game changes, for other characters and other actions, and what the fields 40 to 54 say.

## A launcher in the hands

| Finding | Confidence |
|---|---|
| With an AT-4 in the hands the game played clip 175 as soon as it was chosen, and 176 after the stance button was pressed; going with it is not one of the clips (a blend) | one-off, the first mission, a state of ours with an AT-4 bought |
| Both are in `AUX_GZAN.ZDB` with the rifle's clips. 175 is one frame (2 s); 176 has 26 frames (2.6 s) in which the bone 7EE3A92F, at 5.5 over the root in the standing clips, comes down to 1.7: a going down, not a stillness. The root bone 89ED856D is at x 2.14, z -5.05 in both, where the rifle's standing clip 8 has -0.46 and 7.68 | static, read by the engine's parser |
| 175 is crouching with it and 176 going down to lie with it: the bone 7EE3A92F is at 5.5 in 175 as in the rifle's crouching clips 8 and 9 (5.6, 5.1), where standing (4) has 11.3; in 176 it comes down to 1.7, pitched some 86 degrees, as lying. In the game, after the stance button, the drawn pieces of the player came down by 3 to 6 and one went 6 farther out, as lying does. The player was crouching when it was chosen | static for the bones; the drawn pieces one-off |
| The root's position in these clips (x 2.14, z -5.05, against -0.46 and 7.68 in the rifle's) does not move the drawn body in the game: its pieces moved by less than 1 between the rifle and the launcher, but for one of the arms. The engine takes no position of the root from clips | one-off, the draws of one frame each |
| Played standing, 176 put the player down and out of the picture in the engine, as lying does when the camera is for standing; crouching and lying it is as the game's | pictures |
| The game draws people's bodies skinned: each draw has up to eight bone matrices (GE commands 2A and 2B) besides its view; the weapons in the hands and on the back, and their attachments, are drawn without weights, each with a view of its own | one-off, the draws of two frames in the first mission (rifle, then AT-4 in the hands) |
| The vertex buffers of those draws are the same for all who look alike, so which draw is whose is not told by its address; the player's are the nearest to the camera, within 30 units in view space | one-off, same two frames |
| A weapon's attachments are drawn with the weapon's own rotation and keep their offsets in it when the weapon goes to the back; so no rigid draw is the hand, and the hand is one of the body's bone matrices, which are relative to the bind pose; which slot of which draw is the hand was not found | one-off, same two frames; `guess` for the bind pose |
| In the game the AT-4 lies on the right shoulder, level and pointing ahead, crouching; where the rifle is meanwhile, and the launcher while the rifle is in the hands, was not looked at. The engine puts its model on the hand as other weapons are, where it points up | pictures |

## Beside someone armed

Eighth mission, three people, the list of the clips (200 of an object) and the places every 0.03 s after Square; script not kept (one-off).

| Finding | Confidence |
|---|---|
| A stab: the player plays 222 and the other 266, 3.5 s each, from 0.2 to 0.3 s after the press on, when the two are put within 0.3 of each other, the player turned to them | one-off, 2 of 2 |
| A blow: the player plays 223, 1.8 s, for about 1.7 s | one-off, 6 of 6 |
| The one struck goes through the air at once, with 125, for 0.4 to 0.8 s and 28 to 53 away, at first as fast as by a blast ([weapons.md](weapons.md)), most of them turning meanwhile; then 126, and 127 to get up, with the stance 16 | one-off, 6 of 6, 4 of them repeats |
| One struck from behind, by the teammate, goes the way they face: 122, 123 and 124 in place of 125, 126 and 127, and does not turn | one-off, 3 of 3 of one enemy; from before 125, 1 of 1 |
| Enemies with whom the player is within reach play 223 too, time and again (tasks of kind 13) | one-off |

In the engine so: the player is put where the one stabbed is and faces as they do, when it takes effect; a blow takes effect at once, and the one struck flies, lies for 0.36 s and gets up for 1.8, backwards turning 2 a second (ours) in the air, or ahead. The player can do nothing else for 3.4 and 1.7 s. Each of these clips goes on from the last. How enemies strike is in [gameplay-ai.md](gameplay-ai.md).

## Fireteam Bravo 1's clips

Static: every clip of the four BONE entries of both discs, matched by the hash of the name at 24:
`tools/re/check_animations.py FTB2_DIRECTORY FTB1_DIRECTORY`. Numbers count within an entry. The people's clips are
in `AUX_GZAN.ZDB`'s first entry on both discs.

| Finding | Confidence |
|---|---|
| FTB1's people's entry has 246 clips and FTB2's 239; 230 names are in both. FTB2's own there are 2, 141, 208, 209, 210, 323, 324, 409 and 410; FTB1 has 16 of its own. The third entry has 8 of FTB2's own and 1 of FTB1's; the other two are alike | confirmed, checker |
| In each entry, the names both discs have come in the same order; FTB1's number of a name is FTB2's less 0 to 14 (1, 2, 5, 6, 9 or 14 in all but one) | confirmed, checker |
| So FTB2's numbers name other clips on FTB1: FTB2's standing still 5 is FTB1's 4, walking 12 is 11, crouching still 9 is 8, the blow 223 is 218, the stab 222 is 217, the one stabbed 266 is 261, the falls 367 to 399 are 353 to 385 | confirmed, checker |
| Every name the engine plays (`kClipNames`, `src/sim/clips.h`) has one number on each disc, but FTB1 has no clip of the name of FTB2's 323 (getting up, helped) or 410 (helping a teammate up) | confirmed, checker |
| FTB1 has nothing to play there, as it has no helping up: its teammate whose health comes to 0 is killed, and the mission fails at once ("MISSION FAILED", the teammate's name and "killed"). Seen twice in CHILE_VILLAGE, shot by the player and by an enemy; the teammate never lay down to be helped. Its texts have no word for it, where FTB2's have | likely: PPSSPP, two runs |
| A clip of the same name is the same motion: same frames and length in nearly all; of those the engine plays, 371 (13 frames against 11) and 266 (30 frames, 3.0 s against 27, 3.5 s) differ | likely: names match, tracks not compared |

The engine knows clips by name (`sim::Clip`): the simulation keeps them so in its state, and what shows them asks the
disc for their numbers (`apps::clipNumbers`), as do the falls the simulation is given (`apps::falls`). A clip the disc
lacks has the number 0, which plays nothing new, and the simulation is given no fall of it. FTB1 needs neither
clip of helping up: its rules kill a teammate at health 0 and lose the mission at once (`sim::Rules::mateWaits` 0, where FTB2's
teammate waits 19 s to be helped up), and help is not offered for them (`story_test`, `action_test`).
In `socom_play` (CHILE_VILLAGE, the player shooting LONESTAR from 20 away, `SOCOM_TRACE`, one run) the mission failed in the
step the teammate's health came to 0 and was lost 7.6 s later, and nothing was offered beside them.

How it was watched: in CHILE_VILLAGE FTB1 keeps its people as a list of pointers, the player first and the teammate
second, each with its place at 18 as FTB2's, and its health as a float from 1 at 9C0, worked out from the parts' at 978 to
9B4 when it is hit (a write to 9C0 alone moves the HUD's bar of them, and 0 there does not kill). Likely, one mission.

FTB1's crouched-still eye settles at one of three heights by how long the walk before it was
([gameplay-camera.md](gameplay-camera.md)). FTB1 keeps no live clip slots where FTB2 has them: over all of RAM, no word
that points at a clip changed between stops of different heights, and no halfword below 1024 told the three apart
(one-off, six stops). Which clip it is, is not found.

