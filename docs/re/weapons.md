# Weapons: shooting, what is hit and what that does

FTB2 (UCUS-98645). Evidence: static, `tools/re/check_weapons.py` on the WEAP entry of `GLOBAL.ZDB` and all 137 CHAR entries; live,
`tools/harness/watch_combat.py`, on the player's rifle (M16A2) in the second mission, 59 of 59 claims. Other weapons were only read,
not fired. Little-endian, offsets from the start of the entry. Names are the CRC-32 of a text. A frame's time is not fixed
([gameplay-player.md](gameplay-player.md)), so times are to about 20 ms.

## WEAP entry

Weapons and attachments: [characters.md](characters.md).

| Offset | Meaning | Confidence |
|---|---|---|
| 64 | Begin and end of a list of weapons, 53 | confirmed |
| 74 | Begin and end of a list of kinds of ammunition, 39 of 1D8 bytes: name at 190, own offset at 194 | confirmed |

A weapon or attachment record has at 0C and 4C a name, ended by 0 and at most 64 bytes, whose CRC-32 is the text that the armory's "more info" shows as
the title and the description ([ui-missions.md](ui-missions.md)): 67 of 72 have both (static; the others are the empty attachment and four things of the
third list), and the game reads the description by the second while the page is open (one-off, a read watch on that row of the table).

A weapon (offsets in its record) has the offset of its parameters at 19C. They start with their own offset.

| Parameter | Meaning | Confidence |
|---|---|---|
| 04 | Number of its kind of ammunition | confirmed |
| 08, low half | Damage, in thousandths | confirmed: 1250, 2500, 5000 |
| 10 | Rounds that a magazine takes, over 15 bits with the number of magazines | confirmed that they are in range; the meaning for the rifle |
| 14, low bits | How it can fire: 1 single, 4 bursts, 8 automatic. The rifle has 1 and 4 and starts with bursts | confirmed for the rifle; 8 likely, from the teammate's weapon |
| 14, over 15 bits | A multiple of the rounds, often four times | confirmed, its use unknown |
| 18, low half | Milliseconds between shots | confirmed: 74, 200, 400 |
| 28 | Farthest range: nothing is hit beyond | confirmed |
| 2C | Effective range: full damage up to there | confirmed |
| 30 | Range of target lock | confirmed |
| 78, A0, C8 | Cones, for standing, crouching and prone: four bytes, the second the base, the third the most, the fourth how much it closes in a second | confirmed for crouching; the base also for prone; that standing is the first from the order |
| 7C and so on, upper half | Kick of a shot, in thousandths | confirmed for crouching |
| record 1D8 | Seconds before the cone closes | one-off: 0.2 made 0.4 |

Half and double values of 0C, 1C, 20, 24 and 34, and the rest of 08 to 18, changed neither damage nor the cone nor the time to reload (one-off).

A kind of ammunition has its damage at 1A8, the low half, in thousandths (confirmed: 200, 400, 800). The upper half and the
other words did nothing to the damage (one-off). The top 15 bits of 1A8 (from bit 17) are how far its strike is heard, and the
low half of 1BC how far its shot is: in GLOBAL.ZDB's first twelve kinds the strike 0 to 175 and the shot 75 to 250, the upper half
of 1BC 1000 in all, not known (likely: as FTB1's 20 and 2C, whose shot QA watched wake people to 700, missions-ftb1.md, *Who is
awake*; the strike from the reader, not watched). The engine reads both (`Ammunition::heard`, `struck`).

## A shot

| Finding | Confidence |
|---|---|
| A weapon starts lowered, and is lowered again between 5 and 6 s after its last use. The first press only raises it, however long it is held | confirmed |
| Held, the rifle fires three, then needs a new press. Let go of sooner it stops | confirmed |
| Its round leaves within a frame of the press and hits at once | likely |
| **The cone** is an angle across, in degrees. At rest it is 1.1 times the base | confirmed for 3 bases |
| A shot adds the square of the kick, up to the most | confirmed for 300, 600, 1000, 3000 thousandths |
| Going opens it by 10 a second, less in proportion to the stick; with target lock held 0.6 times that. Up to 1.1 times the most | confirmed for full speed and the limit; the rest one-off |
| Turning does too, from 0.55 of the way of the stick on, in proportion to what is more | one-off, three places of the stick |
| It stays for 0.2 s after that, then closes at the rate of its stance | confirmed |
| A shot with a cone of 0 goes where the reticle is. Others go off by at most **half the cone**, and by the sideways spread nearer to the middle more often, as if the distance from it were even | confirmed for the first and the half: 168 shots each at two cones, at most 0.515 of it to the side; the evenness likely: deviation 0.22 of the cone, where 0.204 is expected |
| The scatter starts near the player's own body, not at the eye: on the ground at 19, 66 and 105 ahead it was 0.26, 1.1 and 1.7 units | one-off |
| The aim does not move with shots | one-off |
| A shot starts at the body, 15.9 over the feet and 3.5 ahead standing (crouched 9.2, prone 4.0 and 4.54 ahead), and goes towards where the reticle's line meets the world, before its scatter: [gameplay-camera.md](gameplay-camera.md). Whether what stands beside the player's weapon stops it | likely; the second unknown |

