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
| 737F0D43 | one mesh of 287 vertices, grey | most likely the outlines of all boxes | guess |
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

## How it is drawn

| Claim | Evidence | Confidence |
|---|---|---|
| The meshes are drawn in 3D, as the menus' models: each at its node's place moved 283 away (z -283; the game update box's at -274), with the front end's projection (1.428 across, 2.52 up, near 4) | the world matrices of the draws, one frame | one-off |
| So a node at (x, y) is on screen at (240 + 1.211x, 136 − 1.211y) | the names' and the update line's places against their nodes | one-off |
| The lines of text are drawn after all meshes, as flat rectangles of glyphs from one font page, 12 pixels high, each vertex 12 bytes (texture place, a 16-bit colour, place) | the draws, 13 lines | one-off |
| A line's left edge is its node's. The top is 10 above the node in the teammates' names and 2 below in the update box: what sets this is not known | two lines | one-off |
| The names and counts are white; the waypoints' distance and name are a light blue-green (BFFF in 16 bits) | the draws | one-off |
| The line *CURRENT OBJECTIVE:* and the objective's own text stand in the update box at the start | the draws | one-off |

## Not known

- What chooses each piece by state: stance and order signs, the meter's width, scopes, the reticle by weapon, the threats, the timers.
- Where the font, its size per box and the alignment of a line come from.
- The names of 18 nodes, among them E521309C, 737F0D43 and 2414ED60.
