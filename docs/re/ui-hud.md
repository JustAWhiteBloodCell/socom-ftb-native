# Interface: HUD

FTB2, first campaign mission, `tools/harness/watch_ui_hud.py`, 38 of 38 claims. The engine's HUD movies against PPSSPP's: `compare_hud.py`, 6 of 6: 146 of 150 frames, the 4 others being among the 5 in which a sign for concealment changes, whose time of telling is not known. Static:
`tools/re/check_ui_hud.py`, all 14 missions. Movies are of `FLASH.ZDB`. A movie's values come as
variables with the prefix `hud` and its name ([ui-menus.md](ui-menus.md)).
Fireteam Bravo 1 has no movies; its HUD is one model: [ui-hud-ftb1.md](ui-hud-ftb1.md).

## What is shown when

| When | Movies, in order | Confidence |
|---|---|---|
| Playing | weaponinfobox, actions, spinfobox; compass and reticle as models | confirmed |
| Select | tacmap alone | confirmed |
| Start | pausemenu alone (its options switch the compass and marks off: one-off, read) | confirmed |
| Circle | weaponinfobox, spinfobox, tcm (team menu). No `actions` | confirmed |
| Right, free look | all of playing, and freelook with a text that fades | confirmed |
| Left held | weaponselection; gone when released | confirmed |
| Question at the mission's start, hints | the popup 8737774D | one-off |

Others in the library, not seen: timers, autotarget, scopes (binoculars, gauges, range: see below), tutorial, ingamehelp, armory, and two whose names end in `_gs`.

## Elements