**Animations** (two short runs, `watch` scripts not kept, so one-off): while one stands still, reloading plays clip 128 crouching and 129 standing, changing weapons 191 crouching, and throwing 157 crouching, by the numbers of
[animations.md](animations.md). Who goes, standing or crouching, has another clip over those of going, in a slot of its own whose weight is 0: 135 to reload, 143 to throw and 170 to change weapons, which move only the bones of the upper body
(one-off for each; how the weight is meant is unknown). Prone, going, throwing is 160 as at rest; at rest a tapped throw is 159 standing and 160 prone (one-off). In the reload all 20 bones of the player were in the pose of the clip (within 0.01 at two times). The clips last 1.9, 1.6, 1.0 and 0.4 s, which for the first and third is as long as was measured for the action.
Those of other stances and of the shotgun are by their names (guess): 136, 137 to 139, 142, 158. 190, by its name one of changing rifles, took the player out of the picture here and is not used. How they are mixed with walking was not watched; firing changed no clip.

**Modes**: left on the pad for up to 0.3 s changes to the other way of firing, when it is let go of; for 0.4 s and more it does not, and the
wheel opens (confirmed). With single a press fires one (confirmed). The mode is in bits 0 to 3 of the word that has the rounds (confirmed). The order of three modes is not known. On the
wheel, while left is held: L the first weapon, R the second, cross and circle grenades, square medkits, triangle binoculars (one-off, from the screen; what they do was not measured).

Square held for 0.25 s does nothing. Held for 0.4 s it reloads: the magazine is full about 0.33 s after the press, and the weapon fires again
about 2.2 s after it. Only the rounds that are missing are taken from the rest (one-off: 24/265 on the screen after 5). After the last
round it reloads at once (confirmed). **Unresolved**: a second reload took a press of 1.03 s, and one of 0.8 s did nothing but let the next 0.33 s do.

## What a hit does

A character's record in a CHAR entry has at 40C six numbers of points, at 424 six of armour, and both again at 43C (the points; confirmed on 5,881 of
5,881). The order is head, two limbs, torso, two limbs. The second and third, and the fifth and sixth, are the same for everyone (confirmed); a leg is one of the
last two (confirmed), so the others are the arms (likely). In memory they are at A00 (points left), A18 (whole) and A30 (armour left) of an object. Health, at A48, is the
torso's points over its whole.

| Finding | Confidence |
|---|---|
| A shot has **35** points x the weapon's damage x the ammunition's, both in thousandths: 35 for the rifle | confirmed for 5 pairs; that 35 is the same for everything is a guess |
| Between the effective and the farthest range (e, f) it is (1 - (d² - e²) / (f² - e²)) times that | confirmed on three pairs of ranges |
| **Armour** of the part takes up to 0.99 of itself off a hit, and is used up by as much | confirmed |
| What is left is taken from the part's points. What a limb cannot take is taken from the torso, not through its armour | confirmed for a leg |
| After a hit on the torso the limbs have at most their whole times the new health | confirmed |
| A **head** with no points left is death, whatever the torso has. With points left nothing goes to the torso | confirmed for the first; one-off |
| Where they are, on someone standing: up to about 10.5 over the feet the legs, to 17 the torso, to 20.5 the head | one-off, from rows of shots |
| Those who sleep ([gameplay-ai.md](gameplay-ai.md)) are not there for shots | one-off |
| What enemies' hits take off the player is less than this, and depends on the enemy: 0.11 and 0.074 of 210 points most often by one, 0.037 and 0.073 by another | one-off, from gameplay-ai.md; below |

## Fireteam Bravo 1: what a hit does

FTB1 (UCUS-98615). Evidence: `tools/harness/watch_combat_ftb1.py`, 20 of 20 claims; four shots of the player's M4A1 in the first mission at an
enemy of 7, 7, 7, 70, 7, 7 points with armour 7 on the torso, put 30 ahead, the view raised by free look to hit a leg, the torso or the head;
then two hits of the sentries ahead on the player, who has 56, 14, 14, 210, 14, 14 points and armour 70 on the head, 14 elsewhere. The
player's object is laid out as an enemy's. Each is one-off, so all are likely.

