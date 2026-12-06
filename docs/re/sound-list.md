# The list of sounds (ZSND) and streams

FTB2. `GLOBAL.ZDB` has one ZSND entry, `sounds.rdr` ([zdb.md](zdb.md)). Static: `tools/re/check_sound_list.py`. Little-endian.

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Number of sounds, 7,413 | confirmed |
| 04-40 | Offsets of 16 further tables | confirmed inside; contents unknown |
| 44, 48 | Offset and number of the settings, 20 bytes each | confirmed |
| 4C | Offset of one offset per sound, ascending | confirmed |

A sound:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | One value for each of six kinds | confirmed; the kinds below |
| 04 | CRC-32 of its name, as all names of the game's files ([animsets.md](animsets.md)). Ascending | confirmed for 524 names that are in the banks |
| 08 | Of a stream: CRC-32 of its file's name in VAGSTORE or VAGS_ENG | confirmed, 5,162 of 5,784 |
| 0C | Of 321 streams: the text of what is said, by its hash in the table of texts; else 0 | confirmed, static |
| 10 | Offset of its settings | confirmed |

Kinds, by their first word: a sound of a bank (771, 912A28), a stream (5,778, 913148, and 6, 9130A0), a choice of others (730, 913840), 99 of three
voices (9135F0), which begin as a choice does, with three sounds, and end with the same three hashes that are no known names, and 29 sequences (9133D8): two steps of 12 bytes at 34, each the offset of a
sound or 0, and a time in seconds of silence (static one-off: 12 are 16 s and a choice, 17 a choice and 30 s; the 16 s confirmed live). A choice has at 24 and 28 the begin and end of a list of offsets of sounds, all in the table, and at 34 as many
weights that add up to 1 (confirmed one-off, all 730). 622 streams name a file that no archive has.

