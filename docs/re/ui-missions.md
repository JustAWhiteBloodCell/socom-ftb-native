# Interface: what the map tells of a mission

FTB2. Static: `tools/re/check_ui_missions.py`, the one MINl entry and the 14 MSNd entries of the same missions. Live: the walks "campaign", "missions" and "lobby" of
`tools/harness/compare_ui_session.py`. Little-endian, offsets from the start of the entry. Texts are CRC-32 hashes of [ui-text.md](ui-text.md)'s table.

## MINl: the list

`LIBMISSI.ZDB` has one entry of type MINl. At 10 a vector: begin (20), end, the end again, and the size with everything that belongs to it, to the end of the entry.
Its 39 records have 38 bytes (all confirmed, static):

| Offset | Meaning |
|---|---|
| 00 | Hash of a name. Of 14 it is the CRC-32 of a mission's name on the map ([ui-scripts.md](ui-scripts.md)) |
| 08 | A text, in the 12 records without a mission (likely of a place) |
| 24, 2C | Where its intel is, and how many of 10 bytes. 5 for the map's missions, 3 for the other 13 |
| 30 | Where its mission is, right after the intel; 0 for none |
| 34 | FFFFFFFE |

A mission here is an MSNd entry ([gameplay-missions.md](gameplay-missions.md)) with its offsets moved. Its first section says what is told of it, at 90. It has 8C bytes
in the map's 14 missions and 118 in the other 13, which have no title there and are likely those that are made up as they come:

| Offset in the first section | Meaning | Confidence |
|---|---|---|
| 04 | The hash of the record | confirmed, static |
| 08 | Hash of a level, as the 13 others have for a name | likely |
| 0C | Title | confirmed |
| 10 | Briefing | confirmed |
| 14 | Terrain | confirmed |
| 20 | Overview | confirmed |
| 24 | A list of what is to be done | confirmed |
| 28 | Its picture: hash of a texture | confirmed, static; that it is the one on the screen one-off |

The MSNd entry of the mission in its own `SP.ZDB` says the same in all 14 (confirmed, static), which tells in which directory a mission is.

**On the map**: `MissionInfo_Name`, `_Terrain` and `_Description` are title, terrain and overview of the mission that is chosen. "missions": a script of the map is replaced, in the game's
memory and in the engine, by one that sets all 14 to be played, and 13 are visited by the map's own neighbours: 876 of 877 frames the same draws, the panel's
texts being the engine's own. The one that differs is the label of [ui-menus.md](ui-menus.md). The 14th, P6a, is nobody's neighbour. That the replaced script works confirms REGION_CMD, as
does the way the missions' places lie beside each other.

## To the mission