An enemy's object has FTB2's order: the six parts' points left, 18 bytes after them the whole, at 30 the armour left, at 48 the health, which
is the torso's points over its whole. A shot of the M4A1 takes 35 in all, as FTB2's 35 x damage x the ammunition's would, both 1000 thousandths.

| Finding | Confidence |
|---|---|
| A leg hit loses all 7 of its points, and the other 28 are taken from the torso, not through its armour: as in FTB2 | likely |
| **Armour takes half of itself off a hit, and loses a quarter of what it took**: 7 took 3.5 off (31.5 to the torso) and became 6.125; then 6.125 took 3.0625 off and became 5.359. FTB2's takes up to 0.99 of itself and is used up by as much | likely, two hits |
| After a torso hit the limbs have at most their whole times the new health: as in FTB2 | likely |
| One round can hit more than one part: raised higher, a single round (the magazine went from 25 to 24) did to the torso what a torso hit does, armour and limbs too, then took the head's 7 and the other 28 from the torso. With the head at 0 the enemy was dead | likely, one-off; which parts a round crosses, and in which order, was not measured |
| **The player's armour takes all of itself off a hit, and the player takes 0.65 of the rest**; the armour loses a quarter of all the player did not take. Torso armour 14 under a round of 35: the torso lost 0.65 x 21 = 13.65 and the armour 0.25 x 21.35 = 5.34, to 8.66; then 0.65 x 26.34 = 17.12, and the armour 0.25 x 17.88 to 4.19 | likely, two hits of one enemy. The round's 35 is not read: it is the only size for which both hits lose a single share of what was not taken (0.25, as an enemy's armour) |
| Read as one rule, a hit takes share x (round - stops x armour) and the armour loses a quarter of round minus that: for an enemy share 1 and stops 0.5, for the player share 0.65 and stops 1. Whether the player's numbers are the difficulty's is open: with `ai_difficulty` (3 in the state, in the VALV variables) written as 0 or as 7 in the state before the two hits, they were the same to the fourth decimal, but FTB2 reads that variable as a mission begins, so only a mission begun at another difficulty would tell | guess; the write one-off, `.harness` probe |
| The player's health is the torso's over its whole, 210, and the limbs follow it, as an enemy's | likely, two hits |

The engine takes a hit through armour by these numbers, per game and side (`Rules::theirArmour` and `playerArmour`; the teammate's as an enemy's, ours), and a round hits one part (docs/open-items.md O47).

## How the dead fall

`tools/harness/watch_combat_falls.py`, in the second mission, on one enemy who stands, made to die of one hit. The rifle fires bursts, so the parts are read within 5 ms of the death.

| Finding | Confidence |
|---|---|
| A character has at 200 the place of the list of clips it plays, as the player has at 1058 ([animations.md](animations.md)) | confirmed by the use |
| Who dies plays one clip once and stays at its last frame, one of 367, 368, 374 to 377, 383, 388, 394, 398 and 399 | confirmed, 200 of 200 in two runs |
| By a hit on the head one of 374 to 377, 26 of 30; on the torso one of the six others than 367, 97 of 115, whichever side it came from; on a limb 367, 45 of 55 | confirmed that it is most of each |
| Why not all: another bullet of the same frame, or that it goes by something else than the parts | unknown |
| They are moved by the track of the clip's root, as they face, as far as walls let them: 383, 375, 376 and 377 as far as the track says, 13 to 18 units, and those that go back not, with a wall behind them | one-off, 38 |
| Killed by the script command, standing and not hit before: 367 20 times, 399 18, 398 12, 394 10, 383 and 368 5 each, 388 never, so they are not as likely as each other then | one-off, 70 |
| Crouching, hit before and then killed by that command: one of 370 (11), 371 (10), 372 (24) and 384 (15) | one-off, 60 of 60 |
| Who lies, is in water, and what becomes of the weapon | not looked at |
| FTB1's teammate killed by the player plays its own clip, 390, whose name and action are 1E1663D8 (4.2 s), crouched before as well, and is moved 11.2 by its root's track, most of it in 1.2 s and none after 1.9 s. FTB2 has no clip of that name | one-off, 2 of 2 in PPSSPP (`ftb1-play.ppst`, the teammate put 30 ahead at 0.02 health and shot, its clip and place read every 50 ms for 5 s, script not kept); the name static, both discs |

In the engine the simulation chooses the fall, moves them by the disc's track, and keeps both in its state; the teammate (`sim::Arsenal::mate`) has `sim::kMateKilled` where the disc has it, and in CHILE_VILLAGE went 11.4 in 2 s so, much as in the game (`socom_play`, `SOCOM_TRACE`, one run); who dies of the head or a limb has one of those four times of five, and else one of the torso's. Those killed otherwise than by shots, and the player, fall as by the torso, wherever they are. Who crouches has one of their four, as likely as each other, and who lies stays so.

## What hits do that do not kill

64 shots from all sides at one enemy who stands and cannot die, as above, scripts not kept (one-off).

| Finding | Confidence |
|---|---|
| By a hit on the torso the stance (618) is 25 from 0.02 to 0.5 or 0.6 s later, and the clip goes on, 40 of 40 | one-off |
| By one on the head or a limb one of the clips 302, 303 and 304 is played, 14 of 14 that stood and had begun nothing else; 1.8, 1.3 and 1.1 s, as long as a clip that does not repeat is ([animations.md](animations.md)) | one-off |
| Which: 302 and 304 of the head, all three of legs, no rule by the side seen | one-off |
| Who is changing their stance (clip 72) then goes on with that | one-off, 10 |
| They move less than 1.2 by it | one-off |
| What the body looks like in those 0.5 s, and whether they shoot in either time | not looked at |

The player has stance 25 for about 0.5 s after a hit or a blow too, and goes on with what they do: with the stick held forward 31 a second in 81 samples of it against 33 in 399 before and after, some of them against a wall; with
presses to fire it fired on, 0.39 rounds a sample in 105 samples against 0.25 in 255 (one-off, eighth mission, every 0.033 s, the rounds of all who hold such a rifle, script not kept). Their look was not compared.

In the engine others stand still and do not shoot meanwhile (ours), and the teammate and the player do not flinch, which for the player is as measured.

## Target lock

| Finding | Confidence |
|---|---|
| With R held the player turns to an enemy to 43 degrees aside of the facing, seen from the feet (42.9 yes, 44.9 no), and follows them, with the reticle on them | confirmed up to 40 and not at 48 |
| It takes about 0.2 s whatever the angle | confirmed for 25 degrees |
| At an even rate over those 0.2 s, after a frame or two: 10, 25 and 40 degrees each turned in 12 to 13 frames of 1/60 s | one-off, `.harness/lock/probe.py` (scratch), crouching 106 from them in the second mission |
| Meanwhile the cone opens as it does for a turn of the stick as fast: by 0.78, 1.89 and 2.03 degrees for those three, where a stick turning as fast would open it at 3.0, 7.9 and 10 a second (0.66, 1.74, 2.2 in 0.22 s). After the turn it stays 0.2 s, then closes as usual | likely: the one run, and the model is ours |
| Following someone who moves aside opens it too: 1.4 degrees a second at 30 a second, 3.6 at 120, 106 away; the stick's rule would give 0 and 5 | one-off; why it differs is not known |
| Shots while locked add the usual 0.36 each | one-off |
| Not to hostages, the dead, or those who sleep | confirmed |
| A shot then hits though the enemy is up to 26 lower | confirmed |
| Who of several is chosen, whether a wall prevents it, and what the camera's pitch does | unknown |

In the engine the turn's cone follows the stick's rule, also while following (ours, from the rows above). The controls page's Aim assist
setting is ours: "As in the game" as above, Light half as far aside and three times as slow, Off never.

## The wheel

`tools/harness/watch_combat_wheel.py`, 27 of 27 claims, in the second mission. The player's items there are the rifle, SUPER90nl (a shotgun that does
not kill), MEDKIT, M67 and MARK141; in 12 of 14 missions the second is that shotgun, in two HK5 (confirmed). The names' texts are in the files. An item's class, at 1A4 of a weapon, is
55A51DAB for grenades and 97FACB6C for what is used up and is no weapon (likely).

