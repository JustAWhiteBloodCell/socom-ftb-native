# Interface: HUD

FTB2, first campaign mission, `tools/harness/watch_ui_hud.py`, 21 of 21 claims. Movies are of `FLASH.ZDB`. A movie's values come as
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
| Names, stance icon, bar at the right | Movie variables for name, stance, state of the AI and concealment | guess, from their names |
| Ammunition | One text `n/m` | one-off. Where the number is stored: not found (below) |
| Reticle | A dot, and four ticks at distance s up, down, left, right, at z -298 (one unit is 1.27 pixels) | confirmed |
| | s is 0.55 at rest standing, crouching and prone; grows about 18 to 20 a second at full stick and 4.6 at 0.4, up to 16.5; back at rest within 1.5 s | confirmed |
| Compass | The dial, at (162.496, 79.998, -298.24) (about pixel 445, 35), turned about z by pi - yaw of the player | confirmed |
| | Two more models with it (colors F0AA2F and 4C7FB4), one at the dial's middle and one about 2 from it | seen; the second is probably the teammate (guess) |
| Tactical map | Outline and shapes as screen lines: 1,216 in this mission, those off screen too | one-off |
| | Their colors are those of the line types of `hud_tacmap`, r, g, b and opacity cut to 4 bits. Types 0, 2, 4, 7, 8 are in this mission | confirmed, with control |
| | Objectives list, description and title: texts of the movie (likely); regions of objectives as filled shapes (one-off) | |

`hud_options` also has text and pause scales and team menu colors: not tested. Objectives come from the [mission records](gameplay-missions.md).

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

How the HUD is hidden in cutscenes, messages and subtitles (a prefix exists), damage and hit marks, target lock marks, timers, scopes, action prompts' conditions.
