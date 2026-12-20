# Interface: Fireteam Bravo 1's HUD

FTB2's HUD is Flash movies with the compass and reticle as models ([ui-hud.md](ui-hud.md)). FTB1 has no movies: its whole HUD is one model,
`HUD.mb`, with every box, sign and line of text a node of it. Static claims: `tools/re/check_ui_hud_ftb1.py`, on the disc's KEYSTONE.ZDB.
What is drawn: one frame of the first campaign mission (CHILE_VILLAGE) in PPSSPP, its draws read with world matrices and vertices.

## Where it is

| Claim | Evidence | Confidence |
|---|---|---|
| `UI.ZDB`'s UI__ entry and the missions' own are 16 bytes and hold nothing; the HUD is not a scene of the front end's kind | the entries read | confirmed (static, one disc) |
| The HUD is the node named `HUD.mb` (CRC-32 of the name at +4) in KEYSTONE.ZDB's only ASST entry, as FTB2 keeps its compass and reticle | `check_ui_hud_ftb1.py` | confirmed |
| A node is F0 bytes or more: name at +4, a 4×4 matrix at +10 whose last row (+40) is its place, its children as a list of offsets (begin and end at +50), its meshes the same at +9C | the checker walks 268 nodes this way, none under two parents, every list in the entry | confirmed |

## Its nodes

Names are found by CRC-32 against strings in the game's memory and the disc, and numbered forms of them. The checker holds the tree
below, each group's named children in order. Hashes in capitals have no name found yet.

| Group | Children | What it shows | Confidence of what |
|---|---|---|---|
| `compass` | `player` (the cone of view), E521309C: `plate`, `SEAL_1`, `objective_1` to `_17` | the dial at the top right, at x 162.5, y 80. The plate is drawn at alpha 216, the player's sign orange (F0AA2F) | drawn, one frame |
| `autotarget` | `at_icon1`, `at_icon2` | | not seen |
| `tca` | `primary`, `text1` | | not seen |
| `teammateInfoBox` | `teammate1` (text, `healthmeter`, `conceal`, `stance`: prone, crouch, stand), `teammate2` (the same with `AI_icons`: moving, holding, attacking) | the names and bars at the bottom right; the box's back at alpha 76, the meter green, the stance sign of the player, the order sign of the teammate | drawn, one frame |
| `MP_InfoBox`, `MP_scoreboard` | stance, channel, game time, player count; teams, scores | online play | not seen |
| `updateNotification`, `mission_timer`, `action_timer` | a text each | | not seen |
| `threats` | N, E, S, W | | not seen |
| `reticule` | `XM8_auto_burst` (CA825A56, the yellow dot; four rays, each white, 0.5 from the middle; `text_range`), `RPG`, `block_shot`, `digicam` (`led1`, `led2`) | the reticle by weapon | the rifle's drawn, one frame |
| 737F0D43 | one mesh of 287 vertices, grey | drawn in every state, the pause menu and team menu too: likely a frame or back of the whole screen, not the boxes' outlines | guess |
| `action_icons` | `primary`, `text1` | | not seen |
| `TCM` | `tcm_text`, `tcm_1` to `_20`, each a text at (-8.8, -2.5) and an icon | the team menu: 1 to 10 an arc on the left, 11 to 20 its mirror | places confirmed; the menu not seen |
| `scopes` | `binoculars`, `sniper` (`zoom`, `range`) | | not seen |
| `gameupdatebox` | `text_game_update1` to `3`, 10 apart, the first lowest | the box in the middle at the bottom; it stands 9 nearer | drawn, one frame |
| `psp_icons` | `wireless`, `free_look` | | not seen |
| `messageWindow` | `message1` to `4`, 9.5 apart, the first lowest | the radio text at the top | drawn, one frame |
| `weaponSelection` | the weapons above, chosen and below, large and small, `attach1` to `6`, texts of name, count and drop | | not seen |
| `weaponInfoBox` | `bullets`, `magazine` (each a count), `attach1`, `2`, `weapon_small`, `weapon` | the counts and weapon at the bottom left | drawn, one frame |
| `pause` | `text_1` to `6`, 10 apart from y 20 down | | not seen |
| `fader` | one mesh, 3 nearer | | not seen |
| `tacmap` | its texts, `SEAL_1`, `objective_1` to `_16`, `objective_backplate`, three description lines | the map | not seen |
| `indicator1` to `4` | one mesh each | indicator1 (D165391C) is drawn twice, dark yellow (B29B02), at the waypoints | drawn, one frame |
| `lookwhoistalkinghalo` | one mesh | | not seen |

