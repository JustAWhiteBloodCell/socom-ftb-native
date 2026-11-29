# Interface: menus

FTB2, `tools/harness/watch_ui_menus.py`: `make` boots, walks the menus and saves states; `check` has 37 of 37 claims.

## Screens

A screen is one movie or several, on top of each other. Found by the vertices drawn:

| Screen | Movies, in order | Confidence |
|---|---|---|
| Title | splash | one-off |
| Keyboard | splash, skb | one-off |
| Popup over anything | below, then 8737774D | one-off |
| Main lobby | lobby_Main, mainMenu | confirmed |
| Extras | lobby_Extras, ExtrasMenu | confirmed |
| Profile | lobby_Profile, A0A8BF19 | one-off |
| Campaign, its map and difficulty | lobby_Campaign, 93146C2C | one-off |
| Mission: briefing, intel, armory (team), deploy | lobby_Mission with MissionBriefing, IntelDatabase, TeamSummary, Deploy | confirmed |
| Loading | EE4FA9BD | one-off |
| In a mission | see [ui-hud.md](ui-hud.md) | |

The multiplayer lobby has about half of the 66 menu movies; not visited. Nor were: crosstalk, movies and jukebox, character
customization, campaign statistics, redeploy, the armory's inside, mission end screens, credits.

Textures of these: lobby_Main 10, mainMenu 5, lobby_Campaign and others have their own copies of the frame. Counts per movie: any
surface's texture number, as the checker reads them.

## What is data and what is code

**Nearly all of a menu is data**: layout, texts, focus, choices, transitions and which screen follows are timelines and code of the movie.
The program gives, by name:

- **Variables** with a prefix up to the first `_`: 82 strings that look like prefixes are in the program (one-off), as `valve`, `uivar`, `game`, `system`, `popup`,
  `MissionInfo`, `OpsMap`, `armory`, `PauseMenu`, `network`, `skb` and one per HUD movie. A text with such a variable shows it.
  Those without a known prefix are the movie's own (`loc_`, `local_`, `localvar_` by habit).
- `valve_X` **is the mission scripts' variable whose hash is the CRC-32 of X** ([gameplay-script.md](gameplay-script.md)) (confirmed: the main menu's choice).
- **Calls**, opcode 83: `FSCommand:prefix_function`, with one argument string of words. 1,577 on the disc. Uses: `system_Play`,
  `_Stop`, `_SwitchMovie`, `_Pause`, `_RemoveSelf`, `_PlayAsPopup` with a movie's name, so movies open and close each other; `system_PopupInit` with a kind of popup;
  `sound_Play` with a sound's name (372); `zanim_Play` with a **script of the ZANM entries** (199); `game_Memcard`; lists and armory through their own prefixes. Meanings are from the names (guess), but for movies opening (seen on screen).

Lists (missions, pause menu, help) are windows: variables numbered from 1, a count and next and previous to turn, registered with a name and a number of rows (likely, from the calls).

## Input

A button of a movie has handlers with a one-bit condition. In the main menu's film each bit was tried with each of 12 buttons of the pad (confirmed):

| 1 | 2 | 4 | 8 | 10 | 20 | 40 | 80 | 100 | 200 | 400 | 800 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| L | R | triangle | circle | cross | square | select | start | up | right | down | left |

2000 happens without any button. 4000 and 8000 go with L and R, probably their release (guess). 1000 is no button: 34 movies have it, as
many as have calls named for events, so it is the program's event (guess). A press of 4 frames gives one step; repeats on holding were not looked into.

Focus is the film's own variable (a number) and a frame of the clip of each button. Down moved the main menu's from 1 to 2 (confirmed).

## Time

A timeline goes **one frame on each game frame**. The movie's rate is not used: films of 24 and 30 a second went one key
a frame in frames of 11.5 to 13 ms in a mission and 16.7 ms in menus (confirmed, the mission's one over 50 frames; control: not two).
So on a faster or slower machine fades last shorter or longer. How fast the real PSP draws is unknown (O2).

## Popups

`popupdialogs` (ZRDR in `GLOBAL.ZDB`) has colors, border, shadow and font size of a dialog. The popups seen were the movie 8737774D; that
the entry is used was not seen.