The lobby of a mission follows from the map's movie, and ends with the call `game_LaunchCurrentMission` when the player deploys (confirmed in the engine, from the disc's data; not compared). Before it the
movie of saving waits for `game_MemcardIsDone` to be other than 0; the engine says 1, as what it keeps is kept at once ([ui-menus.md](ui-menus.md#the-keyboard-and-the-profile)).

**The lobby** has four pages. "lobby": they are visited, the briefing is scrolled, and 653 of 653 frames are the same draws. The engine opens the lobby for the first mission by itself, as the question
about saving on the way there is not the same in both. Briefing, intel, its caption, the list and the player's armory are the engine's own texts; **command equity and how many air strikes and supply drops there are come from
PPSSPP**, and are empty in `socom_menu`. Draws have no pictures in them, nor the soldier of the team screen, who is drawn by other means (below).

| Page | Finding | Confidence |
|---|---|---|
| Briefing | `MissionInfo_LongDescription` is the text at 10, `_Terrain` that at 14 | confirmed |
| Deploy | `MissionInfo_DeployText` is the text at 24 | confirmed |
| Intel | An intel record (10 bytes): local influence, signed; text; a texture or 0; a text under that. For all 14 missions -50, 0, 200, 400 and 600, with textures from 400 on (in P6a for all) | confirmed, static |
| | `MissionInfo_IntelDossier` is the text of one of them: the second, with an influence of 0. That it is the last that does not ask for more is a guess. The movie itself shows a picture only from 400 on, by the variable `PLAYER_LI` | confirmed for 0 |
| | Writing that variable changed neither the text nor the word for the influence, so the game keeps it elsewhere | one-off |
| Pictures | `MissionInfo_SetMapTexture` and `_SetIntelTexture` name a texture: the hash of the name is that of an 8 by 8 texture in the menus' library | confirmed, static |
| | The mission's takes its place: 28 of 28 are 256 by 128 and in the mission's own `SP.ZDB` | confirmed, static; on the screen one-off |
| | `MissionInfo_Term` ends that | guess |
| Below | A new profile has `game_playerCE` 0 and `game_playerLI` the text Poor. From which influence on the other words of the table are used is below, under Choosing | confirmed there |

**Armory.** `armory_UpdateArmory` fills the variables `armory_*` for who `valve_UiCharSet` says, 1 the player and 2 to 4 the characters after in the mission's CHAR entry ([characters.md](characters.md)), when
`valve_ArmorySelDir` is 2; 0 and 1 change the item (*Choosing* below).

| Finding | Confidence |
|---|---|
| The items of one of the first four characters are five weapons, then three attachments: 56 of 56 in the 14 missions. The first two are of the classes PRIMARY and SECONDARY | confirmed, static |
| They are shown in this order: primary, secondary, three pieces of equipment; two attachments of the primary, one of the secondary. Their names are the texts at 198 in the WEAP entry | confirmed for the player in "lobby"; the third character's by a picture (one-off) |
| How many of a piece: the weapon's magazines ([weapons.md](weapons.md)), as `x 5` | confirmed for three of the player's; three of the third character's one-off |
| The teammate is chosen by `gv_Sidekick`: 0, 1, 2 are the second, third and fourth character. It starts with 1, in the VALV entry of `GLOBAL.ZDB`, with other variables that menus use | confirmed for 1; the rest by the movie's own texts (likely) |
| The engine plays the teammate that `gv_Sidekick` names: Lonestar, Wraith, Bronco are the second to fourth character. Until 2026-12-06 it always took the third, so a pick of Lonestar or Bronco brought Wraith (a player's report, a Steam Deck; fixed with a test) | likely: the number's meaning is the movie's, the mission's teammate was not compared with the game's |
| The picture of the soldier, `teamsummary_*` | see below |

**The soldier on the team screen** (`ui-team.ppst`, frames read from the display list, one-off): the movie calls `teamsummary_SetRenderTarget myRenderTarget` and
`teamsummary_RenderPlayer`; after the movies the character is drawn with the HUD's projection (1.571 and 2.772), its root at (-5, -10, -40) from the eye
with no turn of its own, so that it faces the viewer; its rigid pieces move from frame to frame, a second apart by up to 0.3 in place and some degrees in
turn: it plays a clip. The only clip in use on that screen is number 2, which four objects point to (likely it; read from RAM, one-off). The movie asks for the player with
`valve_UiCharSet` 1 and `teamsummary_RenderPlayer`, then sets `local_isRenderReady` to 1 (read). Whether it turns as a whole, and whether it is lit, was not looked at.
With the teammate's entries chosen (Cross into the list, then down) the movie 0xE43267D2 sets `valve_UiCharSet` to theirs, 2 more than `valve_gv_Sidekick`, calls
`armory_UpdateArmory` and `teamsummary_RenderBuddy`, and the teammate is drawn in the player's place, with the same root and projection; back on the player it sets 1 and
calls `teamsummary_RenderPlayer` (calls static, from the movie; the place one-off, `.harness` probe, and the teammate seen in its picture).
A primary bought in the armory is in the player's hands there afterwards (one-off: SFCR-HW in place of M16A2, pictures of a `.harness` probe).
**Choosing a teammate** (Change Character) opens the movie 0x78CEB8F4, which calls `teamsummary_SetRenderTarget buddyRenderTarget` and `teamsummary_RenderBuddy`,
then, as one of its three is chosen, `teamsummary_RenderBuddy2` for the first (Wraith), `3` for the second (Bronco) and `1` for the third (Lonestar). Confirming one
sets `valve_gv_Sidekick` to 1, 2 and 0 and `valve_UiCharSet` to 3, 4 and 2: so the number of `RenderBuddy` is one less than whom it names in `valve_UiCharSet`
(static, from the movie). The one chosen is drawn alone, in the same place as on the team screen (one-off, three of three in a `.harness` probe, each by their picture).
The engine draws so whom the movies asked for last, 1 to 4, of the mission's characters in their order, with what the armory shows for them (the player's as chosen), playing clip 2, while `local_isRenderReady` is 1 or the movie for choosing is open;
not lit, nothing behind anything, half a turn about y so that its front faces the eye, which it does in a picture beside the game's (by eye, the player and the teammate).

**The models of the items** in the armory (the first mission's lobby, `ui-armory.ppst`; frames read from the display list, `.harness` probes; one-off unless said):

| Finding | Confidence |
|---|---|
| After the movies, each item's model is drawn with a projection across 480 pixels and a view of size and turn, at z -80, its place in pixels with y down | one-off, three states |
| By slot, its middle and size: primary (93.2, 100.5) 10, secondary (261.0, 100.5) 12.5, first attachment of the primary (32.0, 161.7) 20, second (137.3, 166.0) 15, equipment (417.5, 80.5) 10, (417.5, 120.5) 12.5 and (417.5, 160.6) 15 | one-off, the player's items |
| The secondary's attachment (the teammate's light suppressor on the HK5) at (262.0, 160.6), 20, not turned | one-off |
| **Sizes and middles are the items' and not the slots'**: in the teammate's armory the HK5 is at (271.0, 100.5) with 10, and the equipment's sizes are 15, 15 and 10. That the M4A1 was turned there was the chosen slot turning, not the item | one-off, the teammate's of the first mission (`.harness/secatt.py`) |
| They are not made to fit the model: the size times the model's longest extent (in the engine's bounds) is 101 for the M16A2, 81 the shotgun, 50 the HK5, 25 the medkit, 23 the M67, 24 the Mark 141, 34 the suppressors and 41 the low scope, nothing alike for a slot. The program holds none of those items' name or text hashes, so they are not in a table of it by item; likely chosen by a kind of item in code | static, and the engine's bounds; the kind is a guess |
| Where they come from is in no word of the WEAP records (no float or integer in proportion to the sizes of 12 items), and the middles are kept in RAM as no float while the page is open, so they are worked out each time; that the sizes (10, 12.5, 15, 20) are chosen by how large a model is is a guess | static, and one search of RAM |
| They are the slot's, not the item's: Extra Ammo put in the first place of equipment was drawn as the medkit before it | one-off |
| The first two places of equipment are turned 20 degrees about y and tilted 20 about x (rows 0.940 0 -0.342, -0.117 -0.940 -0.321, 0.321 -0.342 0.883 times the size); the others face ahead | one-off |
| The primary is drawn with its attachments on it, at their points | one-off |
| The slot that is chosen turns about y, 29.6 degrees in 0.517 s: one radian a second. Chosen to change, it stands still | one-off, the primary and the secondary |
| Strikes, drops and binoculars are pictures of the movie, not models | one-off |

In the engine `socom_menu` draws them so while the armory's movie is open (`apps::slotView`, `apps::flatten`), the primary with the loadout's attachments on it,
by the disc's models and points; the chosen slot turns from when it is chosen. The supply drop's armory draws them the same (`apps::ArmoryModels`, in the HUD). The secondary's attachment as above. Each slot as the player's items of the first mission have it, whatever the item (ours, as the items' own views are not known). Compared with the game's by eye in one picture.

**Choosing.** In the first mission's lobby with no command equity; `tools/harness/watch_ui_armory.py`, 41 of 41, for what is confirmed; the rest one run in PPSSPP, its script not kept:

| Finding | Confidence |
|---|---|
| The movie 55376E21 sets `valve_ArmorySelIdx`: 1 the primary, 2 the secondary, 3, 4 and 9 equipment, 5 and 6 attachments of the primary, 7 of the secondary, 10 binoculars, 11 air strikes, 12 supply drops; `valve_ArmorySelDir` 0 and 1 go to the item before and after | static; that right is the next confirmed by what is shown |
| Cross takes a slot, right and left change what is in it, round and round; cross again confirms, where it costs nothing | one-off |
| The player has 12 primaries, 6 secondaries, 11 things for each of the three places of equipment, and 8 for the first attachment, one of which is empty | one-off |
| They come in the order of the records in the WEAP entry of `GLOBAL.ZDB`, with the attachment's empty place among them | confirmed for primaries, secondaries and equipment; attachments one-off |
| With another primary both attachments are empty at first, and back with the first one they stay so | confirmed, the second half one-off |
| The three places share one list, which begins for each with what is there | one-off |
| **What an item costs** is word 4 of its WEAP record: 0 to 2800, 27 of 27 compared with what is shown, 12 of them not 0, and 24 of 24 with attachments in the run before | confirmed |
| **What is offered** to the player are the items whose word 8 is no more than the player's local influence: 12 of the 21 of the class PRIMARY with 199, 16 with 200, 20 with 400, all with 600; 6 of 13 SECONDARY with 0 | confirmed |
| Equipment: classes 55A51DAB and 97FACB6C, and the two of the third list that belong to it, again with 0 in word 8, in the order of the records and round, but for two charges whose word 1A8 is FE503176 and 1C02A7EE. So 11 of 11 | confirmed for the nine of the classes, with control; the other two one-off; what leaves those two out is a guess |
| Attachments: those that the weapon has a point for ([characters.md](characters.md)) and whose word 8 is no more than the influence, in the order of their list, with the empty one first; they cost word 4. Which place they go in is by the class at 1A0: BDAFA959 (what launches) and 6B0C6607 (ends of a barrel) in the first place of a primary and that of a secondary, F7FB9763 (scopes) and 1E18667C in the second; 0 is the empty one | confirmed: both places of four primaries, two secondaries, as sets, in order and with costs |
| The teammate: the same primaries but for the one of 2800, the same secondaries, and grenades but no EQUIPMENT; in the first place of the rifle no BDAFA959 | confirmed for primaries, secondaries and the class of equipment; attachments one-off; what makes the difference unknown |
| Select puts back what the mission gives | confirmed for the player's primary and its attachments |
| A refresh while `valve_DoNotResetArmory` is 0 resets that character to what the mission gives: Select does it, and the lobby when it is entered. The movies set it to 1 afterwards | static for what movies do; that it resets is likely |
| Yes is not the answer at first. With too little, both confirming and going back say so and lead nowhere until the item is changed, so nobody leaves with what was not bought | one-off |
| The slot's cost is a text with the number, and a space before it where it is too much | one-off, 4 items |
| **More info** shows the chosen item's title and description by the names at 0C and 4C of its WEAP record ([weapons.md](weapons.md)), its status Available (2EE2B10F) or Locked (23094FAC), and its fire modes Single (53E23BB6), Burst (DEC14B54) and Auto (04BFA39A) by parameter 14 ([weapons.md](weapons.md)), joined by ", ". The movie reads them from `armory_currentItemName`, `armory_currentItemDesc`, `armory_currentItemStatus` and `armory_currentItemFireModes` | the description's name one-off, by a read watch; the rest seen for two items, static for the variables |
| On opening it, the movie calls `armory_Attach3DNode` with the slot's number and `3DNodeHelp`, and on closing it again with the slot's own node, such as `3DNodePrim`; the words may come in the call's name. Only the chosen item is drawn then, larger, turning at 1 radian a second, its middle at (357.2, 108.1) of the screen for the primary, (347.0, 108.1) the secondary, (357.0, 108.1) the first equipment | the calls static, from the movie; the places one-off; the other slots' not measured |
| Right and left call `armory_UpdateArmory` with the direction 1 or 0 and change the slot at once; leaving goes on with what is there. Where `armory_status` of the slot is `armory_lockedString`, and the cost above 0, confirming asks if `game_playerCE` is enough, and yes is the event `armory_Confirm` with the slot's number; else it says that it is not enough | static, read from the movie |
| In RAM, while the menus are there, the equity is at 08D185F4 (24 bits) and the influence at 08D185F8, signed: 270 and 5 after the first mission, 3205 and 315 nine missions on. What is said of the influence changes at 0, 200, 400 and 600 (five words) | confirmed, the numbers after missions one-off |
| **Buying**: with enough, yes to the question takes the cost off the equity and the item is the player's: it costs nothing any more. With one less nothing is bought | confirmed for one primary |
| What was bought stays so after leaving the mission's lobby and coming back, but the loadout is the default one again | one-off |
| "Locked" is said of equipment that costs something and was not bought; bought, it is gone | one-off, one item |
| Whether what was bought is kept with the profile and after a mission | not measured; a text of the disc speaks of all such weapons as unlocked for good, so likely |
| **Air strikes**: in their place, after Cross, up makes it one more and down one less, from 0 to 3, and at once takes or gives back 200, also for the one that was there; nothing is asked. With less than 200 there is no more. Supply drops the same, from 0 to 1, for 100. Select leaves them | confirmed |
| They stay after leaving the lobby and coming back | one-off, with 0 and with 3 |
| The numbers are in RAM at 08D187BC (strikes) and 08D187C4 (drops), in missions too | the first by its values 0 to 3, the second by its value 1: one-off |
| A mission begins with the number that was bought: 3 of 3 through the binoculars | one-off |
| **After a mission**: lost, or left by the pause menu, the number is what it was, also when one was called; won, it is what was not called | lost and left one-off, each with and without a call; won one-off: 3 written into the word, one of the one in the mission called, 0 afterwards. Without a call none was run |
| What the texts of an air strike and a supply drop say they cost is word 4 of their records (E1856357, D5C21B52) | static, as shown |

**The supply drop's armory**, in the second mission (POPPY_FIELD_SP), a drop called through the binoculars at 37.8 from its start; one run each, pictures
and the movies drawn (`.harness` probe; the state `ui-drop.ppst`):

| Finding | Confidence |
|---|---|
| When the crate is down the movie 55376E21 of `FLASH.ZDB`, the lobby's armory, is drawn alone over the picture, with command equity and influence above, the player's slots with their models, and no row of strikes and drops | one-off |
| Cross, right and Cross changed the primary from the M16A2 to the M4A1 for nothing, and its two attachments became empty, as in the lobby | one-off |
| Circle draws the popup 8737774D over it: "Do you wish to leave the supply drop?", with No chosen; left and Cross on Yes go back to the mission | one-off |
| Then the player has what was chosen: on the wheel the M4A1 with 30/270, a full load, without attachments | one-off |
| What it costs to choose what is not bought, and whether the rounds of what stays are filled up | not measured |
| The question is not the armory movie's own: none of its code asks it, and its text, 6B7C3C9A, is named by no movie, so the program asks it | static |

In the engine the HUD plays that movie over the picture while the drop is open, answered for the player's loadout (`apps::DropPage`), with `valve_sectionFocus` at 1
as the lobby sets it; it offers only what costs nothing or was bought, as choosing the rest was not measured, and buys nothing. Circle where nothing is being chosen
(`valve_ArmoryAvailable` at 1) asks the question with the popup, and Yes leaves: the player then has the new loadout with full loads (`sim::rearm`), the body as it was.
It is given the armory's own texts as the lobby is, which its code compares with: without them the buttons' line said Confirm Selection.

**In the engine** the player chooses by these rules, and buys (seen in the real movies; `tests/armory_test.cpp`). Rocket launchers are offered in the places of equipment, as the game does, since a mission fires them; one at most, as a mission here fires only the first (ours). Left out, as a mission here does nothing with it: grenade launchers on rifles, what is laid, the class of the laser, the thermal scope, the two of the third
list, and a third sort of grenade or one thing twice, because a mission here has two places for grenades and one for a medkit, whose buttons are those of the sort and not of the place. What a teammate takes cannot be
chosen. Air strikes and supply drops are bought and spent as above (`armory_maTotal2` and `armory_maCost2` are the drops'); that drops come back after a mission as strikes do was not measured, and is ours. After a mission that is played again or made up, which were not measured, as after another. After buying, the button's word stays that of buying, where the game says confirm. What was bought is kept with the campaign; what is worn is for one mission. More info is shown as above; for slots whose place on it was not measured, no model is drawn.

## After a mission

Read from the disc's scripts and movies; the engine goes through it with them, and nothing of it was compared with PPSSPP.

| Finding | Confidence |
|---|---|
| The menus' script that starts by itself looks at `ui_mission_over`: 0 opens the movie 5461F82D, 4 the campaign's lobby, anything else the movie 00E0DAB1, what a mission came to | likely |
| That movie calls 1 a success. If `gv_MissionType` is 1 and `MissionRedeploy` 0 it starts the script `ga_MissionUnlockLogic`, and goes on to the campaign's lobby or, after some missions, to a film | likely |
| The script finds the mission by `gv_MissionNum`, its name's digit and the place of its letter: 11 for P1a, 23 for P2c. It sets that one to 2 if it was 1, and others to 1 | the numbers and that it sets each of the 14 to 2 confirmed, static; the rest likely |
| With the first mission won in the engine, P1a is 2 and P2a, P2b and P2c are 1 | one-off, in the engine |
| `ui_mission_over` is **2 after a mission that is lost and 4 after one left by the pause menu** (which asks first, with No chosen). `MissionRedeploy` stays 0, `gv_MissionNum` 21 for P2a. Restarting leaves it 0 and the level in memory | confirmed, `watch_ui_over.py` |
| After a loss the movie 00E0DAB1 shows the results with the worst grade, as the game does (seen in pictures of both); then the campaign's lobby, with the mission still to be played | one-off, in the engine |
| After a win the page shows the 17 `uivar_Stat` variables ([gameplay-stats.md](gameplay-stats.md)): counts as numbers, `uivar_StatCrosstalkObjectivesComplete` as done and all with a slash (0/1), the five grades as letters. Its row Bonus Objectives is likely `uivar_StatHiddenObjectivesComplete`, the one name left | one-off, the texts of the page in PPSSPP from a state of the first mission's end |

**In the engine** a won mission hands back, with its equity, what the page shows: the counters and grades of `sim::Tally` ([gameplay-stats.md](gameplay-stats.md)), and how many primary,
secondary and bonus objectives are done (a failed one not, ours). The menus give them to the page by those names. Rocket and grenade kills, enemies captured and crosstalk
objectives are 0 and 0/0, as they are not counted (ours). `disc_story course` prints what the page would show after each mission's course; for the first mission (MOUNTAIN_SP)
that is 5 primary objectives and nothing else counted, grades 50, 100, 90, 70 and 75, where the game's page after its run of that mission said the same but a
stealth grade of C (likely 47, by what 76C counts, which the engine does not). `socom_menu --over STEP:won --result FILE` draws the page with those numbers, laid out
as the game's (by eye, one picture each); no mission was played by hand to it.

**Playing again.** With the map's script replaced by one that sets all 14 to 2 (as above), in pictures of the game (one-off): a place on the map then offers another mission, under Dynamic
Mission, with a name and a command equity of its own, which is one of those that are made up as they come. The engine starts one too, of `DYNAMIC.ZDB` ([gameplay-missions.md](gameplay-missions.md#dynamic-missions)). The missions of the story are in the lobby's page Mission Redeploy (649B7B04): a list of
the 14, in the order of their places; below a name its overview; then five buttons for the difficulty; then the mission's own lobby, with no command equity.

| Finding | Confidence |
|---|---|
| The page asks `game_RegisterList` with ListMission and how many rows, `ListMission_ResetSelection`, and reads `ListMission_Count` and `_Name_1` to `_Name_9` | confirmed, static |
| It only reads `ListMission_NextSelection` and `_PreviousSelection`, when a button is pressed, and keeps what it gets: so reading moves, and gives the row | likely |
| `ListMission_AbsoluteSelection` is the mission's place on the map and one: the movie compares it with 10 and 14, for P6a and P8a, whose places are 9 and 13. With fewer than 14 in the list it could be the row of the list instead | likely; guess |
| It sets `valve_MissionRedeploy` to 1, and `valve_ai_difficulty` to 0, 3, 6 or 7 | confirmed, static |
| What `MissionInfo_LastDifficulty` is | not looked into; the engine gives none |

**A made-up mission on the map** (all 14 set to 2 by the map's script replaced, as above; `.harness` probes, texts read from the draws, one-off at three places): the place is drawn in
the colour of Dynamic Mission, and the page says of it:

| Finding | Confidence |
|---|---|
| Its name is the title of a primary objective of the place's `DYNAMIC.ZDB` MSNd: "Neutralize Leader" (where Shift Change was), "Sabotage Missiles" (Dark Heart's), "Rescue Hostages" (Border Town's) | the last by its text, whose key is word 0C of the objective's record ([gameplay-missions.md](gameplay-missions.md)); the others one-off by name |
| Its overview is that objective's description, word 18 of the record, after a dash: "-Rescue all hostages." | one-off |
| Its terrain is that of the place's mission of the story (Derelict Urban, Urban, Dry Riverbed) | one-off, three |
| Its command equity is its own: 200, 240 and 140, where the missions of the story there have 430, 875 and 520. Rescue's record earns 20 | seen; what it adds up is not known |
| In its lobby the title is that name, Mission Details that overview, with the same terrain and equity, and the briefing shows the same line | one-off |
| Its lobby's picture is that of the story's mission at the place (Border Town's, by eye) | one-off |
| The equity that the map gives a mission of the story is in no word of the MINl entry. It is the sum of what all its objectives and tasks earn in its MSNd for 5 of 13 (Dark Heart 875, Steel Trap 560, Force Multiplier 450, Unacceptable Losses 425, Dragon's Den 415), and 10 to 80 more than the game's for the others (Eagle's Nest 450 for 430); neither the most of each set of tasks nor as many as an objective needs fits all. So what it adds up is not known | the game's numbers one-off, a picture each; the sums static, from `socom_mission decompile`; which mission is at which place by its name |
| While its lobby is open, no record of its objectives is in RAM (their title keys are found only in the table of texts), so the menus name it before the mission is loaded | one-off |

**In the engine** the menus read each place's `DYNAMIC.ZDB` beside its story (`assets::loadOffers`) and make the mission up there as it will be played (`sim::makeUp`), by a seed of the place and
how many made-up missions were started before, so that the next one is another (ours: what the game goes by is not known). The map and the lobby give its name, overview (also as the briefing),
and terrain as above; with two primary objectives the name is the first's and the overview has a line for each (ours, not seen). The lobby's picture is the story mission's there. No equity, as for the story's missions on the map. Seen in the engine's pictures of the map and the lobby after the first mission was won.

**What stays.** The 307 variables of the VALV entry of `GLOBAL.ZDB` have the tags 09 (169), 0B (121) and 8B (17). Those that have to be there the next time have 0B (`gv_Sidekick`, `ai_difficulty`, `HaveSeenIntroMovie`, options), and
passing ones 09 (`vMenuIdx`, `FlashWait`, `ui_mission_over`), so bit 1 is likely that a variable is kept with the profile (guess for the rest; the memory card was not looked at).

What was earned is below. **`MissionInfo_earnedLI` is a word** of the table, by the influence the mission earned (likely: the limits were read from the program in RAM, and two
values seen agree with them: 0 gave No Change, PPSSPP, and 45 an increase, mission 3, one-off each):

| Earned | Word |
|---|---|
| under -49 | 4F0A371F, Catastrophic Decrease |
| -49 to -21 | 7638F626, Major Decrease |
| -20 to -1 | 40D0E5B0, Slight Decrease |
| 0 | B716FD38, No Change |
| 1 to 20 | 1E959D0D, Slight Increase |
| 21 to 50 | C1467DE9, Major Increase |
| over 50 | 708248FB, Significant Increase |

The engine gives it after a mission that is won, and nothing after one that is lost or played again. The page also asks for 17 statistics, `uivar_Stat` with AccuracyPct,
CrosstalkObjectivesComplete, EnemiesCaptured, HiddenObjectivesComplete, ObjectivesPct, OverallPct, PlayerCQBKills, PlayerHeadShots, PlayerStealthCQBKills,
PrimaryObjectivesComplete, RocketGrenadeShots, SecondaryObjectivesComplete, StealthKills, StealthPct, TCMUsage, TeamworkPct and TotalKills (static), shown as knife,
CQB and stealth kills, head shots, rocket and grenade kills, enemies captured, team commands, the four kinds of objectives and four grades with a final one (a picture of
PPSSPP's page, one-off). How the game counts them and grades is not known; the engine leaves them empty.

## Command equity

**What a mission earns** is in its variable D68ACFE2 while it goes on, and is added to the player's when it is won:

| Finding | Confidence |
|---|---|
| When a task is done, the low half of its word 00, and of its word 44 for a task of kind 2 or 3, which is what its person is worth ([gameplay-missions.md](gameplay-missions.md)); when an objective is, the low half of its word 80 | confirmed: `watch_ui_equity.py` reads the variable and all others at each claim of the scripts that play missions 2 (23 of 23 points in time), 3 (14 of 14, without the hostages that a script sets), 4 (15), 6 (23) and 7 (26), and that the player's totals rise by it. In the thirteenth the totals do (580 and 140) and 34 of 35 points in time: at one an objective is done and its 60 not counted yet (why was not looked at). **Corrected**: that each person restrained gives 5, whoever they are, which was said here as confirmed; in missions 7 and 13 it does not fit |
| An objective that a script sets by itself gives nothing: the hostages of mission 3 | likely, one case |
| **Local influence** is earned by the high halves of the same three words, signed, and is in the variable 58A49F06 meanwhile | confirmed, the same runs |
| One that fails gives nothing more | one-off |
| The player's total rose by just that: 280, 265, 320 and 395 in missions 2 to 5 | confirmed for these four, between states at the starts of missions |
| A mission that is lost keeps the total: with 135 written into the variable it stayed 270 | one-off |
| Played again, there is none: its lobby says N/A | likely |

In the engine, at the end of `disc_story course` (one run, one-off): 270, 265 and 320 in missions 1, 3 and 4, as the game; 275 in the second, where the game's run had 280, and 305 in the fifth against 395. What the courses do is not all
that those runs did: in the fifth three objectives are not compared, two of them worth 60 and 50 and the third nothing, and 5 is one thing more that was found. So those two neither agree nor contradict (what makes up the difference was not looked at).

In the course it earns an influence of 5, 45, 40, 65 and 140 in missions 1, 3, 4, 7 and 13, the same as the game's runs did (one-off).

**What the map and lobby tell of a mission:**


`MissionInfo_totalCE` was read for 13 missions (one-off, in the recording of "missions"). The sum of the objectives' points (low half of 80) and of the tasks' (low half of 00), where of the
tasks of one set of kind 5 or 6 one counts, is the number shown in 9 of 13. The others differ by 5 to 15 either way (P2a -15, P2c +5, P3a +10, P7d -10, shown less summed); sums of other words
of objectives or tasks fit fewer. They have several groups of alternative places for an item (tasks with the same hash at 80), but so has P7c, which fits. **So the rule is unknown** (guess: how many items
there are). The engine leaves the field empty.

Not looked into: what is told of missions that are played again (status 2).

[ui-scripts.md](ui-scripts.md) says that where the texts come from is unknown, and that moving on the map was seen with one mission only: this file and "missions" answer both.