A node that places a line of text (`text…`, `message…`, `zoom`, `range`, the scoreboard's) has no mesh; the line is drawn apart, below.

## What is shown when

`.harness/hud1/states.py` (not in the repository) loads a saved moment of CHILE_VILLAGE, presses or holds a button, and lists the HUD's
nodes whose meshes the next frame draws, and its lines of text. One run of each; a text's colour is 16-bit, 4 bits each of red, green,
blue and alpha from the low end.

| When | Nodes drawn, besides 737F0D43, which is in every state | Texts | Confidence |
|---|---|---|---|
| Playing | the compass (plate, cone, the player's sign, `objective_1` twice), `indicator1` twice, `messageWindow`, `gameupdatebox`, the rifle's reticle (dot and four rays), both teammates' boxes (the player's with `stance/crouch`, the teammate's with `AI_icons/icon_moving`), `weaponInfoBox` (`bullets`, `magazine`, `weapon`, `attach1` twice) | counts (28/30, 10), the waypoints' distances and names, the two names, the radio message, CURRENT OBJECTIVE: and the objective; the teammate's name also over them in the world at alpha 6/15 | one-off |
| The update box's two lines | at alpha 7/15 a moment after loading, then whole | | one-off: it fades in |
| The radio message | its box and line are gone 2.5 s later; its alpha was 6/15 on the way | | one-off: its time is not known |
| Select | `tacmap` (2414ED60 three times, 7340144E, `SEAL_1`), `objective_1` | TACTICAL MAP, OBJECTIVES, the objectives listed, the current one green (55BB55), the others white; the keys' help; the map's lines are drawn as more flat rectangles of another texture | one-off |
| Start | `pause` alone | RESUME light yellow (AAAA55, whole), AIM PITCH: NORMAL, RESTART MISSION, ABORT MISSION pale green (CCFFCC) at alpha 8/15 | one-off |
| Circle | `TCM` and 17 of its slots, each with its icon | the commands round two arcs: the chosen (DEPLOY) light yellow (FFFF88), those that can be given pale green at 8/15, the others grey (888888) at 5/15; SANDMAN: DEPLOY at the top; a hint at the bottom | one-off |
| Left, right or up held | the playing HUD and `weaponSelection` (the weapons above, chosen and below, scroll arrows, attachments) | the weapon's name and count (M4A1 x10; up gives DIGITAL CAMERA), and the keys' help with button pictures; the help's lines grey at 12/15 where they cannot be done | one-off |
| Up or down held | `psp_icons/free_look` | FREE LOOK at (390, 175) | one-off |
| Either trigger held; cross or square pressed | no change to the HUD | | one-off |

## How it is drawn

| Claim | Evidence | Confidence |
|---|---|---|
| The meshes are drawn in 3D, as the menus' models: each at its node's place moved 283 away (z -283; the game update box's at -274), with the front end's projection (1.428 across, 2.52 up, near 4) | the world matrices of the draws, one frame | one-off |
| So a node at (x, y) is on screen at (240 + 1.211x, 136 − 1.211y) | the names' and the update line's places against their nodes | one-off |
| The lines of text are drawn after all meshes, as flat rectangles of glyphs from one font page, 12 pixels high, each vertex 12 bytes (texture place, a 16-bit colour, place) | the draws, 13 lines | one-off |
| The glyphs are those of `fonts.rdr` in GLOBAL.ZDB ([ftb1.md](ftb1.md), the title's words): each one's texture columns and rows are its glyph's, the letters' texture. Both fonts of the file have the same glyphs, so which one is not known | 12 lines, 114 glyphs: each its texture box is that of a glyph of the file | one-off |
| A texel is 4/7 of a pixel, in every line: a glyph's left edge is the line's left plus 4/7 of the widths and spacing (2) of those before it, cut to a whole pixel, and 21 rows make 12 pixels | every glyph of 11 lines; one gap between a number and its unit is a few texels wider, likely a space | one-off |
| A line's left edge is its node's. The top is 10 above the node in the teammates' names and 2 below in the update box: what sets this is not known | two lines | one-off |
| The colour is 16-bit, 4 bits each of red, green, blue and alpha from the low end: the names, counts and texts are white; the waypoints' distance and name white at alpha 11/15 (BFFF); the line off screen at 6/15 | the draws | one-off |
| The line *CURRENT OBJECTIVE:* and the objective's own text stand in the update box at the start | the draws | one-off |

## In the engine

`hud::ftb1Playing` says which nodes the playing HUD draws and what it writes, from the state's facts; `apps::Ftb1HudView` loads those
nodes' meshes and GLOBAL.ZDB's font, and draws them as above, over the mission's picture in `socom_play`. What it does that was not seen:

| Choice | Confidence |
|---|---|
| The bullets' count is the rounds in the magazine over what a magazine takes (28/30); the magazines' count is all of them, the loaded one among them while it has rounds: the engine's spare rounds over what one takes, rounded up, and 1 (10) | likely: one frame, and the game's list of 10 ([missions-ftb1.md](missions-ftb1.md), *Magazines*); that an empty loaded one is not counted is a guess |
| A health meter is drawn as wide as the health, from its mesh's left edge | guess: only whole health was seen |
| The meter is drawn green (00FF00), the reticle's dot yellow (FFD800) and its rays light grey (E0E0E0), in place of the meshes' own colours, as the game's draws have them | one-off; whether the meter turns another colour when low is not known |
| The weapon box shows HUD.mb's own `weapon` mesh. The game showed another rifle there, scoped, so it likely draws the picture of what is in the hands | the engine's picture against the game's |
| The player's box has the sign of their stance (`stand`, `crouch`, `prone`); the teammate's `icon_moving` while they go, as FTB2's order sign, and `icon_holding` while they stay | likely for crouching and moving, the others guesses |
| A line's top is 9.5 pixels above its node | likely: the counts, names and messages within a pixel; the update box's lines are not drawn yet |
| The reticle's rays at their places in the model, whatever the scatter | guess: how they open is not known |
| The compass's plate turns by π less the player's yaw, as FTB2's dial | confirmed: `.harness/hud1/compass.py` set four yaws in PPSSPP and read the plate's turn from the draws, each within 0.2° |
| The teammate's sign on the dial is `objective_1` in `objective_bravo.tif`, white, placed as FTB2's blip: distance clamped to 30..300, times 23/300, at the yaw less the bearing | confirmed: same probe, the sign's place against the teammate's at each yaw |
| The other `objective_1` on the dial (a star, at a bearing of 72.6° at CHILE_VILLAGE's start) is not drawn | its target is not known; by bearing, near the mark DELTA (guess) |
| A waypoint is drawn in a slot as *Which marks* says: `indicator1` at the mark's point on the screen, 2 m above its place, the distance in metres (10 units a metre) centred 24 pixels above and its name centred 11 below, white at alpha 11/15; the chevron and its words fade in together from 15 to 20 m | likely for the offsets and colours (one frame) and the metre (CHARLIE 70 m against the game's 71, DELTA 119 in both); that the words fade with the chevron is a guess, and the chevron's size, which the game caps at 0.75 near, is not done |
| The map's objectives, the pause menu, team menu, weapon selection, messages and update box are not drawn | not built yet (O54) |

## Which marks

What the game showed in CHILE_VILLAGE (`.harness/hud1/marks.py`, from `ftb1-play.ppst`: the player put at a distance from a mark
by writing every copy of their place, the hints closed by cross, then the chevrons counted in the display list):

| Claim | Evidence | Confidence |
|---|---|---|
| All four of its marked places (CHARLIE, FOXTROT, ECHO, DELTA) have the mark bit (100) in the map record, and the game keeps all four in one list in memory, alike | the map record P331 and the game's memory at the start | static and one-off |
| Distance does not choose them: at the start CHARLIE (71 m) and DELTA (119 m) have a chevron and FOXTROT (144 m) and ECHO (189 m) none; put 100 m from FOXTROT, still CHARLIE and DELTA alone | the probe at 1442, 1400 and 1000 from FOXTROT | one-off |
| Put 30 m from FOXTROT, after hints, the current objective reads "Disable generator" and FOXTROT alone has a chevron | the probe and its picture | one-off |
| No script of the mission names a mark, by its text or by the CRC-32 of its name, as FTB2's HUD_NAVPOINT does | the mission's files searched | static |

The reader's account of the program (2026-12-07, *ftb1-hud-navpoints*), which fits every probe above:

| Claim | Evidence | Confidence |
|---|---|---|
| At a mission's start the game lists each place with the mark bit, up to 15, 20 units (2 m) above it and switched on | the reader; the list found in memory at 08D58A3C, records of 2C: kind, the switch at +4, the place at +8, the name at +14 | likely; the list confirmed |
| Each frame the marks switched on within 10000 units are sorted nearest first, and the two nearest take the HUD's two slots | the reader; the probe: with CHARLIE switched off in memory at the start, DELTA and FOXTROT were drawn | confirmed for two slots and the nearest (one run) |
| A slot stays empty, and the third does not take it, when its mark is out of the camera's view across (its bearing's cosine from the facing under 0.69, about 46°) or under 15 m away; from 15 to 20 m it fades in | the reader; the probe at 600 and 300 from FOXTROT, where CHARLIE was among the two nearest but behind and FOXTROT was drawn alone | likely |
| Command A0 (FTB2's A9, HUD_NAVPOINT) switches a mark off (1) or on (0) by name | the reader: the table of commands in memory | likely; FTB1's commands are mapped so (missions-ftb1.md) |

In the engine `hud::ftb1Slots` chooses so, with the player's yaw for the camera's facing (a guess: the camera looks where the player does).

## Tactical map

Select opens it, as in FTB2 ([ui-hud.md](ui-hud.md), *Tactical map*). PPSSPP's frame at CHILE_VILLAGE's start
(`.harness/hud1/map.py`): `tacmap`'s frame meshes, the objectives listed at the left, the current one green, and the map at the right.

| Claim | Evidence | Confidence |
|---|---|---|
| The map's lines are FTB2's records (a vector of 18-byte lines, each a vector of 8-byte points as cells and tenths of the map's box), at B4 of a map: 40 after its routes at 74, as FTB2's are at C4, 40 after its routes at 84 | `check_ui_hud_ftb1.py`: 414 maps, 10,531 lines, every point in its map's box; C4 fails on every map | confirmed, static |
| The game draws them each frame as single 2D line segments (725 at the start), and the filled areas as triangle fans, in FTB2's colours by line type (white 15/15, 887711 4/15, 997755 6/15, water 5577BB 7/15) | the draws, by primitive and colour (`.harness/hud1/mapdraws.py`) | one-off |
| A point (x, z) is drawn at 0.2 pixels a unit, +x right and +z down, as FTB2's: at the start the map is centred on the player, at (343.5, 129.5) | 118 of 131 sampled points on a drawn segment's end with that fit, `.harness/hud1/mapfit.py`; the player's sign SEAL_1 placed at (85.5, 5.4) in the scene, which is that pixel | one-off |
| The window is (216, 44) to (467, 212): lines are cut there | the frame's inner edge and the farthest drawn map pixels in the screenshot | likely |
| Draw order: 737F0D43, `tacmap`, its child 2414ED60 (the window's frame), SEAL_1 (F0AA2F) at the player, the lines and areas, then 7340144E, the view's cone, at the player turned by the facing | the draws | one-off |
| The page's title, TACTICAL MAP, and its keys' help are in the program alone, as are the pause menu's words (RESUME, AIM PITCH, RESTART MISSION, ABORT MISSION): in memory, in no file of the disc | the words found in memory and not in the extracted files; BOOT.BIN is empty and EBOOT.BIN encrypted | confirmed |
| The objectives' names are the mission's (`OBJECTIVES`, each `NAME`, [missions-ftb1.md](missions-ftb1.md)) | the names drawn match those of P331 | one-off |
| The list has the objectives with no `DISPLAY_VALVE` and those whose variable is not 0, in the file's order: at CHILE_VILLAGE's start the five without one, every `DISPLAY_VALVE` variable being 0 | the drawn rows against the file, and the variables read in PPSSPP (`.harness/hud1/shown.py`) | one-off |
| Rows are 12 pixels apart, the first's glyphs from (14, 48); an `ISSUB_OBJECTIVE` one starts at 24, not with spaces | the text draws' first glyphs (17 glyphs for "Infiltrate Village", 14 for "Avoid Detection") | one-off |
| The current one is 44BB44 (4444 colour F4B4), the others white; at the start it is the first, not yet done | the draws; which one is current when the first is done was not seen | one-off; the rule a guess |
| The current objective's `LINE_IDS` areas are filled (B33BAA at 7/15 in that frame, FTB2's chosen colour, whose alpha pulses there), and the teammate's sign is the compass's (objective_1 with objective_bravo.tif) at their place, drawn after SEAL_1 | CHILE_VILLAGE's first objective has LINE_IDS 1, and the filled strip at x 457 to 466 is its area; the sign at (85.5, 2.1) in the scene, 4 pixels below the player, the teammate being 20 south | one-off |
| The stick moves the map about 195 pixels a second at full tilt, by the dead zone's share (69 in a second at half: a dead zone of about 0.23), the way it points; FTB2's is 183 | the water fan's first vertex moved 95 in 0.5 s and 195 in 1 s right, 195 in 1 s up, at 0.2 (`.harness/hud1/mapmove.py`) | one-off; at other scales not measured |
| R and L change the scale by 0.1 a second about the window's middle, between 0.15 and 0.40 (FTB2: 0.08 and 0.64) | a fan edge's length: 1.247 times in 0.5 s and 1.395 in the next 1 s of R from 0.2, then held at 0.403; L down to 0.154; the vertex moved toward the middle by the same ratio | one-off |
| Square puts the map back on the player | the fan back where it was after moving | one-off |

In the engine `formats::readLineMaps` takes the game's map layout, and Select shows the page with the frame, the lines, the player's sign
and the view's cone, opened on the player; the mission waits meanwhile, as FTB2's does, which was not watched in FTB1.
`formats::readObjectiveNames` reads the list's names, `DISPLAY_VALVE`, `ISSUB_OBJECTIVE`, `LINE_IDS` and `LOCATION`; the current one is
taken to be the first shown that is neither done nor failed. At CHILE_VILLAGE's start the engine's scripts have `SOBJ2Show` at 1 from the
first step, where the game's is 0, so the engine lists "Have LONESTAR Breach a Door" too. The current objective's areas and the teammate's sign are
drawn, and the stick, R, L, square and circle move it; circle going to the current objective's `LOCATION` is taken from
the key help's Snap To Obj., not watched. The descriptions (cross, Details) and the page's sounds are not done (O54).

## Not known

- What chooses each piece by state: stance and order signs, the meter's width, scopes, the reticle by weapon, the threats, the timers.
  Only one stance and one order were seen; the presses above did not change them.
- What 737F0D43, drawn in every state, the pause menu's too, is.
- Which font of the two, and where the size (4/7 of a pixel a texel) and the alignment of a line come from.
- The names of 18 nodes, among them E521309C, 737F0D43 and 2414ED60.
