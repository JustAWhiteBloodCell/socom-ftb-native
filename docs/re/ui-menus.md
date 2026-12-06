# Interface: menus

FTB2, `tools/harness/watch_ui_menus.py`: `make` boots, walks the menus and saves states; `check` has 38 of 38 claims. `compare_ui_play.py`: the engine plays seven menu
movies from their first frame as PPSSPP does, all 1,348 frames the same draws (below).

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
  `sound_Play` with a sound's name (372), of a [bank](sound-banks.md): one is heard at the press of cross and one of circle (confirmed, the UI bank's `.NAV_FORWARD` and `.NAV_BACK` by their samples); `zanim_Play` with a **script of the ZANM entries** (199); `game_Memcard`; lists and armory through their own prefixes. Meanings are from the names (guess), but for movies opening (seen on screen).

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

**A direction that is held** counts again after 0.418 s, 25 frames, and from then on every 0.134 s, 8 frames (confirmed, `tools/harness/watch_ui_hold.py`, 7 of 7: three menus, two directions). Whether other buttons do was not tried; in the engine they do not.

## The keyboard, and the profile

The movie skb (13D8EB24) is the keyboard. `skb_InitExtended` with MAXCHAR, MAXBYTES, TITLE, UIVAR and FORCETEXT opens it; it asks for `skb_TitleString`, `_InputString`, `_ForceText` and what is on each key (`skb_Q`, `skb_Comma`),
presses `skb_ExecuteKey`, and at the end tells `skb_WriteUIVar` and `skb_Term` (static). `tools/harness/watch_ui_keyboard.py`, 12 of 12, with the profile's name; what is on every key was read once.

| Finding | Confidence |
|---|---|
| It begins with the variable's text, and enter writes it there: the name of the profile is `uivar_PROFILENAMEVAR`, shown on the page and below all of them | confirmed, below one-off |
| Shift turns the digits, letters and some signs for one key; caps for all until it is pressed again; both together give none. Not `[`, `]`, `;` and `'` | confirmed for q, 1 and ; |
| No more than MAXCHAR letters, 15 for a profile | confirmed |
| With no text, enter leaves what was there, where there has to be one; the movie does that. Circle writes nothing | confirmed |
| The key below on the left changes to letters of other languages, and is then another text | one-off, all keys with shift and without; q, 1 and ; confirmed |
| TEAM did nothing | one-off |

The keys' other texts are 3AC5D241, 11397B9D, 157FBC74, F760A310, 4C4DFF23, 6D1F9F8B, B5DC58FD, 0BFB82C2 and 2CECEE18 of the table.

The page ProfileData (2C136122) has the name, the difficulty (`valve_ai_difficulty`), resetting the campaign (the script `ResetCampaignData`, after a question), loading, deleting and saving. Scripts ask the program by `MemcardHandler`:
its fifth operand is 2 to wait, 4 to delete, 5 to save, 6 to load (likely, by the names of the scripts that do it); movies by `game_Memcard`. What `ProfileHandler` and `StoreOptions` do with theirs is not known.

**The game keeps one profile on a memory stick**, in one save of a fixed name (`SOCOMFT2.BIN` in `UCUS98645`), and there is no list of several. Through the PSP's
save dialog (confirmed, one run each from ProfileData with one save there, `.harness` probe breaking on `sceUtilitySavedataInitStart`): Load Profile asks for the
autoload of that save (mode 0), which loads with no list and says so; Save asks for the sizes first (mode 8), then saves and says so; Delete Game Data opens the
PSP's list for deleting (mode 7), showing that one save with the profile's name and how far it is; cross on it asks whether to go on, with No chosen first,
and Yes deletes it and says it is done, circle going back.

In the engine the profile is kept by itself as before, with its name. Saving keeps a copy apart, loading sets aside what is played now (as `campaign.save.oldN`)
and goes back to it, and deleting asks first, in its own words, whether to delete that copy of that name (with nothing saved nothing is asked), leaving one
beside it. Runs whose presses are made up do not ask. That is ours.

## How a movie plays

Each game frame, of every movie that is open, from the lowest to the highest:

1. All **timelines** go on: to where they were **sent**, else to the next frame if they play, round at the end. A goto only sends, and stops; a play after it lets it go on.
   A timeline that is sent to the frame it is at runs that frame's code again (menus wait so). So does a goto, with a play after it, to a **label that is not there**:
   the question of the profile's data waits so for its answer (confirmed in the popup's walk; going on, or to the first frame, does not fit).
2. It is **drawn**.
3. The **handlers** of what was pressed, of buttons that are there.
4. The **code** of the frames that timelines came to, parents first.

So what handlers and code do to their movie is seen in the next frame, and what they do to movies above it in the same one.

