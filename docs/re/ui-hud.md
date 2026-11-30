# Interface: HUD

FTB2, first campaign mission, `tools/harness/watch_ui_hud.py`, 30 of 30 claims. The engine's HUD movies against PPSSPP's: `compare_hud.py`, 4 of 4: 146 of 150 frames, the 4 others being among the 5 in which a sign for concealment changes, whose time of telling is not known. Static:
`tools/re/check_ui_hud.py`, all 14 missions. Movies are of `FLASH.ZDB`. A movie's values come as
variables with the prefix `hud` and its name ([ui-menus.md](ui-menus.md)).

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

Others in the library, not seen: timers, autotarget, scopes (binoculars, gauges, range), tutorial, ingamehelp, armory, and two whose names end in `_gs`.

## Elements

| Element | Reads, does | Confidence |
|---|---|---|
| Health bars | Width is **character + A48** (float, 1 full), clamped at 1. The first of the [character list](gameplay-ai.md) is the player, whose bar is drawn second; the second is the teammate | confirmed, both, five values |
| | Color: green (00FF00) over 0.3, red (FF0000) under; alpha 153. The limit is between 0.2996 and 0.3008 | confirmed around 0.3; the limit one-off |
| | After a loss it runs between red and green a few times, some 0.4 s, then settles | confirmed that it does; time one-off |
| | `health_*` colors of `hud_options` are **not** used for these | one-off |
| Names, icons, bar at the right | Variables of spinfobox, 1 the player and above, 2 the teammate: `name`, `health` (0 to 1), `stance1` (0 standing, 1 crouching, 2 lying), `aistate2` (1 in the state looked at), `concealment` (a fraction, 1 the faintest) | confirmed by `compare_hud.py`; lying and other states of the AI are guesses |
| | What concealment depends on | unknown; the engine leaves the bar empty |
| Names | The callsigns of the mission's MSNv entry (below) | confirmed for the two |
| Weapon | weaponinfobox: `ammocount`, a text `n/m`, and `firemode`, 3 in the state looked at | confirmed. Where the number is stored: not found (below) |
| Reticle | A dot, and four ticks at distance s up, down, left, right, at z -298 (one unit is 1.27 pixels) | confirmed |
| | s is 0.55 at rest standing, crouching and prone; opens 18 a second times the stick beyond the dead zone (0.2), up to 16.5; back at rest within 1.5 s | confirmed |
| | Lying it is 31 a second, up to 11 | confirmed. Crouching 19 and 13.75: one-off, with jumps |
| | After the stick is let go it waits about 0.17 s, then closes 18 a second. Turning opens it as walking does | one-off |
| | The dot is F0AA2F as on the disc; the ticks are E0E0E0 and their light's alpha is 0.2 and 0.069 for each unit beyond rest | confirmed |
| Compass | The dial, at (162.496, 79.998, -298.24) (about pixel 445, 35), turned about z by pi - yaw of the player | confirmed |
| | A cone and a sign (gold) at the dial's middle do not turn | confirmed for where they are, by the disc's places |
| | The teammate's sign (4C7FB4, with the texture objective_bravo.tif in place of its own) is in their direction from where the player looks, at 23/300 of their distance on the ground, at least 2.3 | confirmed up to 150 units; that it stops at 300 is a guess |
| Tactical map | Outline and shapes as screen lines: 1,216 in this mission, those off screen too | one-off |
| | Their colors are those of the line types of `hud_tacmap`, r, g, b and opacity cut to 4 bits. Types 0, 2, 4, 7, 8 are in this mission | confirmed, with control |
| | Objectives list, description and title: texts of the movie (likely); regions of objectives as filled shapes (one-off) | |

`hud_options` also has text and pause scales and team menu colors: not tested. Objectives come from the [mission records](gameplay-missions.md).

## How movies are told

A movie that shows something has a button with condition 1000. When a value is new, the program has that handler run: it calls `system_StartEvents`, reads `system_CurrentEvent` until it is 0, and calls
`system_NextEvent`. The numbers: 39 actions, 41 posture, 43 ammunition, 100 concealment, 101 fire mode, 120 health. 41, 100 and 120 confirmed by the frames in
which the draws change (a frame earlier or later fits half as many); the others are read from which movies listen to them (likely). Each movie is told of all.

## Models

`HUD.mb` in the ASST entry of `KEYSTONE.ZDB`, an object of nodes whose places are the game's: the camera stands at z 298 and looks along -z, scaled by 1.571045 and 2.7724 (confirmed).
`compass` has `player` (the cone), and a group with `plate` (the dial), the player's sign and the others'; `reticule` has one group for each kind of weapon, `XM8_auto_burst` for the rifle, with a dot and four
ticks (names by CRC-32; those not known are hashes in the checker). 9 of 9 pieces are there, the dial at its place (confirmed, static).

## MSNv

Words 0 and 4: begin (14) and end of records of 1BC bytes. A record has a name (32 bytes), at 20 the text of a callsign and at 24 the type of the mission's CHAR entry that it is of (all 73
records of 14 missions, confirmed, static). The first four are the two teams of two, the player's first and third. What else it has is unknown.

## Scripts

Not looked into: none of the 36 unknown commands was tied to the HUD. But menus and mission **share variables** (`valve_`), and menus start scripts by name
(`zanim_Play`), so some menu logic is in ZANM entries (`UI_FLASH.ZDB` has 67 KB). For the owner of
[gameplay-script.md](gameplay-script.md).

## Tried without result

- Ammunition: whole numbers and floats 30 and 270 in the heap, changed in groups while the text was read back. No hit, then a group changed at once
  stopped the emulator and the rest of that run was worthless. Cross held for 1.2 s, and R, L, square and left, left the text at 30/270.
- The map's outline: no run of 24 to 40 floats or 16-bit numbers in memory at strides 1 to 12 was proportional to the points of its longest line.
  The bounds and 800 by 800 cells of the `AIMi` entry are the likely scale; the source of the lines is unknown.
- `SKB_` and `UI__` entries are 16 bytes of nothing in levels.

## Unknown

What concealment, the state of the AI and the fire mode are; how the HUD is hidden in cutscenes, messages and subtitles (a prefix exists), damage and hit marks, target lock marks, timers, scopes, action prompts' conditions.