Settings have two **distances** at 2 and 4: as loud as it is up to the near one, not played from the far one on, and between them 1 less the part of the way, squared (confirmed live,
`watch_sound.py distance`: a shot at a wall with five pairs of distances gives the same place, 146 to 154 away, within what the steps of volume allow). The pan is by the direction, a sound behind
as one in front (likely). Byte 9 is 20 for the streams `645_` and `UIJUKE`, 60 for the sound of a mission's scenes, and 30 to 36 for speech (names one-off). Seen at the first mission's start with the music's
option at 85: 5C5C of 8000 for 20, and 7FFC for 60 and 30 to 36, whose options are 100 (one-off, the third mission's music too). Which of the two others counts for scenes is a guess. Other bytes are unknown.

**Words.** What has a text (0C) shows it as it begins, in the box at the top of [the HUD](ui-hud.md#messages), also in scenes. Byte 7 of its settings, 3 for all other streams and 1 to 14 for those, is how many seconds:
10 and 2 of the first mission's scene, as counted down in RAM (likely; a program of ours that had one said by command 98 and by 21, one-off).
What is said by 98 waits until what was said before is over: a line after one of 2.63 s showed its text at 2.65 s (one-off). In that scene two begin in one step by 21, and the second text came some 9.2 s later, where the
first stream is 10.4 s; the engine has it at 10.4.

**Streams** are RIFF files in ATRAC3plus (format FFFE), 44,100 Hz, 5,628 of 5,633 with 376-byte frames of 2048 samples. Together 11.6 hours. `fact` has the number of samples and
those at the start that are not heard (likely); four have a `smpl` chunk with a loop. Entries named `padding` are none. `645_261`, `_262` and `_263` are damaged on the disc, the first with a byte too
many, as from a conversion of line ends. The first 12 frames of all others decode (`disc_sounds`).

## Who asks

**Scripts**, with command 21 ([ui-scripts.md](ui-scripts.md)): the second operand is a symbol that is the name of one in the list in 9,416 of 9,896 (one-off). In the first: 100 ends it rather than begins;
2 is at an object, the fifth operand's (FA for the script's own), 4 at the place of operands six to eight, 8 where the effect is (likely, by which of them have what). 80 begins it (likely: the rest
without 100, as 80200 with a time after one that began, change what plays, if at all). Others, as 200 and 800, are unknown. In the menus the script 028785FD plays `645_001`, which is what RAM holds of VAGSTORE in three states of menus (confirmed one-off, 3,198 pieces of 64 bytes). 44 with
`FadeAllSounds` is in the scripts `StopStreamingMusic` and `ForceQuitStreamingMusic`, before waits of a second (read). Movies name sounds with `sound_Play`.

**Weapons**, as effects ([effects.md](effects.md)) whose name is a sound: sort 149 is the player's own shot, 14A others' in three rings of distance (0 to 100, 300 and 600), 144 with a suppressor,
200 a grenade on a material (the names say so; static that all of 149 and 14A are sounds. Live, one: the suppressed rifle of the second mission plays the sample of its 144). 3C of a weapon's
parameters is its reloading (36 of 53 name a sound). Scripts of impacts and blasts begin with 21.

**Materials**: MATL records have sounds at 4 to 14: running, sneaking, crawling, jumping and falling on it, by their names (static: 109, nowhere else).

**Seeing a sound of a bank begin**: the game mixes its samples itself, but as it begins a sound it reads the sound's record of 12 bytes in the bank's block, which is in RAM as it is in the file but for its pointers
(found by `SBlk` and the block's name and counts). A watch on reads of the records names what plays; one sound is read some times within 0.1 s (`tools/harness/watch_sound_steps.py`).

| Finding | Confidence |
|---|---|
| **Steps go by time**: running, a step every 0.30 s whatever the speed (19 steps, the distance between them 6 to 26), crouched as often; crawling every 0.77 to 0.78 s | confirmed, `watch_sound_steps.py` 4 of 4 claims, the fifth mission, the teammate asleep |
| A step is the material's sound, often with `.PACK` (of what one carries), sometimes with the sneaking one too; going down to the ground has steps of its own | one-off |
| While one walks the level's bank plays `~PLANE_DIST` and `~PLANE_BY` now and then, which no script names | one-off |
| **Landing is the material's jumping sound** (at 10 of its MATL record; `.DIRT_JUMP` on dirt), with `.PACK`, once, as the player comes down from 8, 15, 30 and 60 above the ground; from 3, nothing; the falling sound (at 14) was not heard | confirmed, `watch_sound_steps.py` 4 of 4 claims |
| From 120 the player comes down with health 0.01 and `.BONE_BRK_1`, without the jumping sound | one-off |
| **The foliage sound is not on the disc**: each level's `FoliageSound` names `.MOVING_THRU_FO`, which no bank has as a name and no list or bank table has as a hash (all 41 banks, GLOBAL.ZDB); the nearest is `~LEAVES` | static |
| Grenades: of two throws of the second mission one was heard as `.GREN_STONE` some 0.8 s after it left the hand, once, the other as nothing of the level's bank; the engine plays the material's sound at each bounce, which is not settled | one-off, two |
| Who goes down to the ground at a throw (the teammate) is heard as `.JUMP_TO_PRONE`, then the material's jumping sound | one-off |
| The level's `~PLANE_DIST` and `~PLANE_BY` repeat themselves by their grains (loops with waits); no file names them by name or hash, and the ambient loop's grains do not start them. Flag 8000 of their records is not what starts them: echoes and distant gunfire of the effects' bank have it too | static; what starts them unknown |

In the engine landing on the ground is heard as the material's jumping sound (the falling one before), and one that costs health as `.BONE_BRK_1` in its place (ours beyond the one run); a step is heard every 0.30 s of moving, or 0.78 s crawling, and its material's sound alone (ours: without `.PACK` and the sneaking one, and from the first moment of moving).

**Banks**: a BANK entry has their number at 10 (up to 4) and names every 28 bytes from 14 on: effects, speech, HUD and the level's (static, 542). Some name no file. The menus' is `UI`, which is
what is in RAM there (confirmed one-off).

**Sounds of banks by their places**: the table at 8 of the list begins and ends (0 and 4) a list of offsets, one for each of 38 banks. One has the same two words for its sounds and at 10 the hash of
the bank's name; a sound is 16 bytes: its hash, 0, the bank's, and its place in the bank. 2,658 of 2,888 sounds of banks that have names are at that place (one-off; what the others are is not known). That
gives the sounds of `P1A_CHAR` (16), which has no file. All 27 missions' BANK entries name it, and the disc has `P1A_B`, `_L` and `_W` beside it, of nearly one size and with sounds
by their places only (static). **It is the chosen teammate's file**: with Wraith, Bronco or Lonestar chosen on the team screen (`gv_Sidekick` 1, 2, 0), the mission holds `P1A_W`, `_B` or
`_L` in RAM and none of the other two (confirmed, `tools/harness/watch_sound_teammate.py`, 3 of 3). In the engine a mission loads the file of the teammate it was given (`apps::bankFile`);
until 2026-12-06 it was always `P1A_W`, so the teammate spoke as Wraith whoever was chosen (a player's report).

**What people say** is in their record of CHAR ([characters.md](characters.md)), 86 hashes from 14 to 16C, by the number of what happens (static one-off, 294 characters: every one is of the list or 0;
85 of the player's side have 45 of them, the others 21 or fewer). In RAM the 86 places of those sounds follow from 16C on. `tools/harness/watch_sound_voices.py` watches each request in the second mission, whether
it is heard or not.

| Number | When | Confidence |
|---|---|---|
| 44 | Someone is hurt, the player's teammate too | confirmed |
| 46 | Someone dies of a shot; the same sound as 44 for all in the second mission. 47 and 48 are other deaths | confirmed for 46; others read |
| 14 | By the teammate, after an enemy is killed by a shot | confirmed |
| 52 | By the teammate, as it fires | confirmed |
| 16 to 23 | By the teammate of an enemy that it has come to see, by the direction from the player: 16 is towards -z, 18 towards +x, 20 towards +z | confirmed for the directions; that it is from the player is read |
| 15, 49 | The same for an enemy in some areas, and for what is no person. An enemy says 49 of whom it has seen. Each is told of once by a team | 49 of enemies confirmed, the rest read |
| 57, 78 | What someone makes of what they notice rises, and falls again, one time in four | 57 one-off; read |
| 12, 40 | The teammate's answers: to moving to the crosshairs 12, to covering 40. To fire at will, hold fire, follow and hold position 81 to 84, for which there are no files | confirmed for the first two; 81 to 84 one-off |
| 41 | By who throws, and by the teammate told to | likely |
| 63 | By who is restrained, 0.35 to 0.7 s after Square, before they lie down; a press that restrains nobody brings nothing (`tools/harness/watch_sound_restrained.py`, 3 of 3 claims, four villagers of the second mission; a press may take another, nearer one). In the engine: as the player begins to restrain someone | confirmed |
| 62, 77 | Heard about an armed man of the fourth mission whom the player tried to restrain, struck down and got up again: 77 1.1 s after he was up; when 62 comes was not settled | one-off |
| 75 | By who is healed, with 44 in the same moment, as Square is let go (`tools/harness/watch_sound_healed.py`, 3 of 3 claims, two hostages of the eighth mission; who by the word at D0 of their object, which is the a0 of the request). In the engine: by anyone who was dead and is alive again, the teammate too, without the 44, as which of the two is heard is not known (ours) | confirmed |
| 71 | By the teammate, sent to the crosshairs, when it is there: within 0.8 s of coming to a stop, after 12 (`tools/harness/watch_sound_arrived.py`, 3 of 3 claims, the fifth mission). Every request is caught where the program asks for a voice, 089F173C, with the number in a1. In the engine: when its going there ends within 20 of the place, and not when another order ends it (ours) | confirmed |
| 59 | By an enemy that is shot at | one-off, two |
| 3, 5, 6, 11, 13, 24, 29 to 32, 36, 43, 53 to 56, 58, 60, 61, 68 to 70, 72 to 74, 76, 79, 80, 85 | Unknown. Not heard in 30 s without anything happening, nor when the player or the teammate were hurt or fell by their health being set, nor when reloading or after orders of the team menu's rows (81 to 84); nor as the player's magazine ran out, with spares and without (the player says nothing then), nor in 25 s after enemies of the sixth, eighth and eleventh missions noticed the player 40 away, where only 14, 15, 49, 57 and 59 were heard | one-off | |

Nobody says the same again for a while, whoever said it: 15 s for 14, 20 s for 15 to 23 and 49, 1.25 s for 44, 1.5 s for 46, 45 s for 52, 10 s for 57 and 78, none for 12 and 40
(the table confirmed, that it is that: read). The player's pain is the first sound of the bank of characters, 4EDC31B0, which is in no character's list (one-off, at each hit of some seconds under fire).

The music is played at 5C5C of 8000 while its option is at 85: 85 squared is 7225, and 5C5C 7216 (confirmed one-off).

## Ambience

Static, read: no checker yet.

| Finding | Confidence |
|---|---|
| GLOBAL.ZDB has an entry `_ambientpallete.rdr` of type APAL: records of 24 bytes, the hash of a sound, 0, another hash, 0, 0, a float (0.05 to 0.35). 27 are filled: `~OUTDOOR_AMB`, `~INDOOR_AMB` (twice), `~DIST_BATTLE`, `~OFFICE_AMB`, `~WRHSE_AMB`, `~CLIFF_AMB`, `~VILLAGE_AMB`, `~POPFIELD_AMB`, `~HANGAR_AMB`, `~MOUNTAIN_AMB`, `~WIND_AMB`, `~DAM_AMB`, `~CAVE_AMB` and others of rooms; then empty ones | read |
| Those sounds are in the banks whose names begin with `A_` (the level's, as `A_P3A`, loaded as `P3A`), with the level's loops of its own (`~PLANE_BY`, `~ALARM`) and `~HEART_SLOW`, `_MED`, `_FAST` | read; the bank in RAM one-off |
| No script names a sound of the palette; loops of a mission's own things (generators, waterfalls, a turbine) are named by its scripts | static, all ZDB files of the 14 missions |
| **One record of the palette is on at a time**: in RAM the palette's fifth word holds an object of the loop that plays, and is 0 in the others. At the starts of all 14 missions one is on: the mountain's at the dam and the fort, the outdoor one at the twelve others | confirmed, `tools/harness/watch_sound_ambience.py`, 3 of 3 claims |
| **It goes with the floor**: the record that is on is the one whose number the polygon under the player's feet has in the top five bits of its word 0C ([gameplay-collision.md](gameplay-collision.md)), counting the palette's records from its first word on: 1 is `~OUTDOOR_AMB`, 5 `~WRHSE_AMB`, 15 `~HANGAR_AMB`, 16 `~MOUNTAIN_AMB`. 13 of 13 places of the dam with a number, of two numbers | confirmed, `tools/harness/watch_sound_ambience.py`, 5 of 5 claims |
| A floor of 0 keeps the loop that was on | one-off, a roofed place of the dam |
| How it was found: watched writes to the palette in RAM as the player was put into a building; the code that writes asks, in each frame, an object of the player's surroundings for the number, which is read from that polygon | one-off |
| Numbers in the levels' polygons (statically): the airport 1, 4 and 15; the dam 5, 11, 16 and 25; the fort 16 and 19; the mountain 1, 6 and 8 | static |
| What the second hash is, what the float of a record does, and when the heartbeats play | unknown |

In the engine the loop of the floor under the player plays where it comes from nowhere, as loud as its bank has it (ours), from the start and again after loading; another
floor's ends it and begins its own, and a floor of 0 or one whose record has no sound keeps it.
| Each level's parameters have `reverb` with `indoor` and `outdoor`, each `Depth` and `Seconds`, and `FoliageSound` = `.MOVING_THRU_FO` | read |
| The game calls none of the PSP's sound library's voice functions in a mission (sceSasSetVoice, sceSasCore: no call in 20 s and in 2 s): it mixes its samples itself, so where one starts is not yet watched | one-off |

## Music of missions

A BANK entry has at 8 the offset of two counts and a word, and then 12 bytes each: the hash of a sequence, 0, and 1.0 (static one-off, all 166 such entries: 139 have none, the others 1 or 2 and then 1 to 3).
`tools/harness/watch_sound_music.py`, in the second mission with the player standing still:

| Finding | Confidence |
|---|---|
| The first group plays where nothing happens: 16 s of silence, a track, and so on, one at a time | confirmed |
| Each time one of the group is picked by chance. The one that was picked is then ten times less likely | confirmed for the numbers in RAM, the rest read from them |
| The second group is picked from in a fight, and the first begins anew after it | one-off: its numbers in RAM changed as the teammate fought; what of it was heard was not told apart |
| **A fight** begins when 4 A + B is 9 or more, A being those awake who fight someone of the player's side, B others within 500 of the player who are awake and have noticed something (by a level of 2 or more, or a flag). The music turns to the second group at once | confirmed, `watch_sound_fight.py` (3 of 3): three began to fight the player put beside them, and A was 3 in the step the music turned |
| It goes on while A is more than 0, and ends 10 s after neither holds | confirmed, the same: 10.05 s |
| Who A and B are taken from is a list of the player's, whose members were not looked at; the counts are of awake people who are no friends, unless the game lets everyone fight | read |
| Whether the track before fades | unknown |

In the engine A is the number of enemies awake who fight the player's side, and B is 0, as its enemies either fight or have noticed nothing; the track before fades in a second, as elsewhere.

## Fireteam Bravo 1

FTB1 (UCUS-98615). `GLOBAL.ZDB` has one ZSND entry too, laid out otherwise. Static, `tools/re/check_sound_list.py` on the extracted disc, all claims below.

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Number of sounds, 6,402 | confirmed |
| 04-40 | Offsets of 16 further tables, all after the sounds' offsets | confirmed inside |
| 44 | One offset per sound, ascending; there is no table of settings | confirmed |

A sound is 48 bytes or more, and has its settings in it:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | One value for each of five kinds | confirmed; the kinds below |
| 04-0B | Bytes 0 to 7 of FTB2's settings: the near distance at 06, the far one at 08, byte 0B as FTB2's byte 7 | confirmed as laid out; the distances likely, as FTB2's (not heard) |
| 0C | CRC-32 of its name, ascending | confirmed, 347 of the 498 names in the banks |
| 10-13 | Bytes 8 to 11 of FTB2's settings; 11 is FTB2's byte 9: 20, or 30 to 35, for streams | confirmed as values; that they mean as FTB2's is likely |
| 14 | Of a stream: CRC-32 of its file's name in VAGSTORE | confirmed, 3,929 of 5,247 |
| 18 | Of 38 streams: the hash of a text; byte 0B is then 2 to 16, and 3 for all other streams. The hashes are in `AUX_STAT.ZDB`, whose LOCZ is not laid out here | confirmed as values; the text likely |

Kinds, by their first word: a sound of a bank (479, 85BDE8), a stream (5,243, 85C4B0, and 4, 85C408), a choice (668, 85C8D0) and 8 sequences (85C748). So all is as FTB2's 0C bytes further on but
the name and settings: a choice has at 30 and 34 the begin and end of a list of offsets of sounds, all in the table, and at 40 and 44 as many weights that add up to 1. A sequence has two steps of 12 bytes at 40,
each the offset of a sound or 0 and a time in seconds: four are 16 s of silence and a sound, four a sound and 30 s. There are no voices of three. The table at 8 holds the sounds of banks by their places as
in FTB2, for 51 banks: 2,439 sounds, 1,978 of them with a name of a bank. FTB1's archives of speech (`VAGS_*.ZAR`) are 4,096 bytes and hold nothing; VAGSTORE has 5,320 files.

A mission's BANK has a word more in its header than FTB2's: the first word is where the number of banks is, 14 (FTB2 10), and the names follow it; music is at the offset at 8 as in FTB2,
and its two sequences are the 16 s and 30 s ones above (static: all 180 BANK entries of FTB1 and 166 of FTB2). Its MATL names steps at 4 to 14 as FTB2's (96 sounds). Its characters are in the CHAR of
`GLOBAL.ZDB`, whose 252 types of 3C0 bytes name sounds from 10 to 12C, 72 words to FTB2's 86 (static); which word is which event is not known, nor where its weapons name the sound of reloading.

In the engine each game's profile hands over its reader of the list (`formats::SoundListReader`: `sounds-table` and `sounds-inline`), and `disc_sounds` lists 5,247 of FTB1's 5,320 files. A mission
of FTB1 has its banks, music and steps; its voices and reloading are not heard, and it says so (O48).