A clip stays as long as its depth has the same thing from key to key, and else is new. Variables are **one set for a movie**: `_level0:x`, `/:x` and `x` are the same,
also in clips (likely: clips set plain names that only the main timeline reads, and read others that only it sets; no movie that was compared tells).
Targets are names of keys with `/` between. An alpha set by code is in percent, cut to 256ths.
Names of properties are SWF's: 1 y, 2 the x scale, 4 the frame, 6 alpha, 7 visible; others are not on the disc. A y that code sets is a move **within** the key's
own matrix, from where the key is, and not a place in the parent (confirmed by the pause menu's highlight, `compare_hud.py`).

Evidence: `tools/harness/compare_ui_play.py`, 13 of 13 claims in four scenarios, with lobby_Main and mainMenu, lobby_Extras and ExtrasMenu, lobby_Mission and
MissionBriefing (each pair at once, sharing variables) and IntelDatabase, and whole walks (below). Draws of each frame are compared as in `compare_ui.py`, with all of a
surface's textures by number. A press is seen one frame after it was given to PPSSPP; a frame more or less does not fit in any scenario. When a movie's first
draw is its first or second step was found by which fits; texts of the program's variables and variables of scripts that the movies do not
set are given from PPSSPP, texts from the frame before they are first seen. The order was found by what did not fit: code before timelines (alphas and texts were a frame early), drawing last
(movies that hide others, and a movie's first frame, did not fit over a whole walk).

Not compared: Deploy and the campaign's map, whose code waits for the program's `OpsMap_` variables; the HUD; the keyboard. All 100 movies run 400 steps
in the engine with buttons pressed and nothing given, without an unknown opcode, a bad jump or a loop (static, `disc_movies`).

## How movies open and close each other

A walk is played by the engine from its first movie on; all that opens and closes follows from the movies' calls. All draws of all frames are compared, in order.
`tools/harness/compare_ui_session.py`: 8 of 8 claims in seven walks, six from lobby_Main: extras and back (412 of 414 frames), the profile and its options
(434 of 434), the profile's data with a question that is answered no (533 of 534) and yes (494 of 494), and the campaign with its map, with one mission (456 of 457) and with all (876 of 877); and one through the lobby of a mission (653 of 653, [ui-missions.md](ui-missions.md)); the last four with the scripts
running ([ui-scripts.md](ui-scripts.md)). **Five frames differ and are not understood**: in two of the first walk and one of each of the campaign's, at the start
of a lobby's fade, one label of the map is a line higher than PPSSPP's; in one of the last a tab lights up a frame late, as if a loop of two frames were at
its other one (guess). The claims allow these numbers. Those of the first walk (again 412 of 414 on 2026-12-06) are both one draw on the first frame of a movie that opens
(7123B7B8 and FAFDB58B, which have the same parts): the highlight of the chosen row, clip 4 in clip 9, which the engine draws where clip 9 places it (its corner at y 140) and
the game a row lower (150); the frames before and after are the same. So the game's list starts that movie one row on for a frame (one-off, `.harness/walk_dbg.py`; why is not known).

| Call | What it does | Confidence |
|---|---|---|
| `system_Play` | Opens above all others; its first frame is the **next** one. One that is open stays | confirmed |
| `system_SwitchMovie` | The same, and closes the one that asks | confirmed |
| `system_Stop`, `system_RemoveSelf` | Closes. It is still drawn in this frame, and gone in the next | confirmed |
| `system_RemoveSelf` with `UnPauseAll` | Also lets paused ones go on | guess |
| `system_PopupInit` kind, number | Opens the popup above all others, which go on but get no buttons. `YESNO` and a number: two buttons, the number being the one chosen at first | confirmed for YESNO 1 |
| `popup_Close` | Closes the popup; `popup_LastButton`, -1 until then, becomes the one that was chosen (`popup_Selection`) | confirmed for the second |
| `system_PlayAsPopup` | Opens, pauses all others and takes all buttons | guess |
| `system_Pause`, `system_UnPause` | Stays as it is, drawn. Both are called in two of the walks | likely |
| `system_SetHidden` movie `true` or `false` | Is played and not drawn. Seen in the same frame if it is above the one that asks | confirmed |
| `system_ScrollTextStart` | NAME(variable) LINES(n): of a text with that variable only n lines are there, from the first | confirmed, 653 frames |
| `system_ScrollTextDown`, `_Up` | One line, not past the last n or the first. **The first one after a start only goes to the top** | confirmed for both; the ends one-off |
| `system_ScrollTextStop` | Nothing changes. Started again, the text stays where it was until it is scrolled; opened again, the movie has it from the top | confirmed; the rest one-off |
| `system_SetLazyEvaluate`, `_SetActiveEvaluate` | How often texts are looked at (guess). No difference was seen | guess |
| `system_IsPlaying_` movie | A variable: 1 if it is open | guess |

Variables read off the screen, in hundredths of the options' bars: `uivar_MUSIC_VOLUME` 85, `DIALOG_VOLUME` 100, `SOUND_VOLUME` 100, `STICK_SENSITIVITY` 64,
`STICK_DEADZONE` 20 (one-off). `game_time` is in seconds, with up to three decimals and no zeros at their end (confirmed, its text).

## Popups

Their movie is 8737774D, whose name is unknown. Texts of its buttons are of the table, by the hashes 1D129628 (OK), BF260190 and C0D462B0 (yes and no).
Other kinds than YESNO and OK are on the disc and were not seen.

`popupdialogs` (ZRDR in `GLOBAL.ZDB`) has colors, border, shadow and font size of a dialog. The popups seen were the movie 8737774D; that
the entry is used was not seen.
