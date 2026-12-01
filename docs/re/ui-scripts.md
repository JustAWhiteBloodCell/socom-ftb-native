# Interface: the menus' scripts

FTB2. Static: `tools/re/check_ui_scripts.py`, all 241 ZANM entries for the layout, UI_FLASH.ZDB and FLASH_SP.ZDB for the menus.
Live: the walks "yes" and "campaign" of `tools/harness/compare_ui_session.py`, in which the engine runs the scripts.
The language is in [gameplay-script.md](gameplay-script.md); the movies in [ui-menus.md](ui-menus.md). Nothing of the scripts' own text is given here.

## Where they are

`UI_FLASH.ZDB` has one ZANM entry with 168 scripts, `UI_MOVIE.ZDB` one with 6. They are worlds of their own, as missions are: menus are the first, films the second.

| Finding | Confidence |
|---|---|
| In the menus a script's symbol 1 is its name. Symbol 0 is NA in all 12,963 | layout confirmed, static; that it is the name is confirmed by `zanim_Play`, below |
| Everywhere the low byte of a script's first word says which symbol is the name: 1 in all 174 here and in 12,168 on the disc, 2 in 780, 0 in 15 ([story.md](story.md)) | confirmed that it is in range, for 12,963; that it is the name is confirmed in memory for four missions; counts one-off |
| `zanim_Play` of movies names a script by symbol 1: 100 of 101 names are scripts of UI_FLASH.ZDB | confirmed, static; control with symbol 2: none |
| The low byte of a block's second word: 2 starts with its script, 4 when it is called. All 25,354 have one of them; the only block of a script always 2; of called ones 1,740 have 4 and 55 have 2 | bytes confirmed, static; meaning likely |
| The low half byte of a script's second word: 1 starts by itself when the world is entered; 2 not; 3 unknown | 1 and 2 likely: one script of the menus has 1, and it opens the first movie |
| Variables stay from one world to the other | likely, the way through the films works only so |

## Commands they use

Nearly all are VALVE, IF and ELSE, calls, WAIT and WHILE. Others:

| Number | Meaning | Confidence |
|---|---|---|
| 44 | Asks the program for something: the first operand is a symbol, the name of it (358 of 359 in the menus). More operands depend on the name. As a condition it has an answer | likely |
| 55, 56 FLASH_PLAY, FLASH_STOP | Opens and closes the movie with that hash: all 61 are movies of the menus | confirmed, static; that they open and close is likely |
| 5A REGION_CMD | First operand: the hash of a mission's name, as the map has it (all 63). FFFFFFFF and a value: sets how far it is. Else a symbol and FF: reads it into that variable | names confirmed, static; setting confirmed in "campaign" and, for all 14 missions, in "missions" ([ui-missions.md](ui-missions.md)), reading is a guess |
| 7E | A text, for whoever made the game. Nothing was seen to come of it | likely |
| 21 SOUND | Plays the sound whose name is the symbol of the second operand ([sound-list.md](sound-list.md)) | likely |
| 59 PROFILE_CMD and others | Not looked into | unknown |

Asked by name with 44: `SetMission` with the name of a world, then `SwitchMenu` goes there (likely: the order of the names and the film's way); `PlayMPEG` with a file of the disc
(likely); `FlashPopup`, `ProfileHandler`, `MemcardHandler` and 66 more (names only).

A step of the scripts comes after the movies of the same frame, and a script that a movie starts runs in it (confirmed: in "yes" the answer, the script's end and the movie that waits for
it all fit, 494 of 494 frames).

A script that is called starts in the next frame ([gameplay-script.md](gameplay-script.md)), and who waits for one that ends at once goes on **in that same frame**: a frame later does not
fit "yes", 493 of 494. So the engine runs those that were called before those that ran already (the order itself is a guess). One that is stopped before it started does not start (guess).

## The way into the campaign

The main menu's film tests variables and starts a script of its own ([ui-menus.md](ui-menus.md)). From then on, all from the disc's data (likely, read; the engine does it):

1. The script goes to the world of films. There a script that starts by itself plays those that `PlayMovie` numbers, sets that they were seen, and asks for the menus again.
2. In the menus the script that starts by itself opens the movie 5461F82D, which opens the campaign's lobby if `vMenuIdx` is 2. Other numbers lead to other lobbies, 101 to the main one.
3. If the films were seen before, the film goes to the lobby itself, without a script (confirmed in "campaign", which starts after them).

`PlayMPEG` has the file's path below USRDIR from the third byte of the sixteenth operand on (static one-off: all 15 that the world of films names are there). The script goes on when the film is over (likely: the
commands of one film after another). In the engine start and cross end a film, which is ours, and without H.264 it is told and left out.

## The campaign's map

Its movie (93146C2C) names 14 missions, `OpsMap_SetMission` name and place, and for each place those beside it, `OpsMap_SetNeighbor` place, way and place.
`OpsMap_StatusN` is how far the mission at N is: 0 locked, 1 to be played, 2 to be played again (1 confirmed, others likely, from the movie). `OpsMap_CurrentSelection` and
`_PreviousSelection` are places; `OpsMap_GoLeft` and so on move, but not onto a mission that is locked (confirmed for a map with one); `OpsMap_AcknowledgeSelectionChange` makes them equal (likely).
`ResetCampaignData`, which a new profile runs, sets one mission to 1 and the others to 0.

"campaign": from the lobby into the map, all four ways, 456 of 457 frames the same draws. The one that differs is the label of [ui-menus.md](ui-menus.md).
"missions" has all 14 open and visits 13 of them ([ui-missions.md](ui-missions.md)), 876 of 877 frames.
A state from after the first entry is used, so a variable that the entry takes back is given as 0, and the missions by that script.

## Unknown

Of all 12,963 scripts, run for 30 steps with nothing behind them (`disc_scripts`), 1,643 commands could not be run (1,427 before LOOP was run and names were read by the low byte;
the difference was not looked into); most probably name scripts of other entries (guess). What 69 of the asked names do; the profile's commands; what
the movie asks for when a mission is chosen (`game_PreOpenCurrentMission`).

## Wrong turns

- `MissionInfo_Name` and the other texts of the map were said to come from no table of the disc. They come from LIBMISSI.ZDB ([ui-missions.md](ui-missions.md)).
- Symbol 1 was taken for every script's name, and a script that is called while it runs was started again ([story.md](story.md)).
- The map's walk failed at first on the status of one mission only: the engine's had not run the script of a new profile.
- A variable that a script sets for the next entry made the lobby skip its opening.
- Symbol 1 was first called the name of every script on the disc; only the menus' were looked at for that.
- The engine first moved onto locked missions.
- It first ran called scripts in the same step, which fits both walks too; the measurement in gameplay-script.md does not allow it.