| Finding | Confidence |
|---|---|
| Left held for 0.35 s or more opens it; then L, R, cross, circle, square and triangle choose, 20 ms are enough. At 0.25 s it is not open | confirmed |
| What is chosen can be used about 1 s later (0.7 no, 1.2 yes) and is up already | confirmed |
| The second weapon fires once for a press; the next 1.8 to 2.1 s later, though its parameter 18 says 699 ms | confirmed |
| A shot of it on a hostage at 20, 60 and 100 takes neither points nor armour. Its ammunition's damage is 1 thousandth | confirmed |
| The hostage was in state 1B after it, and not after one that went elsewhere | one-off |
| A medkit is used when it is chosen, and gives all points back at once, but not the armour. There are 5 | confirmed; 5 from the screen |
| Grenades: 3 of each | confirmed for the M67 |
| Cross held and let go of throws. The speed goes from 115 for a tap to 239 for 1.8 s: 143 at 0.5, 169 at 0.9, 200 at 1.3 | confirmed |
| It leaves about 6 to the right and 2.7 over the eye (crouching), 11 degrees up, and falls by 98 a second each second | confirmed |
| Looking up by 30 degrees it goes higher; looking down by 24 it goes as at level | one-off |
| On the ground it goes on at a quarter of its speed, and lies soon | confirmed |
| 1D0 of the ammunition is the model of what is thrown or fired: of the M67 that of its weapon, of the MM-1 another | static, one-off; the round in the game was drawn as a model, which was not compared |
| C4 (BB39FA8C) is in the first mission's player's items as equipment, in the sixth place; it is not on the wheel (square chose nothing there, nor with an AT-4's record put in its place), and is what is planted at the places of tasks ([gameplay-missions.md](gameplay-missions.md)), which the engine does | one-off for the wheel; the planting confirmed there |
| The RPG-7, offered there for no equity but with "LI Cost: Average", two of them in Equip 1, fires as the AT-4 does: chosen by square, 1/1 then 1/0, a rocket at 1474 a second and falling as the AT-4's, going off where it meets something | one-off, one shot, timed by the emulator's clock |
| Claymores: offered in the first mission's armory for no equity and without a question, in Equip 1 in place of the medkit, two of them; chosen on the wheel by square ("x2 Claymore"); each press of cross lays one after the player kneels some 1.5 s (2, 1, then 0 left). Holding cross for 1.5 s with none left sets nothing off | one-off, one state of ours (influence written as for the AT-4), pictures |
| Where a laid Claymore lies, and what sets it off: an enemy put on the ground 8 to 60 in front of where it was laid, or on two places that RAM gave after laying, set nothing off within 3 s; one sent by GOTO past one of those places came no nearer than 33 and lost 0.7 of its health, which the teammate's fire may have done. The laid one's object was not found in RAM | not known |
| Laying one changes a word of the Claymore's slot from 1 to 0 (the one in the hand), written 1.78 s after cross is pressed, as a write watch showed. RAM then has new segments from about 2 before the player, 10 over their feet, to some 31 farther, to the right of where they look: perhaps a tripwire | the write one-off; that the segments are a wire is a guess |
| Laid again from `mission-clay-free.ppst`: one such segment runs from beside the player, 9.4 over their feet, to 31 ahead (-278.1, -14.5, 4.2 to -248.2, -13.7, 14.0 there), in two copies; what reads them each frame is code that also reads the polygons of levels (the getter of a polygon's word 0C among it). An enemy put along a line across its middle, at 0.3 and at 0.6 of it, one unit a frame on the ground, lost no health, and nothing of the mine's neighbourhood in RAM changed. So it is more likely a ray of where the player looks than a wire | one-off; what sets a Claymore off is still not known |
| **The laid one is a node of the scene** with the Claymore's model (9114DF37), at the player's feet and turned with where they looked (in `mine-laid.ppst` at (-279.2, -23.3, 0.5), 45 degrees); after laying, nothing new in RAM points at the Claymore's WEAP record, its parameters or its kind of ammunition. The program's code names the Claymore's hash (2C1FB1CD) once, in a chain that turns weapons' names into numbers (the Claymore's 97, shared by another weapon), so not where it is set off | one-off, `.harness` probes (clay1 to clay5) |
| With the player and the teammate moved 80 away, an enemy put at a place 2 to 13 from it, in front within 60 degrees or behind, and held there 1 s from a fresh load, set nothing off (50 places). Swept around it one degree a frame, at 3 to 65 from it, the enemy lost 0.7 of its health after 79 to 170 frames wherever it was, and never when kept 85 away: always 0.7, whatever the distance, so likely from being put down again each frame and not a blast | one-off, `.harness/clay7.py`, `clay8.py`; what sets a Claymore off is still not known |
| **Laying makes a projectile at rest**: memory before and after the lay (1.6 and 2 s after cross, `.harness/lay3.py`) has a new record with the mine's place (the player's feet), three routines of the program's projectiles (those that move one and turn it, as for what is thrown), the node of the scene above, and the player's item of the Claymore; nothing reads its place afterwards (a read watch, 300 frames), so it is not where a laid one watches for anybody | one-off, `.harness` probes lay1 to lay5 and `mine-fresh.ppst` |
| After laying, the wheel shows "x1 Claymore" and has no detonator in its place; the player's concealment bar turned red | one-off, a picture |
| After laying, no button sets it off: cross for 0.6 and 1.6 s (it lays the second, `.PLACE_CHARGE`), square, circle, triangle, both triggers, the four directions, select, and square or cross on the wheel; nor an enemy walked onto where it was laid and onto four places 8 to 30 in front of it. The game's sound of it, `.M18_CLAYMORE` in the effects' bank, was watched for (as in [sound-list.md](sound-list.md)) and never began | one-off |
| The Claymore's item is known by its name's hash 2C1FB1CD, the CRC-32 of CLAYMORE, which is its internal name among the disc's strings (as MEDKIT's is B713A3C2). The engine takes an item of the equipment with that name as Claymores | likely: the CRC-32 computed, and the item with that hash is the one the armory offers as the Claymore |
| Pictures from `mine-laid.ppst` and `mission-clay-free.ppst`. A laid Claymore stands upright on the ground where it was laid. Seen after walking past it and turning back, its lettered front faces the way the player looked. With a Claymore in the hands there is no reticle, and the ammunition box reads "x1 Claymore" with the item's picture beside it and nothing in the fire mode's box. While laying, the player is crouched and the view is lower. After the last is laid it stays in the hands at "x0" (still so 2.3 s after the press). On the wheel, the square's slot shows the Claymore's picture in its middle | one-off, pictures |
| The disc's help texts say a laid Claymore goes off by hand, after the player changes to a detonator. No detonator was seen on the wheel after laying one (left on the pad was not tried) | guess; a lead for what sets it off |
| The AT-4, bought in the armory of the first mission in place of the medkit (with influence written as 100,000 and equity as 5,000 in the emulator to reach it; 500 were taken), is chosen on the wheel by square, shows 1/1, and fires at a press 1.5 s after: a rocket drawn as a model, at 1465 a second on average over ten frames of the emulator's clock (1300 to 1590 frame by frame, no faster later), falling some 100 a second more each second, as the MM-1's round does; it goes off where it meets something, and at 60 to 84 from the player and the teammate its blast killed both | one-off, four shots; the speed and drop by the emulator's clock in one. An earlier reading of 180 for the drop took a sample for 1/24 s, and the gain in speed seen sample by sample was samples of growing length |
| Launchers: 1A4 of the ammunition, a float, is how fast a round leaves: 425 for the MM-1, 1500 for both rocket launchers, 200000 for bullets. Their radii are 110 and 150, their blasts 0.7 and 5 | static, one-off |
| With the MM-1's ammunition put in the rifle's parameters, a shot in the first mission is one round, drawn as a model, from some 28 before and 15.5 over the player's feet: 19.1 to 19.5 in 0.047 s, falling by about 98 more a second, and it goes off where it first meets something. The reticle is another | one-off, five shots; that it goes off at people too was not seen |
| Blasts of it 80 to 110 from the player took 0.15 of their health and knocked them down, and the teammate, in three of five shots; they moved 1 to 3 away | one-off |
| An M67 that the player lives through knocks them down as a stinger does, by the same clips, but also some 20 to 30 away (36 to 53 from where it was thrown to, 0.15 to 0.22 lost); one that hurts them not (70 and 85) does not, nor does one that kills (27), which throws them as it does others. The engine knocks down who is hurt by a blast and lives, the player at the speed of the dead, others as a stinger does but faster | one-off, seventh mission, eight throws; others than the player and the teammate were not looked at |
| A grenade that is chosen is not seen in the hand: the rifle is drawn at the same place as without it (2 to 5 from the player's place along the ground, 6 to 7 up), also while the button is held for 0.06 and 0.7 s; the grenade is first drawn in the air, at most 0.04 s after it is let go of | one-off, the draws of 22 frames, seventh mission, crouching |
| It goes off 2.55 s after it was let go of | confirmed |
| Within 110 someone is hit by fragments of **98** points each, in various parts: 12 or 13 up to 25 away, 4 at 32, 3 at 35, 2 at 45, 1 from 60 on. Beyond 110 none | confirmed, the numbers for one throw each |
| The ammunition's 19C has 110 in its upper half and 700 in its lower: the radius, and 98 is 35 x 0.7 x 4. Its 198 is the hash of a text, and the engine had read that | likely |
| Its 1B0 has 2500 in its lower half, thousandths of a second until it goes off; 2000 for Mark 141, 4000 for M7-A3, 5000 for AN-M8 and HE, 2500 for the stinger | likely, from the M67's time |
| The player loses **0.55** of what others do: 53.9. With that, hits of 0.11, 0.074 and 0.037 of 210 are 35 x 1.2, 35 x 0.8 and 35 x 0.4, which would be weapons of 3000, 2000 and 1000. The disc has enemies with first weapons of just those points: of 557 people in 14 missions (`disc_people IMAGE list`) 255 have 42, 37 have 28 and 88 have 14, with ranges of 450 to 1000 for the first and of 180 for the other two. What the enemies that were measured carry was not read | confirmed for the first; likely for the enemies |
| Mark 141 (no blast, radius 150 and 2 s in its record): no points are lost. The player's picture is all white when it goes off 10 to 90 away before them, for 2.6, 1.9, 1.6 and 1.2 s at 10, 30, 60 and 90; at 120 for 0.3 s; it fades until about 4.4 s; at 160 nothing. Looking away less than half of it | one-off, 12 throws |
| Enemies: two in cover 60 away, at a guess 30 from it, went through stance 43 and clip 201 and stood in 202, as who gives up, for good; of those put 8 to 50 beside it, all six played 292 (cowering) after 72, lying low for 4 s and more; another gave up | one-off; a second run put most of them where nothing happened, and was not used |
| Word 1B8 of its ammunition is not 0, of the other grenades 0 but for the stinger's | one-off, static |
| Who is killed by an M67 goes through the air: in the stance 25, at 95 a second along the ground (92 to 99 of those with room, whatever the distance), away from where it went off as far as can be told, for about 0.4 s, up to 4.5; a fit of five heights gives 232 to 245 a second each second, which is the player's fall, and 44 to 48 upwards at first. Walls stop them, or they go on along them. One that went past a place that was lower or higher had 120, 145 or 357 in the fit. The facing stays | one-off, 10 deaths of one enemy, script not kept |
| Clip 122 if they go the way they face, then 123 on the ground; 125 backwards, then 126 | one-off, 8 and 2 |
| In the engine so, for other people, who do not lie and are not restrained; the player falls as by a shot, and so do those that charges, satchels and scripts kill | ours |
| M7-A3: the cloud is seen some seconds after it goes off and for more than 12 s. An enemy in it plays 270, as who coughs, from 1.6 to 1.9 s after they were there, for 3.6 to 4.4 s, stands, and gives up (43, 201, 202), 5 of 5, at 0 to 70 from where it fell; they lose no points. The player in it lost none and stood as before | one-off, seventh mission |
| AN-M8 (neither blast nor radius in its record, 5 s): taken in the seventh mission, by writing its record in the place of the gas grenade's. Smoke is seen from about 5.5 s after the throw, fills a room, and is gone at about 20 s | one-off, pictures |
| Nobody sees through it: an enemy whom the player is put 35, 50 and 65 before, with smoke 0 of 9 noticed, 20 s after the throw 9 of 9 at once, as they look the same way | one-off |
| The game's own answer to whether the enemy has the player in view (INVIEW) is yes from 3.1 to 5.1 s after the throw, no from 5.6 to 18.6, yes from 19.6 on | one-off, every 0.5 to 2 s |
| Of nine places for the two, 30 apart, near the smoke with the clear control yes at six: with smoke no at all six, up to 80 from where it was thrown to | one-off |
| What shots, the player's lock and those who are in it do, and how far it reaches | not looked at |
| In the engine smoke hides whoever is behind or in a ball of 100 (guess) for 14.6 s, at once, from those who would notice or shoot, not from the player's lock | ours beyond the above |
| Stinger (blast 0.001, radius 110, 2.5 s), by writing its record in the place of the gas grenade's: an enemy 0, 15, 22 and 30 from where it is thrown to is knocked down when it goes off, by 122, 123 and 124 or 125, 126 and 127, some 12 to 14 away (2 from the middle), loses nothing, and is up 2.5 s later. At 34, 38, 42, 45, 60 and 80 not, though it moves about | one-off, seventh mission, one enemy |
| The player is knocked down too, 0, 12, 25 and 32 from where it is thrown to and not at 38, 45 and 60: 4.5 to 5 up and down again in 0.45 s, hardly aside (1 to 3), by the same clips, without a loss; the stick does nothing until they are up 2.6 s after it goes off | one-off, seventh mission, eight throws |
| What it does to the player: not seen, they fell by being put there before it went off | unknown |
| In the engine so for everyone but the player, from 32 in the open, at 33 a second along the ground (fits 13 away in the 0.39 s of the flight) | ours in between |
| How far gas works, whether walls stop fragments (air strikes and supply drops are in [gameplay-missions.md](gameplay-missions.md)) | unknown |

## Binoculars

Second mission, draws of frames and pictures, scripts not kept (one-off).

| Finding | Confidence |
|---|---|
| One looks from 0.1 to 1.5 ahead and 0.16 to the right of the player, 15.6 over the feet standing, 8.95 crouching and 6.0 lying, and the player is not seen | one-off, two views each |
| The picture's scale is 1.5881 across and 2.8025 upright (1.571 and 2.7724 without them). A press of Up makes it 6.5314, then 9.8105, then 13.0872, shown as x4, x6 and x8 with x1 before; Down goes back. Each is a step, and holding does no more | one-off |
| On screen: a frame, a red light, a distance, what Circle, Cross (airstrike) and Square (supply drop) do, and that Triangle held leaves | one-off, seen |

The engine has the view and the steps, not the frame and the rest.

## Scopes

`tools/harness/watch_combat_scopes.py`, in the second mission, crouching, with the rifle and its scope of 1.5 and 3 times; static, `tools/re/check_weapons.py`. Pictures of it were looked at.

| Finding | Confidence |
|---|---|
| The WEAP entry has at 54 a list of 15 magnifications of 12 bytes: own offset, name, times (1.01 to 16) | confirmed, static; that they are used confirmed by changing one |
| An attachment whose class, at 1A0, is F7FB9763 is a scope, and has at 1C4 the names of its magnifications, 1 to 3, from less to more. There are five: 1.5 and 3; 8; 4, 6 and 8; 1.5; 4 | confirmed, static |
| Every weapon has 1.01 before that, and the second weapon of the mission, which has no scope, only it | confirmed |
| Up on the pad goes a step on and down one back, to the usual view at last, when it is let go of, however long it was held | confirmed |
| The view is 1 / tan(h / times) upright, where h is half of the usual view's height, 19.83 degrees, and 17 to 30 of that across | confirmed for 1.01, 1.5 and 3; the binoculars' 1.01, 4, 6 and 8 fit it too |
| One looks from 9.36 over the feet crouching, 6.43 lying and 15.1 to 15.7 standing, up to 1.6 aside, and the player is not seen | confirmed |
| At 1.01 one goes and turns as usual. Nearer, the stick does not go: it looks, 70.4 degrees a second aside and 26 up over the times, at half and three quarters of the way 0.09 and 0.28 of that | confirmed; the last one-off |
| R held makes that 0.2 as fast ("steady aim" on the screen) and is no target lock | confirmed for the first; likely |
| Turning all the way opens the cone by 3.5 a second at 1.5 and not at 3, where it is 10 without | one-off; confirmed that it does and does not |
| A shot turns the view up, nearer than 1.01 only: by the degrees in the low byte of the word 8 after the cone's, 2, and up to those in the next byte, 1, more; it comes back by the float after it, 5 degrees a second, and goes up by the next, 30 a second | confirmed by changing each for crouching; that the second byte is a chance a guess |
| The numbers of all 33 weapons that shoot: a kick of 2 and 1 with 5 a second, or 3 and 2 with 3, and always 30; three have none of it | confirmed, static |
| The second weapon ends it, but not 1.01; a change of stance, of the mode, filling the magazine and shots do not | confirmed |
| What being hit does, grenades in the hands, whether shots follow the view that is turned up, steps beside it in water | unknown |
| On screen: a ring, the times, a distance, rounds, a scale at the left | seen |

In the engine shots go where the view looks, from the eye; binoculars, dying and what is done by hand end it; a grenade in the hands leaves only the first step (ours).
With two sticks one looks as far as the mouse or stick says, over the times. The scope's frame is in [ui-hud.md](ui-hud.md).

## What is ours

That walls stop fragments, seven in twelve hit the torso, a grenade bounces off walls straight back, and after the last one the weapon is taken again; 1.9 s between shots of the one that does not kill. Of grenades those that go off with fragments, dazzle or leave gas are carried; gas works to the 150 of its record, for 12 s, where nothing is between; half of the enemies in a fight that it dazzles give up (ours). Others, which do not go off with
fragments are not carried.

Where shots begin (beside the player, on the reticle's line), the shapes of a body, the shapes of who crouches or lies, that only those in sight are locked on
to and the nearest to the facing first, who counts as an enemy (has something in the hands and is not of the two teams), and that a bullet is stopped by everything that is collided with but water and the walls that nobody sees ([effects.md](effects.md)).

## Wrong turns

- 08 was first taken for the time to reload: it is the same 2500 in both, and the time is 2.2 s.
- The rounds in memory have a 10 beside them, the magazines. That does not go down; the rest is counted elsewhere.
- Losses of 0.849, 0.151 and 0.249 looked like factors of body parts. It is the armour.
- Hits on bodies are too rough for measuring the scatter: they move, and the point is on whatever bone is there. The ground is better.