| Element | Reads, does | Confidence |
|---|---|---|
| Health bars | Width is **character + A48** (float, 1 full), clamped at 1. The first of the [character list](gameplay-ai.md) is the player, whose bar is drawn second; the second is the teammate | confirmed, both, five values |
| | Color: green (00FF00) over 0.3, red (FF0000) under; alpha 153. The limit is between 0.2996 and 0.3008 | confirmed around 0.3; the limit one-off |
| | After a loss it runs between red and green a few times, some 0.4 s, then settles | confirmed that it does; time one-off |
| | `health_*` colors of `hud_options` are **not** used for these | one-off |
| Names, icons, bar at the right | Variables of spinfobox, 1 the player and above, 2 the teammate: `name`, `health` (0 to 1), `stance1` (0 standing, 1 crouching, 2 lying), `aistate2` (0 for a teammate who stays: told to hold position or cover, or come where they were sent; 1 on the way there, following, and told to fire at will or hold fire: confirmed, `watch_ui_prompts.py`, others unknown), `concealment` (a fraction, 1 the faintest) | confirmed by `compare_hud.py`; lying and other states of the AI are guesses |
| | Concealment, 1 unless something takes of it, fell to 0.96 running and 0.92 crawling, and back within half a second (one run, second mission); 0 beside enemies who noticed the player | one-off |
| | It goes to the sum of eight parts, at most 1 and at least 0 (below, [Concealment](#concealment)) | confirmed |
| | The movie is given at least 0.25: the icon is the same from 0 to 0.25 | confirmed, the first mission, seven values |
| | The engine fills it for the player and the teammate from its own concealment (below) | |
| Names | The callsigns of the mission's MSNv entry (below) | confirmed for the two |
| Weapon | weaponinfobox: `ammocount`, a text `n/m`, rounds and reserve. `firemode` is 1 for single shots and 3 for bursts, the bit's number in [weapons.md](weapons.md) plus one; so 4 would be automatic (guess) | `n/m` confirmed. Mode: one-off, three changes, by the shape drawn |
| Reticle | A dot, and four ticks at distance s up, down, left, right, at z -298 (one unit is 1.27 pixels) | confirmed |
| | s is 0.55 plus twice how much wider than at rest the weapon's cone is ([weapons.md](weapons.md)), in degrees | from the shooting session's reading of the game's number, not measured here; it agrees with the next three to about a tenth |
| | s is 0.55 at rest standing, crouching and prone; opens 18 a second times the stick beyond the dead zone (0.2), up to 16.5; back at rest within 1.5 s | confirmed |
| | Lying it is 31 a second, up to 11 | confirmed. Crouching 19 and 13.75: one-off, with jumps |
| | After the stick is let go it waits about 0.17 s, then closes 18 a second. Turning opens it as walking does | one-off |
| | The dot is F0AA2F as on the disc; the ticks are E0E0E0 and their light's alpha is 0.2 and 0.069 for each unit beyond rest | confirmed |
| | They are E01818 on an enemy who is awake, 18E018 on a hostage, and E0E0E0 on the dead, an enemy who sleeps and, 2 views of 3, the teammate (the third had an enemy behind). On an enemy 1 to 5 to the side and not 0 or 6, on one 60 away; neither the range of target lock nor of the weapon changes that | one-off, views in which the one before it was the control |
| Compass | The dial, at (162.496, 79.998, -298.24) (about pixel 445, 35), turned about z by pi - yaw of the player | confirmed |
| | A cone and a sign (gold) at the dial's middle do not turn | confirmed for where they are, by the disc's places |
| | The teammate's sign (4C7FB4, with the texture objective_bravo.tif in place of its own) is in their direction from where the player looks, at 23/300 of their distance on the ground, at least 2.3 | confirmed up to 150 units; that it stops at 300 is a guess |
| Tactical map | Outline and shapes as screen lines: 1,216 in this mission, those off screen too | one-off |
| | Their colors are those of the line types of `hud_tacmap`, r, g, b and opacity cut to 4 bits. Types 0, 2, 4, 7, 8 are in this mission | confirmed, with control |
| | Objectives list, description and title: texts of the movie (likely); regions of objectives as filled shapes (one-off) | |

`hud_options` also has text and pause scales and team menu colors: not tested. Objectives come from the [mission records](gameplay-missions.md).

## Tactical map

Select opens it. The movie tacmap is the frame; what is in it is not the movie's.

| Finding | Confidence |
|---|---|
| The lines are in the mission's AIMm entry (static, 391 maps with 4,955 lines and 30,089 points, no exceptions). At C4 of a map a vector of lines, 18 bytes each: a vector of points, a word, a float. Points are 8 bytes: a cell as in a region's number ([gameplay-ai.md](gameplay-ai.md)), and tenths of it, x in bits 0 to 3 and z in 4 to 7. A cell is 10 units, from the low corner of the map's box | confirmed, static and live: all 1,216 pieces, in order, within 1.3 pixels |
| The word: bits 0 to 3 the type of `hud_tacmap`; 2000 an area, filled as a fan from the first point; 8000 always; 4000 unknown; of type 6, 5 and up unknown (a region?) | type and fill confirmed by what is drawn; 11 pieces of one area |
| The float is unknown | unknown |
| Types 1 and 6, with opacity 0, are not drawn | confirmed for 6 |
| x to the right, z downwards, 0.2 pixels for a unit, the player at 350, 152 | confirmed |
| R and L change the scale by 0.1 a second, between 0.64 and 0.08. The stick moves the map 183 pixels a second at 0.2, by the dead zone's share | confirmed; that it is pixels at other scales is a guess |
| Square goes back to the player, circle to the chosen objective. Up and down choose; the first press chooses the first, and down on the last one goes to the first. That up on the first goes to the last is a guess | one-off |
| The player's sign is at the player, a cone shows where they look, the teammate's as on the compass. They are models under `tacmap` of `HUD.mb` | one-off, pictures |
| A line of type 6 has a number in bits 5 to 12 of its word; an objective has a vector of such numbers at 48 of its MSNd record. The areas of the one that is chosen are drawn, filled, in the color of type 6, with an alpha that goes up and down between about 4 and 13 of 15 | one-off live, three of three areas of the seven objectives of the first mission, and none for the four without a vector; static, 31 of 34 numbers have a line of that number in the mission |
| Choosing one also goes to what it is about, first mission: to be in a region, its middle (1861, -519 by the file, 1862, -521 seen) | one-off, one region |
| to kill: for each of the task's areas the mean of the people in its groups, and the mean of those (1311, -424 and -1155, -2300 by the list of characters, 1303, -418 and -1158, -2286 seen) | likely: the mean of all people is 79 off for the second |
| to restrain: the person. With two of them in a run circle goes from one to the other | one-off |
| with an area and no people: 3C, 40 of the record | one-off, one objective |
| to destroy things: at them, not found in the files | unknown |
| A chosen objective is green; a yellow arrow points at something | one-off |
| The list: objectives that are active or done, with a star, gold or silver for bit 0 of their flags (secondary). At 23, 42 and every 12 pixels, font 0 | one-off, picture |

**Texts** (MSNd, [gameplay-missions.md](gameplay-missions.md)): an objective has its title at 0C and a description at 18, a task at 80 and 8C. The list has the first task's where it has one, else the objective's, and adds how many
of its parts are done if there are more than one (likely: seven of the first mission's are so).

The engine goes to regions, people and areas as above, of several people to restrain to the mean of one set; to the first thing of a set that is not done yet (which of several the game goes to is not known). That those who are dead or restrained do not count is a guess. It does not count parts, and draws areas with one alpha. Stars of done ones are by their textures' names (guess).

## Pause menu

Start opens it. The movie pausemenu asks for `PauseMenu_Count`, `_Item_N` and `_DisplayableSelection`, and gives `_PreviousSelection` or `_NextSelection` to `hudPausemenu_move`; choosing is `PauseMenu_ExecuteSelection`
(confirmed by `compare_hud.py` with seven items, 124 of 125 frames, the other being a press seen a frame early; the map's movie is 126 of 126. In later runs the game drew every second frame of the
pause menu's opening, 119 of 127, and the map's is 126 of 127; why is not known. Measured again on another machine (2026-12-06, `.harness/pausemap.py`): the game's first five frames of the
pause menu are the movie's frames 1, 3, 5, 7 and 9 as the engine draws them, and from then on it stands, so its opening goes at two frames a frame, every time from that state; the
movie's rate (30) is that of `actions`, which does not do so, and the map's is 24. In that run the game's frames are 9.5 to 12.6 ms of the PSP's apart, never 16.7, so how often the game
steps a movie on a real PSP (O2) decides which is right; the engine steps one a frame). What the checker allows since: the pause menu's first 8 frames are not counted; the map's end may differ in frames up to the eighth after
the press that closes it, where one does (115), as against five after the other presses; two other frames of a page may differ, as before. It tries up to 6 steps of lead, 3 of delay and, for the map, 4 of the
closing press's delay, where it tried 4 and 4.

**How they close**: the map's movie is told event 300 (or 200), the team menu's 304 (or 204), runs to its end and asks to be removed (read; the map's end confirmed by the same comparison with Select pressed again,
115 of 118 frames, two of the others in the end). The pause menu is gone in the frame after Start, though its movie has an end too, at 303 or 203 (one-off, two runs). How it goes after a choice was not looked at. The game has seven: resume, help, restart, abort, y axis, compass, marks. The engine has the four whose texts are of the table and that it can do. That a
mission waits while a page is there is likely (both say resume); the engine does so.

## Messages

What a mission tells is text that no movie has. Draws of frames, second mission, one run each of the death of the player, the teammate and a hostage; the scripts were not kept (one-off).

| Finding | Confidence |
|---|---|
| In font 0, color D7EFFE, alpha 249, lines 12 pixels apart, the last message lowest. Two boxes, black at 3/15: at the top 80 to 390 by 0 to 56, text from 85 on to the left, the last line on 47; at the bottom 113 to 368, its text in the middle, the last line on 264, the box ending on 273 and 14 higher than its lines, of which it has at least three | one-off, the draws of 12 programs of ours in the first mission |
| Broken into lines as movies do, in fields 10 narrower than the boxes: 300 and 245 wide | likely, 30 texts: the longest lines are 288 and 237, and the game's first scene has the same breaks as the engine's |
| [Command 3C](story.md#messages-and-how-a-mission-is-lost) chooses the box by operand 0 (0 the top, 1 the bottom; 2 and 3 show nothing), and operand 4 is how many seconds it is seen, before it fades for 1 s. The box goes some 0.2 s after the last text | one-off, the same programs: 2, 5, 8 and 4 s |
| At the bottom at most three messages are there, of nine; at the top four were | one-off |
| The player's death: 0.8 to 1 s later that the mission has failed, and that they have to be taken out. The teammate's: at once that they are struck down; 19.2 s later that the mission has failed and that they have to be taken out. A hostage's: at once that the primary objective has failed, with its title on a second line; 5.9 s later that the mission has failed, and why | one-off |
| Those of people are four texts each of the table, one for each callsign, by these hashes: 1B6027C3, 833E636D, C3650A25, F9BD596F struck down; 30296088, 501E9073, 552DD841, 5B10C481 to be taken out; 7C03F1A4 that the mission has failed | one-off |

The first line for an objective was found in no table. The engine has texts of the table that say nearly that (14CA16F4 done, 894FC493 failed), also for objectives that are done, which was not seen. That at most 16 messages are at the top is ours.
Why a mission fails by an objective is told by [scripts](story.md#messages-and-how-a-mission-is-lost), which the engine runs.

## Marks

The script command A9, HUD_NAVPOINT (493 on the disc): a name in 32 bytes, then 1 to hide that mark from now on or 0 to show it. A map of AIMm has at 20 a vector of
places of 28 bytes (391 of 391 maps): a cell as in a region's number, a height, a name of 16 letters, a word. Two missions and nine views, scripts not kept (one-off):

| Finding | Confidence |
|---|---|
| Bit 100 of the word: the place has a mark. Just those have it that scripts name and that are places: 14 of 14 missions, 151 places | one-off, static |
| It is shown from the start. The scripts of the second and third mission that run at their start hide all others in view but the one that is seen, with 1; those with 0 come later | likely |
| A mark is at the middle of the cell of the place of that name: 483.7 and 794.7 away, and 48.4 m and 79.6 m on the screen, so 10 units are a metre; the engine says 79.5 for the second, so from where exactly is not known | one-off, both |
| Its name and distance are in the middle over and under where that is in the picture, 21 and 11 pixels, font 0, D8F0FF, alpha 140, on whole pixels: across within 0.5 of where the engine's camera has it, 9 of 9 views | one-off |
| A yellow sign between them, and another at the compass | one-off, seen; the engine has neither, as the models were not looked for |
| `s_able1` and `s_able2` are where the player and the teammate start in the second mission, to 0.3; four missions have the first | one-off |

The engine starts a mission whose scripts do not place the player at the place of the player's record, and the teammate likewise ([MSNv](#msnv)).

## Team menu

Circle opens it, over the picture. Pictures of one run, and the movie run by the engine (one-off):

| Finding | Confidence |
|---|---|
| The movie `tcm` asks for `hudTcm_topString` and so on for its four sides, `_leftSub1String` to 4 and right for the lists, `_LeftMenuCount`, `_RightMenuCount`, `_enableSubmenu`, and `_0Enabled` (the middle) to `_4Enabled` (up, down, left, right) | one-off; which side is which confirmed by the movie run by the engine with one of 1, 2 and 4 enabled, where only that button chooses |
| A choice is `hudTcm_TcmCommandSelected` with a number: 1, 2 and 4 are up, down and right, 5 to 8 the left list; then it tells `hudTcm_TcmClosed` | one-off for 7, with left, left, down, down, cross; 1, 2 and 4 by the movie run by the engine |
| The left list: 2F708A17, 2B26FC41, 301D1885, 3CACEB09 of the texts. Up 42E823E4, down 7B46DC1C, right 23A60958, left nearly EC661835, which has a colon | one-off |
| What was ordered is then shown at 85, 47, in font 0, FEFE7F, alpha 249 | one-off; how long is unknown, the engine's 3 s are ours |

The engine's menu has up, down and the left list, and the one for places of satchels ([gameplay-ai.md](gameplay-ai.md#planting)), which opens in place of it when the player looks at one. Right lists what the teammate can throw: the movie numbers that list from 13 (`NUM_RIGHT_WING_START`) to 20, as it does the left one from 5, so the n-th is told as 12 + n (read from the movie; that it is so in the game is likely). The engine lists the grenades of the teammate's items with the texts of their weapons, in the order of the items, where the game showed other words in capitals and another order. The mission goes on while it is open; that the game's does is likely.

## What can be done here

`tools/harness/watch_ui_prompts.py`, 11 of 11, in the third mission. The movie `actions` gets two texts, `hudAction_desc1` and `_desc2`, and `hudAction_actionBack1` and `2` as 1 where there is one (confirmed as
far as the first). The numbers of actions are those of 08D3D44C ([gameplay-missions.md](gameplay-missions.md)).

| Finding | Confidence |
|---|---|
| The text is the square's sign, a space and the words | confirmed for two |
| Restraining: words that are those of the text 5D720EE2 | confirmed |
| A charge: words of the program, which the table does not have. Revival, climbing and others are the program's too | confirmed for a charge; the rest read |
| An object that is used, way 0: 60F4D031 where its variable is 0, else E771543F. Other ways: the text of its record (5C, [actions.md](actions.md)), or by the way: 2 E198E1AA, 3 1BBCAAF1, 5 C57037C9, 6 FA116CB9, 7 2C9FEE67, 8 3FA80912, 9 033D9C2C | read; the satchel's is what was seen on the screen |
| What goes into the second line | unknown |

The engine says 3589549D for a charge, which is ours.

## The wheel, and the binoculars

| Finding | Confidence |
|---|---|
| Holding Left shows the movie `weaponselection` (CRC-32 155C8379 of its name with `.swf`): four boxes round the middle and two above, for L, R, square, cross, circle and triangle | one-off, pictures |
| It asks for `hudWeaponSel_primaryWeaponName`, `_primAmmoCount`, `_primMode`, the same of the second (`secondary`, `sec`), `_equip1Name` to 3 with `_e1AmmoCount` to 3 (square, cross, circle), `_digiCamName` (triangle), `_e0Enabled` to 5, `_current` (0 the first, 1 the second), `_mp` | from the movie; places and `_current` by the engine's picture of it, which has the game's texts in the game's places, one mission |
| `_e3Enabled` is of the box of cross; which the others are of | one-off, by the engine's picture; unknown |
| What a weapon and the rest are called is the text 198 of their record ([characters.md](characters.md)); the binoculars' is B7252F71 | one-off, six |
| Through the binoculars `scopes` (4A07A81E) alone: `hudScopes_type` (1 is the binoculars), `_zoomtext`, `_rangetext`, `_digicam` (1 makes its light green and the text for photos bright) | by the engine's picture of it, against the game's; one-off |
| Through a weapon's scope, nearer than 1.01 times, the same movie with type 0, and the ammunition; no names, dial or other reticle. Its range is beside its own reticle, and the words for R are its own | pictures, and the engine's frame is the game's by eye at 3 times; one-off |
| `_zoomtype` then is the gauge: 0 for 1.5 times, 1 for 3, 2 for 4, 3 for 6, 4 for 8, and 1 for others (1.2, 2, 10, 12 and 16 tried), whatever step of the scope it is; 5 is for a thermal scope, by its label in the movie | one-off, pictures of 12 magnifications, by changing them in memory |
| It listens to event 49, after which it looks at its type and gauge again | from the movie |
| At 1.01 times all is as usual | one-off, a picture |
| The pictures in the boxes are the models of the items, weapons with their attachments at their points ([characters.md](characters.md)), drawn after the movies with the HUD's projection (1.571 and 2.772), as they are in the file (x to the right, y up), without lights, with white for a color and nothing for depth, what faces away left out | one-off, the draws of one frame |
| Where, from the eye: the first weapon -11.75, 2.75, the second 10.5, 2.75, both at 0.68 of their size; cross 0, -6.3, circle 11.5, -2.75, square -11.5, -2.75, triangle 0, 6.5, at their size; all at -35 | one-off, the same frame |
| What is in the hands is over the ammunition too, at -20, -8.75, -39 and its size, while the wheel is open and 6 to 6.5 s after | one-off, the frames of 8 s, every 0.5 s |
| The binoculars' model is of the third of six records of a list at 84 of WEAP, whose name is 26EAD86B, at 0, 6.5 as above | one-off; seen in the engine in the same place |
| While Cross is held with a grenade, squares along where it will go, from orange and hollow to one full and red at its end; `n` times and the name in place of the ammunition | one-off, pictures; the engine's squares are like them by eye, along the way that the simulation would have it fly |
| Airstrikes and supply drops: `_asCurrentAmmo` and `armory_maTotal1` are how many are left and were, `_binocgauge` how far Cross has been held, 0 to 1; `_sdCurrentAmmo`, `armory_maTotal2`, `_SDgauge` the same of drops. With none left its line is dark. `valve_asCooldown` at 1 plays the bar of waiting; the movie sets it itself when the bar is full | the numbers and bar by the engine's pictures, as the game's by eye with 1 and 0 of 1 and half a bar; waiting with more left from the movie only. The engine sets `valve_asCooldown` while one cannot be called, and the drop's numbers and bar too |

## How movies are told

A movie that shows something has a button with condition 1000. When a value is new, the program has that handler run: it calls `system_StartEvents`, reads `system_CurrentEvent` until it is 0, and calls
`system_NextEvent`. The numbers: 39 actions, 41 posture, 43 ammunition, 100 concealment, 101 fire mode, 120 health. 41, 100 and 120 confirmed by the frames in
which the draws change (a frame earlier or later fits half as many); the others are read from which movies listen to them (likely). Each movie is told of all.

## Models

`HUD.mb` in the ASST entry of `KEYSTONE.ZDB`, an object of nodes whose places are the game's: the camera stands at z 298 and looks along -z, scaled by 1.571045 and 2.7724 (confirmed).
`compass` has `player` (the cone), and a group with `plate` (the dial), the player's sign and the others'; `reticule` has one group for each kind of weapon, `XM8_auto_burst` for the rifle, with a dot and four
ticks (names by CRC-32; those not known are hashes in the checker). 9 of 9 pieces are there, the dial at its place (confirmed, static).

| Finding | Confidence |
|---|---|
| `reticule` has six groups: `XM8_auto_burst` (511A939C), C27AAAAB and 6D69DAC0 with one mesh each, A526C8B4 with two empty groups, and 21136A7D and B350BD23 with the four ticks but no mesh for the dot. Their names were not found as text | static, read |
| Drawn in the engine in place of the dot, 6D69DAC0 is a red sign of "no" (a circle with a bar); C27AAAAB, drawn at its own size, showed nothing that could be seen: it is small (below) | one-off, pictures |

**A launcher's reticle**: with the AT-4 chosen by square (the first mission, a state of the engine session's), the dot and ticks are gone and one draw is at the
reticle's place, (0, 0, -298), scaled five times and colored E0E0E0, with a texture among those of `HUD.mb` (the display list, one-off). It is the mesh of the
group C27AAAAB of `reticule`, the yellow "[ ^ ]": the engine draws that mesh so, and its picture has the bracket where the game's is and as wide, about 51 pixels
(one picture each, by eye). With the RPG-7 in the hands the game draws the same: that mesh, five times, at that place, with the same texture (the display list, one-off).

## MSNv

Words 0 and 4: begin (14) and end of records of 1BC bytes. A record has a name (32 bytes), at 20 the text of a callsign and at 24 the type of the mission's CHAR entry that it is of (all 73
records of 14 missions, confirmed, static). The first four are the two teams of two, the player's first and third. Where
they start, and how, is in the same record:

| Offset | Meaning | Confidence |
|---|---|---|
| 38 | Name of a place of AIMm, 16 characters, or none; then 48, 4C and 50 are a position | confirmed static that it is one; that they start there likely: the second mission's player and teammate, to 0.3, and the four characters it puts aside |
| 54 | The way they look, 0 to 7, as of people: half a circle less an eighth for each | confirmed static that it is 0 to 7; the meaning likely: the players of three missions |
| 13C | Whose side they are on ([people.md](people.md)) | confirmed |

The records after the first four are of characters that scripts know by the CRC-32 of the record's name (one-off). They are there
from the start, as [people.md](people.md) says; one without a place and at zero may be put somewhere by scripts (guess). What else a record has is unknown.

## Scripts

Not looked into: none of the 36 unknown commands was tied to the HUD. But menus and mission **share variables** (`valve_`), and menus start scripts by name
(`zanim_Play`), so some menu logic is in ZANM entries (`UI_FLASH.ZDB` has 67 KB). For the owner of
[gameplay-script.md](gameplay-script.md).

## Tried without result

- Ammunition: whole numbers and floats 30 and 270 in the heap, changed in groups while the text was read back. No hit, then a group changed at once
  stopped the emulator and the rest of that run was worthless. Cross held for 1.2 s, and R, L, square and left, left the text at 30/270.
- The map's outline was first looked for in memory, as floats and 16-bit numbers at strides of 1 to 12. It is in a file, as cells of a grid (below); the parts of a
  point have 16 bits only by chance.
- `SKB_` and `UI__` entries are 16 bytes of nothing in levels.

## Unknown

## Concealment

FTB2, the first mission, from `mission-stand.ppst`, `mission.ppst` and `mission-prone.ppst` of `watch_gameplay_state.py`. Probes kept beside the harness
(`.harness`, ignored): the eight parts were found in the program in RAM; then the table of their ranges was written over in RAM, all but one set
to 0 to 0 and that one to 0 to 1, so that the game's concealment was that part's factor alone, read from where the game keeps it. One mission, one run each
(confirmed for what is listed as measured; the rest read). The value is kept for every character.

Each part is a factor from 0 to 1, made into a number between two limits; concealment goes to their sum, at most 1 and at least 0.

| Part | Limits | Factor | Confidence |
|---|---|---|---|
| Own | -0.3 to 0.3 | The character's number at 3B8 of its CHAR record ([characters.md](characters.md)): 1 for the player and the teammate | measured: 1 |
| Light | -0.1 to 0.4 | How dark it is where they are, from the AI's map: bits 20 and 21 of a cell's word (0 to 3) over 3, weighed over the cell they are in and the three nearest, by how near the place is to each along x and z (a cell weighs 1 less how far the place is from its middle, in cells), divided by the weights there are where those are under 0.98. It is in truth 1 less the character's light byte over 127, and that byte is 127 times 1 less this darkness ([lighting.md](lighting.md)); a level can name one darkness for all instead, or have none, which makes the byte 255 and the factor about -1; with a switch of the level's, cells with bit 26 count 3. The first mission has the map's darkness, and not the switch | measured: 0.6693 at the start; the rest read |
| Ground | 0 to 0.4 | The kind of the AI's cell they are on: 4 gives 0.5, 5 gives 1, 8 gives 0.25, others 0 | read; measured 0 at the start |
| Speed | -0.2 to 0.2 | 1 less a fiftieth of their speed, at least 0 | measured: 1 still, 0.2672 running at 36.6, 0.7821 crawling at 10.9 |
| Stance | -0.15 to 0.15 | 0 standing, 0.75 crouching, 1 lying | measured |
| Level | -1 to 1 | The number of the level's MISN entry ([characters.md](characters.md)), at most 1 and at least 0 | measured: 0.55 |
| | 0 to 0.8 | Always 0: the routine that would give it answers no | read; measured 0 |
| Difficulty | 0 to 0.2 | 1 less the ninth number of the difficulty's row: 0.14 times the row, and 1 for the last. The row is the variable `ai_difficulty` (CRC-32 DA4D3DBB), 3 by default, read as a mission begins; at most 7 | measured: 0.58 at 3; the rest read |

At the start, standing still, that is 0.3 + 0.2347 + 0 + 0.2 - 0.15 + 0.1 + 0 + 0.116 = 0.8007, and the game had 0.8006 (confirmed). What the HUD shows follows it
down at once and up by 0.25 a second (read; up seen as 2 to 3 frames of the icon each quarter of a second after running stopped).
Nothing of a person's state of noticing is in these parts; a 0 seen beside enemies who noticed the player (one-off, earlier) was not looked into.

**Darkness against the game**: in the first mission the player was put at 20 places within 150 of the start and stood there, with all parts but light set to
nothing; 18 times the game's factor was that of the cells of its AIMi entry as above, through the light byte (within its rounding); the other two places had
no cell, and there the game kept the darkness of the place before (likely; one-off, `.harness` probe).
In three other missions, with all parts but light set to nothing and the player at 8 to 10 places each (`.harness/dark2.py`, one-off each): the villa's (mission4 state) followed the map as the first mission's does (within the byte's
rounding, at 0.0, 0.02, 0.33, 0.6 and 0.67); the heroin complex's was 1 at all places, where the map has 0.67 at two, as the switch for bit 26 gives (all its cells but 8 have it), or one
darkness of 1 for all; the poppy field's was 1 at all places, also where the map and the switch say 0.67 and where there is no cell, so one darkness for all. Neither its world's nor its mission's
settings differ from other levels' in anything that could say so (NightMission is 0 in all), so the program likely knows them by level.
In eight more, each from a state made by the map and Deploy (`.harness/mkstate.py`, `allstates.sh`), 10 places each: the riverbed, the water rig, the village (SP1), the dam, the
Olympic camp, the fort, the Soviet base and the airport followed the map at all their places with a cell (within the byte), so none is dark as a whole; at those places the switch
for bit 26 gives the same, so whether one of them has it is not told. Ground Zero (VILLAGE_SP2, by the list of Mission Redeploy with all won, `.harness/mkstate2.py`) followed the map at its 10 places, also at four where the switch would give 1 and the game had 0.67:
so it has no switch. In Border Town's state the probe could not move the player, but where it stands at the start the game had 0.6693 and the map 0.67, so it is not dark as a whole (one place).

**In the engine** (`sim::hide`, every step after the AI, for the player and everyone alive): all eight parts as above, with the speed of the player in all
three directions and of others while they go; the heroin complex's light with roofed cells darkest, the poppy field's as dark as can be everywhere, and the map's for the other
levels, as measured in all of them (`sim::lightOfLevel`; Border Town's at one place); where the map has no cell, the last place that had one counts; how often the game works it out again is not known,
the engine does each step. Its sum was compared with the game's at the first mission's start only.

What concealment is made of besides the above, and the fire mode; how the HUD is hidden in cutscenes (in the first scene there is none but for what is said), other messages, damage and hit marks, target lock marks, timers.
