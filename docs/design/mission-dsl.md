# A language for missions

Status: **approved by the user on 2026-11-29 with all recommendations (M-1 to M-9)**. Built: of step 1, ZANM (`tools/re/check_dsl_zanm.py`: R1 and the move test on all 241 entries) MSNd (`tools/re/check_dsl_msnd.py`, all 30) and AIMm (`tools/re/check_dsl_aimm.py`, all 135 that are read); the layouts are in section 3. Step 2: `src/dsl` reads a source and what it includes into forms (a line each, of words, numbers, hashes, records, texts, lists, tuples and blocks; a form goes on after a block that closes on its line) and checks every word against the names and the language's own words, with messages as section 5 shows them. The comment and hash rule: `#` and a space starts a comment, `#` and eight hexadecimal digits is a hash. Declaring a name that the names block lists is how it is given a meaning; any other name declared twice is an error. Step 3, first part: `src/dsl/zanm.*` reads and writes a ZANM entry as the checker does, and `src/dsl/scripts.*` writes its scripts as source and compiles them back on the entry as base: `disc_dsl IMAGE` finds all 241 entries the same, and all 167 with scripts the same through source (277,897 lines; it writes nothing). In that source IF, ELSEIF, ELSE and WHILE are blocks (`if { conditions } then { ... } elseif { ... } then { ... } else { ... }`, `while then { ... }` for ever), every other command is `op NUMBER flags FLAGS [WORDS]`, with its conditions as a block where it has them, and no word that the writer works out is written. Their one word and flags 2 are those of all 32,467 on FTB2. Step 4, scripts: `socom_mission decompile IMAGE FOLDER` writes a source for each entry of scripts of a mission's directory into your missions directory (6 for the first mission), and leaves one that is there; `check`, `compile` (into the set `mission-DIRECTORY-NAME` of the source's directory and name, whole or not at all, with `_compiled.txt`) and `play` (compiled apart, then `socom_play` with that set alone). Sources may grow: the ZANM writer passed the move test. Nothing is written into a git work tree but below `.harness/`, and a set the tool did not make is left alone. R3, one-off: the first mission's start moved 20 to the side in its insertion scripts' source, compiled, and `socom_play` began the player there; a source with a command added compiled and played. End to end, `tools/check_mission_play.py IMAGE` (run by hand, as it needs the disc and a GPU) decompiles the first mission, moves the start 20 to the side in its source, and has `socom_mission play` compile and play it without a window: the unchanged source starts the player where the disc does and the moved one 20 to the side (passes on FTB2). `socom_mission names IMAGE` finds true names of the scripts' symbols among the disc's strings, whole or between characters that no word has, into `disc.names` in the cache: 934 of the 5,474 different symbols, 818 of them words that a source can write (one-off, 34 s); names with a space are left out of the file. Decompiled with them, the 14 sources of the first and fourth missions compiled to the disc's bytes. VALV: a source is `variable NAME = VALUE`, with `tag T` where the tag is not 9 and `again` after the name of a variable that comes again in the list (12 do on FTB2); nothing of it comes from a base. `disc_dsl` finds all 32 entries the same through source, and `socom_mission` decompiles and compiles them beside the scripts. Texts: `text KEY "..."`, by the key's true name or its hash, compile into keys of the table of texts (overrides step 6), beside the entry a source is of; a source of texts alone needs no pin. One-off: the main lobby's CAMPAIGN, given another text in a source, was drawn so by `socom_menu`. `socom_mission play` ran once offscreen (90 frames, with the set alone). MSNd, a first form: every word of the entry as source, `head`, `after`, then `section N { record { words [...] at 0x48 [...] } }`, the vectors' places and sizes left out; `src/dsl/msnd.*` reads and writes it as the checker does, `disc_dsl` finds all 30 the same through source, and `socom_mission` decompiles and compiles them. Fields by name (step 5, in part): where [gameplay-missions.md](../re/gameplay-missions.md) knows a word, the record's words have `_` there and a line says it: of an objective `tasks (AT LEAST, MORE AT MOST)`, `state`, `doable` and `active` (variables), `rank primary|secondary|bonus [rest BITS]`, `earns (COMMAND EQUITY, INFLUENCE)`; of a task `earns`, `worth`, `type KIND rest BITS` and `node`; of an area `pick`; of a group `name`. A `_` without its line, or a line without its `_`, is an error. All 30 still the same through source. Your labels and guesses (section 4): `mine.names` in the data directory, lines `symbol #7A3F1C22 crane label` (or `true` and `guess`, which must be of their hash), and `guessed.names` beside `disc.names`, which `socom_mission names IMAGE --guesses FILE` writes from a list of names, one a line as `tools/re/name_clips.py` makes them: those whose CRC-32 is a hash the disc wants and does not name, marked `guess`. `decompile` names by yours first, then the disc's, then the guessed; a name that an earlier hash has is not given to another. A label is written with its hash in the `names` block (`crane = #7A3F1C22`) in the sources of scripts, starting values, missions and characters. Not run on the disc: no `mine.names` or `guessed.names` was made there. `names` looks for the hashes of these fields and of variables too (1,075 of 6,160 named; the variables of objectives are not among the disc's strings). AIMm likewise: `head`, `at 0x28 [...]` for the head's vectors, the tree as `tree at PLACE bytes N [...]`, `list`, then `map { words [...] at 0x50 [...] }`, the items of routes (84) and lines (C4) as `[[item] [its points], ...]`. The order of their data, which the writer follows, is that of all 135: the head's vectors 28, 38, 18, the tree, the list, then for each map its record and its vectors 20, 30, 40, 50, D4, 94, 64, C4, 84, each followed by its items' points; an empty vector is all zeros. `disc_dsl` finds all 135 the same through source. A map's vectors may grow; the head's may not while a tree follows them, so that it stays where it is. Not yet: an edit of a mission or its maps seen in the engine. CHAR: `tools/re/check_dsl_char.py` passes R1 and the move test on all 137 ([characters.md](../re/characters.md) *All of an entry*), and `src/dsl/characters.*` reads and writes them so; a source has `head`, a `character { words [...] carries [NAMES] at 0x32C [...] items [...] }` for each, with `room +N` where a vector has room beyond its end, then `gear`, `record`, `mounts` and `tail bytes N`. All 137 the same through source. One-off: the first mission's player given an SR-25 in place of the M16A2 in a source, compiled, had 20/40 rounds on the team page of `socom_play` in place of 30/270. `names` looks for what characters carry too, and `test` is never written as a name, as it stands for nothing. MINl (`src/dsl/minl.*`): a head, records of 38 bytes, and for each of a mission its intel and a whole MSNd whose places count from the list's start, which `readMsnd` and `writeMsnd` take a base for; the one entry and its 27 missions are written back the same; through the overrides a source's mission can take a place in it. UNIV: `light N toward (X, Y, Z) color (R, G, B)` for three lights, `ambient (R, G, B)` and `fog from START to END color (R, G, B) far FAR`, laid over the base's entry, whose other words nobody knows; floats are written with as few digits as read back the same. All 29 the same through source, and those words, cleared in the base, come back from the source. One-off: AIRPORT's fog made red from 20 to 200 in a source, compiled, was drawn so by `socom_play`. ACTN: `head [WORD]` (the word at 10, unknown) and `action [25 words]` for each record, as [actions.md](../re/actions.md) has them; all 55 the same through source. ZRDR (`src/dsl/zrdr.*`, [gameplay-zrdr.md](../re/gameplay-zrdr.md) *All of an entry*; `tools/re/check_dsl_zrdr.py` passes R1 and the move test on all 176): `head [14 words]`, then `tree TYPE { ... }` with a node to a line, a text in quotes, a whole number, a number with a point, or `{ }` for a list, and `as TYPE` after one whose type has flags; strings that no node names are `comment "..."` where they stand in the table, and an entry whose strings are not in the order of first use says them in `strings [...]`. All 176 the same through source; `socom_mission` decompiles and compiles them. Named commands (step 7, the start): PLACE (15) and TURN (16) whose first word is an object of the script, with 1 or 2 in its low half, are `place NAME at (X, Y, Z)` and `turn NAME to (X, Y, Z)` in radians, with `form 2` after where it is 2; the object is named by its symbol, where no other object of the script has it. `player` is the language's own word and the symbol of that name. 345 of the 2,460 PLACE and TURN commands on FTB2 are named so, 18 of each for the player; 9 name an object whose symbol another object has too, and the rest have first words that nobody knows: those stay `op` lines. All 167 entries with scripts still the same through source. `facing` in degrees is not offered: which way 0 is was not looked at, and a turn in degrees would not come back to the same bits. MSNd by name (step 5): sections 1 to 4 are `objectives`, `tasks`, `areas` and `groups`, of `objective { }`, `task { }`, `area { }` and `group { }` records; the others stay `section N { record { } }`. The vectors that are known have a name: of an objective `needs [[TASK ...], ...]`, the sets of task numbers, and `follows [VARIABLES]`, the objectives that come first; of a task `regions [...]` and `areas [...]`, by number; of an area `groups [[...], ...]`. A task's kind is a word: `script` (0), `kill` (1), `capture` (2), `restrain` (3), `collect` (5), `photograph` (6), `destroy` (7), `demolish` (8), `eliminate` (11), `reach` (12), as [gameplay-missions.md](../re/gameplay-missions.md) has them; a number where none fits. All 30 still the same through source. Records may be named (below). CHAR by name: a character's words have `_` at 00, 04 and 3B8, said by `name`, `model` and `concealment 0.5` (as [characters.md](../re/characters.md) has them, its name likely); its textures are `textures [(DRAWN, IN ITS PLACE), ...]`, its one name `team [SEAL]` (likely) and its gear `gear [0 1 2]` by number, beside `carries`. All 5,881 characters of the disc have their textures in pairs and a concealment that is a number; all 137 entries still the same through source. `names` looks for names, models, textures and teams too. A new character from another is `character like @N { ... }`. Growing (step 6, records): `task like @N { ... }`, and so `objective`, `area`, `group`, a `record` of another section and `character like @N { ... }`, add a record that is the Nth of its section above it (from @0), with what its lines change: a field's line sets its word, a vector's line replaces it, and `words [...]` all of them. New records go at the end, so the numbers of those before stay. `disc_dsl` grows every MSNd that has them by a task, an objective needing it, a group and an area of that group alone, and the engine's reader (`formats::parseMission`) finds them as written in 27 (the other 3 have none to copy); `tools/check_mission_play.py` plays the first mission so grown, and grown by a group and its area alone it has 63 people with seed 1 where the disc has 60 (`socom_play --picture` prints how many). New scripts: `script NAME like @M { symbols [...] sequence ... }`, after all of the base's, takes the record and lists of the base's script M, its own symbols and blocks from the source, and is named by NAME, which must be one of its symbols (the low byte of its record's first word says which, [story.md](../re/story.md)). A script's lists move with its symbols when they are more or fewer, byte for byte, also what looks like padding: the game sizes a list by where the next thing begins (the engine session: an entry that trimmed the last list of a script it did not change stopped the game, gameplay-re's working one with the lists whole played, one-off, likely). Code follows them at a multiple of 4, not 16, as in that working entry. As the tracks of things that move in the part after the entry's symbols keep their keys at a multiple of 16, a list of the entry's symbols that grows by other than four is filled up with symbols that nothing names. `disc_dsl` adds to each of the 167 entries with scripts one like its first, with one symbol more, its name, and the engine's reader (`formats::parseProgram`) finds it by that name in all 167; in `check_mission_play.py` the player's place moved into a new script like the one that had it, 40 to the side, and the player began there. New maps: `map like @N { ... }` adds a map like the Nth, with a copy of its box in the head's vector at 28 and its regions numbered for the new map (the low six bits of a region's number are its map; a region of a map whose number says another is an error). `disc_dsl` adds to each of the 135 entries a map like its first, and the engine's reader (`formats::parseRegions`) finds it with its box and as many regions as the first in all 135; the first mission so grown plays. Whether the game needs the new map in the tree, or more in the head's vectors at 18 and 38, is not known: this is for the engine until a run of the game (R4) says. Named records: an objective, task, area or group may have a name, `task onward like @0 { ... }`, which `needs`, a task's `areas` and an area's `groups` say in place of its number, before or after it is written, and `like` too (`objective second like leave { }`); a name that no record of its section has, or one twice, is an error. The decompiler writes numbers, as the disc's records have no names. `follows` may name an objective of the source, `follows [leave]`, which stands for its variable (state). A task's `regions` are said by the names the regions have in the maps (AIMm) of the same archive, in quotes, `regions ["yard"]`, where no other region of those maps has the name (12 letters at 10 of a region, [gameplay-ai.md](../re/gameplay-ai.md), likely); else by number. `disc_dsl` finds 31 tasks that name regions so, and all 30 entries still the same through source. Script commands by their words (step 7), where their words are of a form [gameplay-script.md](../re/gameplay-script.md) knows, else `op` lines: VALVE is `set NAME = VALUE` (and `+=`, `-=`, `*=`, `|=`) and, as a condition, `NAME == VALUE` (and `!=`, `>`, `<`, `>=`, `<=`, `has` for shares a bit), the value a number or another variable of the script, `own NAME` where it is of whom the script runs for; WAIT is `wait 1.5s`, `wait 10f`, `wait 2s plus up to 3s` (with `copy W`, the word the game keeps for itself) and `wait 2s form 10` for its second kind of seconds; WAIT_UNTIL `wait until every 10f { CONDITIONS }`; RANDOM_WEIGHT `chance 0.25`; EXPRESSION `and`, `or`, `not` on lines of their own among conditions (its parentheses stay `op`); OBJECT_ACTIVE_STATE `show NAME`, `hide NAME`, `show this` for the script itself; CALL_SEQUENCE and STOP_SEQUENCE `call sequence NAME`, `stop sequence NAME`; STOP_ANIMATION `stop NAME`; CALL_ANIMATION `call NAME`, with `and wait` for its flag 200 and `bits` and `with [W W W]` for the rest of its words, which are not known. `this` is the language's word and the symbol of that name. AI commands whose operands [gameplay-ai.md](../re/gameplay-ai.md) gives, with a character as a target, a symbol of the script or `self` for whom it runs for: PARAM `param 7 of NAME == 4` and `set param 2 of NAME = 0.5` (a number with a point is a float), SIGNAL `hold NAME` and `release NAME` (2 and 3; `words N` where it has other than 8), INREGION `NAME in region 0x...`, INSTATE `NAME in state 0x16`, INVIEW `NAME sees NAME`, and FALSE `false`. SOUND, as [sound-list.md](../re/sound-list.md) reads its flags (likely): `sound NAME` (80) and `stop sound NAME` (100), with `at this` or `at object N` (2, the fifth operand), `at (X, Y, Z)` (4) and `at effect` (8), and `bits B` for the flags nobody knows (200, 800 and others); where both or neither of 80 and 100 are set, or its other words are not zeros, it stays `op` (328 of 9,896). PARTICLE_SOURCE (1E, [effects.md](../re/effects.md)) is `particles { words [...] colors [(TIME, RED, GREEN, BLUE, ALPHA), ...] sizes [(TIME, FACTOR), ...] }`: its fixed operands, then the lists that follow them to its end, whose places (operands 51 and 52) the compiler works out; all 11,419 on the disc are so. What people say (98): `say [LINES] by NAME`, the lines being symbols of the script, with `and wait` (1), `anyhow` (4, said whether or not anyone is there) and `unusual` where it lacks 20, which all of the disc's have, as [gameplay-script.md](../re/gameplay-script.md) has them (1,394 of 2,021; the others have another form of their count). A text for whoever made the game (7E, [ui-scripts.md](../re/ui-scripts.md)): `note "TEXT"`, with `room N` for words of zeros after it (all 3,605). MESSAGE (3C, [story.md](../re/story.md), [ui-hud.md](../re/ui-hud.md)): `message "KEY" at bottom for 5s`, the key of its text in the table, `at top` for box 0 and `in box N` for the others (1,513 of 1,949; the others have other words). ANIMATE (90): `animate NAME with [ACTIONS] for 0.65s`, the actions by their names' hashes and the seconds the script waits, with `bits` where the word above the count is not 04040400 (all 1,177). GOTO (84): `go NAME to [(X, Z), ...] speed S` by cells, with `near` (8000) and `put` (10000), or `go NAME along ROUTE speed S` (20000), as [gameplay-script.md](../re/gameplay-script.md) has them (all 649). And: `align N` (01, words of zeros, by its name), `break` (31), `loop forever` and `loop N times` (10, a guess by its name), EXPRESSION's parentheses as `begin` and `end` lines, a map's mark `hide mark "NAME"` and `show mark "NAME"` (A9, [ui-hud.md](../re/ui-hud.md)), PLACE and TURN of what is no object of the script by its high half, `place object 0x02F9 at (X, Y, Z)` with `form N`, a MESSAGE's other words as `with [W W W]`, and the lines of `say` ended by a half word of zero. UI_COMMAND (44) `ask NAME` (with `with [...]` for what follows, which depends on the name), HUD_TIMER (3E) `timer KIND for 10s`, STATE (9A) `set state S of NAME` with `with [...]` or `zeros N` for the words after the target (`of nobody` where it has none); `with [W ...]` is words as they are, whose meaning is not known. OBJECT_MOTION_FROM_TO (19) in the form of doors ([actions.md](../re/actions.md)): `rotate this from (X, Y, Z, W) to (X, Y, Z, W) in 0.2s relative`, `mode M` for another way than 61 (359 of 531). OBJECT_MOTION_SI_SCRIPT (1D, [scenes.md](../re/scenes.md)): `follow tracks [(TRACK, OBJECT), ...]` (all 277). From gameplay-re's layouts in [effects.md](../re/effects.md): BLUR3D (24) `blur`, its seven zeros, which set nothing (all 756); FIRE_WEAPON (40) `fire WEAPON from object N toward (X, Y, Z) value V`, with `at object M`, `plus (X, Y, Z)` (flag 1), `around self` (flag 2), `bits` and `with [W]` for operand 3, which is not read (all 610). LIGHT (23, effects.md): `light { words [...] reach [(TIME, A, B), ...] colors [(8 numbers), ...] }`, its 16 operands and its keys, whose counts and places in operands 12 and 15 the compiler works out (all 486). From [gameplay-ai.md](../re/gameplay-ai.md): ai::MOVE (8C) `move character N to (X, Y, Z) of this short D level`, with `with [...]` for operands 4 to 6, which are not read (all 840); ai::SETANIMSTATE (96) `set stance NAME of character N` or `of WHO`, the stance a symbol of the script that the game looks up by its hash (gameplay-re), `set animation S` where its word is no symbol's number (all 419); ai::EVENT (80) `event KIND at (X, Y, Z) of this reach R for Ds`, `by character N` (all 246). OBJECT_OPACITY_FROM_TO (1C, [scenes.md](../re/scenes.md)): `fade this from 1 to 0 for 2s by -0.5`, or `fade object N`, the opacity at the start and end, the seconds and the change a second (not counted on the disc). Before it, of the 117,218 commands on FTB2, 111,284 were so written (94.9%); 5,934 stayed `op` lines: 18 OBJECT_MOTION (2,148), 1C (414) and less used ones. The script words stop here: OBJECT_MOTION and the rest are an open item (O35 of [open-items.md](../open-items.md)). All 167 entries with scripts still the same through source. R4 (step 9, in part): the real game, in PPSSPP, played a mission compiled by these tools from a copy of the ISO: the first mission's insertion script, unchanged and with the start moved 20 to the side, began the player where the disc does and 20 to the side ([overrides.md](overrides.md) section 8, `tools/harness/watch_overrides_iso.py`). An entry that grew, with a new script added, was played by the game too (C of overrides.md section 8). But with the disc's start emptied and the place moved into a new script `grown_start like @N`, as `check_mission_play.py` does, the game read the new file and did not begin the player 40 to the side but at (-354.1, -21.2, -134.4): the game seems not to run a new script that nothing starts (one-off, likely), where the engine does. Why, from the game ([gameplay-script.md](../re/gameplay-script.md), gameplay-re): a script of start mode 2 runs only when a running script reaches it with CALL_ANIMATION or CINEMA; a block of mode 0x102 runs, one of 0x104 only by CALL_SEQUENCE or at a scene's end. A copy of the insertion script keeps its place in a 0x104 block, so to move the start a new script has to have the place in a block of `mode 0x102` and be called by one of the base's that runs (`call NAME`). And a call goes only where the caller has a link to that symbol ([story.md](../re/story.md), *A call goes by the caller's links*, gameplay-re: confirmed in the game): the compiler gives the caller one, of kind 0, for every call and stop of a script that its base did not make, its table of links grown in its place among the lists, those after it moved along. But the game reads no link past the disc's count, so a called new script does not run (O34 of [open-items.md](../open-items.md)): the language is paused there (O36); those the base made stay as they are, also the 132 on the disc without a link, so all 167 entries are still the same through source. M-5 is taken as recommended: the language uses our own words, and the specs keep what they quote. Builds on [overrides.md](overrides.md): compiling a mission writes an override set, nothing else. Fireteam Bravo 2 only.

    disc  --decompile-->  quarry.mission  --compile-->  overrides/UCUS-98645/mission-quarry/  -->  engine
            + names            (you edit)                 disc-format entries

Three ideas carry the design:

1. **It compiles to the disc's own entries** (MSNd, ZANM, AIMm ...), not to a format of the engine's. So the engine needs no second way to load a mission, and PPSSPP can be a judge later.
2. **A source has a base**: a mission on your disc, pinned by hash. What we do not understand is taken from the base when compiling. It is neither lost nor copied into the source.
3. **A source is complete in names**: it lists every hash it has a label for, so it compiles the same without your mapping files.

Confidence words are those of rule 4; `unknown` is added where nothing is known. Counts marked (C) are as in overrides.md.

## 1. What a mission is made of

Where: *mission* is `SP.ZDB` (or SP1, SP2) of the mission's directory, *level* its `ISLAND_*.ZDB`, *common* the directory's file with the UNIV entry, *scenes* `*_INS` and `*_EXT`.
"Says" is how the language says it. **base** means that it is taken from the base and can only be chosen, not written, until it is known.

### Place

| Item | Lives in | How well known | Says |
|---|---|---|---|
| Map: geometry, placed objects, collision | level, ISLE | confirmed ([levels.md](../re/levels.md), [gameplay-collision.md](../re/gameplay-collision.md)) | `base` picks the directory; editing it is out of scope |
| Its maps (floors, areas) and their boxes | mission AIMm; level AIMi | confirmed ([gameplay-ai.md](../re/gameplay-ai.md)) | `map ground` in a region; boxes are base |
| Where one can walk | level AIMi | confirmed: FF cells and rows; other bits of a cell unknown | base; used to check that people stand on ground |
| Regions | mission AIMm | confirmed as rectangles for flags F0000000, 20, 29, 2D; other flags unknown (two maps, shapes) | `region yard on ground cells ...`; others `region x like base` |
| Hidden at the start | common, ACTN | confirmed for one mission; 3 of 67 unexplained; which groups it picks is a guess ([actions.md](../re/actions.md)) | `hide crane` |
| Usable things (charges, pick-ups, photos) | ACTN, tasks | unknown where a task says its target; ranges partly confirmed ([gameplay-missions.md](../re/gameplay-missions.md)) | base, by `like` |
| Fog, light, sky | common UNIV; level ISLE | confirmed ([fog.md](../re/fog.md), [lighting.md](../re/lighting.md)); per directory, so both of its missions have it | `fog from 80 to 400 color ...`; light is base |
| Weather | | unknown: no such thing was found; perhaps scripts or particles (guess) | base |

### People

| Item | Lives in | How well known | Says |
|---|---|---|---|
| Player's start | scenes, ZANM commands 15 and 16 | confirmed for 13 of 14 statically, live for one; POPPY_FIELD_SP unknown ([characters.md](../re/characters.md)) | in its script, `place player at (x, y, z)` and `turn player to (0, ANGLE, 0)` |
| Player's outfit and weapons | mission CHAR, first character | confirmed static for 14, live for one. Most of its 4D4 bytes unknown | `player wears ... carries ...` |
| Equipment chosen before | perhaps CCCD | guess | base |
| Teammate, start and outfit | CHAR, third character; same script | confirmed (4 of 4; 13 missions) ([people.md](../re/people.md)) | `place able2 at ...`, by the symbol's name |
| Types of characters | mission CHAR | layout of model, textures, gear, weapons confirmed; rest unknown | `character { name … model … textures [(…, …)] team [SEAL] carries [...] gear [0 1] }`; `type raider like @7` when missions grow |
| Kinds, line-ups | MSNd sections 6, 5 | confirmed; what chooses among a kind's three lists unknown | `kind`, `lineup` |
| Groups, cells, three slots | MSNd section 4 | confirmed | `group` |
| How many appear | MSNd section 3, areas: three counts | confirmed for first and second; third likely. Choice is random, its source unknown | `area ... { 1 of [...] }` |
| Hostages and men to take | tasks of kind 2, 3: group and kind | confirmed; which ones of a set are there unknown | `task ... = restrain one civilian of group pens` |
| People without a group | | unknown (four seen in one mission) | base |
| Which way they look, stance, patrols | | one-off; unknown | base |
| AI parameters and targets | `mission.rdr` (ZRDR); script commands 7B to A1 | ZRDR layout confirmed, meaning of keys one-off; PARAM 2 and 5, GOTO 5 and 10005, STATE 6 confirmed, other AI commands unknown or one-off | `settings { ... }` as a tree; commands as below |
| Weapons, gear | CHAR (who has what), GLOBAL WEAP (what there is) | who has what confirmed; a weapon's numbers unknown (combat session) | names in `carries`; a weapon's numbers are not a mission's |

### Course

| Item | Lives in | How well known | Says |
|---|---|---|---|
| Objectives | MSNd section 1 | variable, activation, sets confirmed; flags, from the start, way out likely; word 74 unknown | `objective { ... needs [[84 85]] follows [...] }` |
| Their titles and place on the map | words 34, 3C, 40 | guess | `title`, `marker` |
| Tasks | MSNd section 2 | kinds 0, 3, 11, 12 and 2 confirmed in part; targets of 5, 6, 7, 8 unknown; kind 1 unknown | `task { type eliminate ... areas [14] }` |
| Points (command equity) | objective 80, task 00 | unknown: the sum fits 9 of 13 ([ui-missions.md](../re/ui-missions.md)) | `points 50`, with a warning |
| Scripts and blocks | mission, level, common, scenes: ZANM | structure confirmed on all 12,963; other words of a script's header unknown | `script`, blocks |
| How they start | word 4 of script and block | 1 confirmed, 2 likely, 3 unknown (328 scripts); blocks 102 confirmed, 104 likely ([story.md](../re/story.md)) | `starts`, `called`, `mode 3` |
| Variables, starting values | mission and GLOBAL VALV | layout confirmed; that they are read was not watched; tags unknown, 0A campaign likely | `variable gate_open = 0` |
| Conditions | in ZANM | comparing variables, chance, INREGION, PARAM 2 and 5, joining confirmed; INSTATE 6 and 16 confirmed, others one-off; INVIEW of the player confirmed as a fit | section 2 |
| Commands | in ZANM | 89 of 172 numbers used; about 35 have a spec, many of those in part. The most used, 1E (11,419), and SOUND 21 (9,896) are **unknown** | known by name, others `op 0x1E [...]` |
| Scenes at start and end | scenes: ZANM, ASST; films PMF | unknown beyond placing | base |
| The end, and what follows | way out; ten seconds | likely; results unknown | `way out` |

### Told to the player

| Item | Lives in | How well known | Says |
|---|---|---|---|
| Texts | STATES LOCZ, by CRC-32 of a key | confirmed ([ui-text.md](../re/ui-text.md)); parts of the head unknown | `text QUARRY_T1 "..."` |
| Title, terrain, overview | LIBMISSI MINl **and** MSNd, the same | confirmed ([ui-missions.md](../re/ui-missions.md)) | `card { ... }` |
| Briefing, list of what is to do | same | likely | `card` |
| Intel | MINl, 10 bytes each | unknown | base |
| Help texts, weapon lists in the menus | `mission.rdr` | one-off | `settings` |
| Place in the campaign | movie 93146C2C (14 missions and their neighbours); REGION_CMD | confirmed that it names them; the engine finds a mission by its MSNd name | keeps the base's place. **A fifteenth mission needs the movie changed: not in this design** |
| Sounds, voices, music | BANK, `SOUNDS/*.ZAR`, command 21 | unknown | base; `op 0x21` |
| Made-up missions (`DYNAMIC.ZDB`) | their MSNd, MINl | layout as above; how they are made unknown | not yet |
| MISN, MSNv, MSNi, MSNu, MSNl, SKB_, UI__ entries | mission, level, common (C) | **unknown: nobody has looked at them** | base |

## 2. The language

### Which way: compared

| | Own language | TOML or JSON | Lua or Python |
|---|---|---|---|
| People, regions, objectives | reads well | reads well | reads well |
| 25,354 blocks of nested conditions | reads well | unreadable: `{op="if", all=[{var="gate",is=1}]}` | reads well, but the script must become data, so `if` cannot be Lua's own `if` |
| Decompile and back | one form per thing | easy | a program cannot be got back: loops and helpers are gone |
| Untrusted source | a parser with limits | a parser with limits | runs a stranger's program |
| What it needs | a parser of some 1,000 lines | a parser too: none is in the engine | an interpreter, a new dependency |
| Error messages | about missions | about brackets | about Lua |

**Recommended: an own, small language.** Declarations and scripts share one syntax. No loops or functions at compile time; `include "file"` is the only way to share. C++ in `src/dsl`, on the same terms as
the parsers (bounds, errors, tests). Editing helpers of other languages can still write it as text.

### A complete example

Made up for this document: no such level, people or texts are on the disc. (With a real base the names after `like` would be your disc's.)

```
socom-mission 1
game UCUS-98645
base "PSP_GAME/USRDIR/RUN/QUARRY_SP"
pin  SP.ZDB MSNd 5b1e09...            # written by the tool: SHA-256 of what it was made from

names {
	gate_open, siren, alarm_level       # true names: the hash is their CRC-32
	crane     = #7A3F1C22               # a label for a hash whose true name nobody knows
	raider_a  = #11D0E6B4
	raider_b  = #C2094AF7
	rifle     = #5E33A901
}

text QUARRY_TITLE  "Quiet Quarry"
text QUARRY_CLEAR  "Clear the yard"
text QUARRY_OUT    "Leave by the gate"
card { title QUARRY_TITLE }

hide crane
start player   at (120, 4.5, -310) facing 90
start teammate at (110, 4.5, -318) facing 90
player carries [rifle]

region yard on ground cells (12, 40) size (30, 22)
region gate on ground cells (44, 47) size (4, 6)

kind   raider = [raider_a, raider_b]
lineup pair   = [raider 1..2]
group  yard_men like @3 in yard { cells [(2, 3), (9, 14)]  height 4.5  first lineup pair x 1 }
group  shed_men like @3 in yard { cells [(20, 5), (21, 8)] height 4.5  first raider 1 }
area   yard_area { 1 of [yard_men, shed_men] }      # one of the two, at random

variable gate_open   = 0
variable alarm_level = 0

task clear  = eliminate [yard_area]
task leave  = reach [gate]

objective o_clear primary from start {
	title QUARRY_CLEAR   needs [[clear]]   then open_gate
}
objective o_out primary way out {
	title QUARRY_OUT     active gate_open  needs [[leave]]
}

script open_gate called {
	object arm = crane
	main {
		wait 1.5s
		show arm
		set gate_open = 1
	}
}

script watch_gate starts {
	main {
		wait until every 10f: in_region(player, gate) and alarm_level < 2
		if chance 0.5 {
			set alarm_level += 1
			call siren and wait
		} elseif gate_open == 0, alarm_level == 1 {
			call sequence late
		}
	}
	late on call {
		op 0x1E flags 0 [00010002 3F800000]     # a command without a spec, kept as it is
	}
}

script siren called like @12 { main { wait 2s..5s } }
```

Rules worth knowing:

- **`and`, `or` go left to right without precedence**, as the game does (confirmed). The compiler warns when a line of yours mixes them without parentheses. A comma is the "no join" form, which means and;
  it is kept apart so that a file comes back byte for byte.
- Numbers: 24-bit whole for variables, floats as written shortest; `1.5s`, `10f` (frames), `2s..5s` (random). Rare forms with the same meaning (WAIT kinds 09 and 0A) carry a mark: `wait 1.5s form 0A`.
- `#hhhhhhhh` is a hash anywhere a name can be. `@12` is the record with that number in the base.
- `like X` copies what the language does not say from a record of the base. A new record of a partly known kind must have it, or compiling is refused, naming the words that nobody knows.
- `raw 0x48 = 00000003` sets a word by hand, with a warning.
- The depth words of IF, the jumps of WHILE, offsets, lengths and counts are never written: the compiler works them out. Order of declarations is the order of records.
- Comments and layout are yours; the decompiler writes one fixed layout.

## 3. Decompiling and compiling

**What exact means**, four tests, per entry type:

| | Test | Where needed |
|---|---|---|
| R1 | Unedited: entry, parsed into source, **written anew with every offset, count and jump worked out again and unknown words kept**: the same bytes. (Copying the base would pass without proving anything, so the test may not.) | on every entry of the type on the disc, before the type may be written |
| R2 | Edited: source, compiled, decompiled: the same source but for layout | tests on made-up data |
| R3 | The engine reads the compiled entry as what the source says; unedited missions still go through their objectives as `disc_story` does | the disc, missions 1 to 3 |
| R4 | The game plays it | PPSSPP, through the ISO copy of overrides.md section 8: the first mission's start moved, confirmed |

The promise to an author: **an unedited mission compiles to the same bytes; an edited one means what it says, and differs in bytes only where it was edited or had to move.** A type that fails R1 stays the disc's and says so; it is never written approximately.

**How the unknown survives**

| Unknown | Kept how |
|---|---|
| Words of a record | from the base's record `@n`, pinned by hash; another disc's or a changed base is refused |
| Whole entries (MISN, BANK ...) | not written at all, so the disc's are used |
| Commands | number, flags and operands as words, in place |
| Symbol numbers inside unknown operands | **symbol, object and block lists only grow at the end**, never reorder, so a number in an unknown operand still means the same |
| Places or jumps inside unknown words | the one real danger: if a word nobody understands is an offset, it is wrong once things move. Until a type passes R1 *and* the move test (below), edits that change its size are refused |

The move test: compile with a harmless extra record or command in front, decompile, and compare all but the moved. It shows that known offsets are right. It cannot show that an unknown word is not an
offset, so such words are also looked at for values that always lie inside the entry. What remains is `likely`, and R4 is the judge.

**What works at which stage**: the *engine* reads only the words it has specs for, so its missions can be edited freely early on. The *game* reads all, so for PPSSPP only R4 counts. The tool says for each compiled entry which of the two it vouches for.

**What the writers found** (layouts beyond the specs, in our words; confirmed in the sense of rule 4, as the checkers pass on every entry):

- ZANM: in [gameplay-script.md](../re/gameplay-script.md), *All of an entry*.
- MSNd: every byte from 90 on is a record of a section or the data of a vector. Section 0 has records of 8C bytes with vectors at 30, 40, 50 and 60 (0 to 2 records);
  the vectors of the others are at 48, 60 and 84 of an objective, 04, 54, BC and D8 of a task, 10 of an area, 30 of a group, 04 of a line-up and 04, 14 and 24 of a kind.
  Those at 60 of an objective and 10 of an area hold vectors, and their size, like a section's, counts what those hold too. A section's data follows its records,
  record by record, each record's vectors in the order of their places, but a task's in the order BC, 54, 04, D8; the data of the vectors that a vector holds follows
  their list at once. An empty vector begins where the next data would. Words kept as they are that equal a place in the entry: 5 of 274,362, by chance (likely).
- AIMm, of the 135 entries with the boxes of their maps at 48 (the other two, of 120 bytes in archives of the menus, nothing reads): word 0 is the place of the list of maps,
  4 that of a tree or 0, and 18, 28 and 38 are vectors (items of 8 bytes, the boxes of the maps, 24 bytes of each; the first and last unknown). The list holds the number of maps,
  a vector at 4, and the place of each map's record, of 168 bytes, with vectors at 20, 30, 40, 50, 64, 84, 94, C4 and D4; the items of those at 84 (20 bytes) and C4 (18 bytes)
  hold a vector at 10 and 0. With those, every byte is a part (the writer keeps the order of the parts as it finds it). The tree (in 102 entries)
  lies between the header's data and the list; its nodes are not read, but none of its words could be a place after it and nothing but word 4 points into it,
  so it is kept whole and where it is. The boxes of the maps stay at 48, as the engine's reader asks; when the head's vectors no longer fill what is before the tree,
  zeros do, and those at 38 and 18 go after the tree (the reader ends the tree where they begin). Room before the tree for one more map: all 102 with one, for three
  or more in 74; the 33 without a tree have room for any. Whether the game wants a new map in the tree, or in 18 and 38, is not known.

**Files that compiling may write**, into the set `mission-NAME` that it owns (it overwrites no set that it did not make):
mission `MSNd AIMm CHAR ZANM VALV ZRDR`, scenes `ZANM`, common `ACTN UNIV ZANM`, level `ZANM`, and by key in `STATES.ZDB` LOCZ and `LIBMISSI.ZDB` MINl. The last two are shared by all missions, which is why overrides.md makes them directories.

**Facts that are missing**, most useful first. "Free" means nobody held it on 2026-11-29.

| Fact | For | Who could find it |
|---|---|---|
| Other words of a ZANM script's header; whether any is an offset | adding scripts and commands | script-commands (free; gameplay RE wrote the spec) |
| Operands of the commands, at least which are symbols, objects, floats; commands 1E and 21 first | reading scripts; names in them | script-commands, sound (free) |
| What names the target of tasks of kinds 5 to 8, kind 1 | objectives with charges, intel, photos | missions (free; gameplay RE) |
| Order of the vectors' data in MSNd, unknown words of its records, section 0 | R1 of MSNd | missions |
| Objective words 34, 3C, 40, 74, 98 for certain | titles, markers, activation | missions |
| Region flags other than four | regions on other maps or shapes | ai (held by gameplay RE) |
| Who chooses groups, places, the three lists of a kind (difficulty?) | exact numbers of people | people (free) |
| MISN, MSNv, MSNi, MSNu, MSNl, `mission.rdr` keys | "everything about the mission" | missions |
| VALV tags | variables that stay | script-commands |
| Intel records, command equity | card, points | menus (held by UI) |
| Weapons' numbers | none here: not a mission's | combat (held by the engine session) |

## 4. Names

Names on the disc are mostly only CRC-32 hashes (confirmed for texts, variables of movies, clips; symbols likely): 6,278 of 43,317 symbols match text on the disc (one-off). Groups, regions and key names are text. Objects, tasks and blocks have numbers.

Two sorts, never mixed up:

- A **true name** is text whose CRC-32 *is* the hash. Anyone can check it. In a source it stands alone: `gate_open`.
- A **label** is ours or yours for a hash. In a source it always stands with the hash: `crane = #7A3F1C22`.

| Mapping | Where | Made by |
|---|---|---|
| Operations: number, operand shapes, **our own** word (`wait`, `set`, `show`) | repository, `src/dsl` | us, from the specs |
| Fields: `height` is at FC of a group | repository | us, from the specs |
| Names found on your disc | `$XDG_CACHE_HOME/socom-me/names/UCUS-98645/disc.names` | a tool, again at any time |
| Names guessed by matching (as `name_clips.py` does) | same directory, `guessed.names` | a tool; each marked `guess`, as a few match by chance |
| Your labels | `$XDG_DATA_HOME/socom-me/names/UCUS-98645/mine.names` | you; never overwritten |
| Decompiled missions | `$XDG_DATA_HOME/socom-me/missions/UCUS-98645/` | the decompiler |
| What a source uses | in the source's `names` block | decompiler, you |

A mapping file is lines: `variable #7A3F1C22 gate_open true` (kind, hash, name, `true`, `guess` or `label`). **They serve the decompiler, the listing and the editor, never the compiler.** Order: yours, disc, guessed, else `var_7A3F1C22`.

- **Names you invent** get their CRC-32 as hash, as the game's do. Exact case; texts' keys in capitals.
- **Typing errors**: a name in no declaration and not in `names` is an error, so a slip never quietly becomes a new variable.
- **Collisions**: checked against all hashes of the same kind on your disc and in the source, and refused with "pick another name". By chance one in about 100,000 per new name against 43,317 symbols. Empty text (hash 0) and `test`, which stand for nothing, are refused.
  A hash with two true names cannot be told apart and gets both listed. Symbol *numbers* within one script are the compiler's affair, at most 256 of them where a command has one byte (likely).
- **Rename**: changing a label changes nothing compiled. Changing a true name changes its hash everywhere in the source, and the tool lists other scripts of the disc that use the old one.

**Rule 1, said plainly.** In the repository: the language, our words, numbers, offsets, hashes (as the specs have them), this made-up example and made-up test data. Not in the repository: decompiled missions or pieces, texts, names found on the disc or guessed from it, mapping files, compiled sets.
The tools refuse to write those into a git work tree unless below `.harness/`. A bug report with a decompiled line in it is game content too.

Conflicts with the rules that I do not decide (section 8): the specs already quote some of the game's command names; a *playable* sample mission in the repository would be a "hand-made substitute"; decompiled scripts can be read as "decompiler output".

## 5. Checking and running

One tool, `socom_mission`:

| | |
|---|---|
| `list IMAGE` | missions, and how much of each has a spec |
| `decompile IMAGE MOUNTAIN_SP` | source, into your missions directory; refuses to overwrite an edited one |
| `check FILE` | all errors, no output files |
| `compile FILE` | checks, then writes the set |
| `play FILE` | compiles, and starts `socom_play` with only that set |
| `names IMAGE` | makes `disc.names` |

What errors look like (with slips put into the example):

```
quarry.mission:43:30: error: unknown name 'gate_opn'
    	title QUARRY_OUT     active gate_opn  needs [[leave]]
    	                            ^ did you mean 'gate_open' (line 7)?
quarry.mission:29:1: error: group 'yard_men': cell (9, 14) is where nobody can stand
quarry.mission:57:3: warning: 'and' and 'or' mixed: read left to right; add parentheses
quarry.mission:66:3: note: op 0x1E has no spec; the engine does nothing for it and counts it
```

- All errors at once, with line and column, at most 100. Any error: nothing is written; the set is replaced whole or not at all.
- Beyond syntax: every reference exists and has the right kind; the numbers of the specs (an area has at least as many groups as it asks for; a way out has one task, a region); people and starts on ground where the AI can walk;
  scripts nobody starts, variables nobody sets, objectives that can never become active (warnings).
- Last, the engine's own parsers read what was compiled.
- While playing, the set has a map from scripts and commands to lines (`_lines.map`), so that the overlay (F1) and counted commands can say `quarry.mission:66`. The same seed and inputs repeat a run (fixed step).
- Untrusted source: limits on file (4 MiB), nesting (64), includes (inside the mission's own directory only, no links), records and symbols as the entry's fields allow.

## 6. Versions

- `socom-mission 1` on the first line. A source of a newer version is refused, an older one is read; a release that changes meaning raises it and comes with a one-way upgrade that shows its changes. An operation that gets a spec later keeps its `op` form as readable for good; the decompiler writes the new word.
- `pin` ties a source to the bytes it was made from; another disc revision is refused, with what differs.
- Mapping files have a version line. `disc.names` is made anew if the tool's version or the disc's ID changes. Yours are read by any later version.
- Compiled sets record tool version, source hash and pins in `_compiled.txt`, so the tool can say "older than its source". Their fingerprint (overrides.md) guards saved states; nothing here adds to that.

## 7. Steps, after approval

Each is testable by itself. Nothing starts before its overrides step.

| | Step | Test | Capability, waits for |
|---|---|---|---|
| 1 | Container, MSNd, ZANM and AIMm **writers as checkers**: R1 and the move test on the disc | all entries of the type | mission-dsl (`tools/re/check_dsl*`); facts from missions and script-commands as they fail |
| 2 | Syntax, names, errors; no disc | made-up sources, broken ones, limits | mission-dsl |
| 3 | `names`, `decompile` of ZANM and VALV; the operations table | R1 through source on 167 entries with scripts | mission-dsl; 1, 2 |
| 4 | Compile scripts that do not grow; `play` | change a wait and a variable, see it in the engine (R3) | overrides steps 3 to 5 |
| 5 | People, regions, objectives, tasks of known kinds | R1 to R3; a made-up mission in `sim` tests | 1; parsers of people's `formats/mission` as they are |
| 6 | Growing: new scripts, groups, objectives, with `like` | move test; R3 | header facts from script-commands |
| 7 | Start, hide, fog, texts, card | engine shows them | overrides step 6; menus for MINl |
| 8 | `settings` (ZRDR), CHAR | R1 on 176 and 137 entries | missions, people |
| 9 | PPSSPP: R4 on an unedited, then a small edited mission | the existing `watch_gameplay_mission.py` still passes; then an edit is seen | overrides step 7, tooling |
| later | Fifteenth mission, made-up missions, sounds, scenes | | menus, sound |

Useful early: step 3 alone gives the research sessions readable scripts of all missions on your machine.

**Risks**

| Risk | Against it |
|---|---|
| An unknown word is an offset or number, and breaks when things move | lists only grow; no resizing before R1 and the move test; R4 |
| About 35 of the 89 used commands have a spec, so decompiled scripts are partly `op` lines | counts in `list`; each new spec improves them without a change of sources |
| The engine does less than the language says (no charges, AI, sound yet), so a mission looks right and cannot be played | `check` notes what the engine does not do |
| The real game's memory is small: bigger missions may not load | R4; not a concern of the engine |
| Two missions need one shared entry | tables as directories |
| Others work on the same parsers | writers live in `src/dsl`; parsers stay their owners', changes by asking |
| Game content slips into the repository through sources or reports | tools refuse git work trees; the gate refuses file types it does not list (`.mission` stays unlisted) |

## 8. Decisions for you

| | Question | Recommendation |
|---|---|---|
| M-1 | Target: the disc's entries through overrides, or a format of the engine's own? | The disc's entries. Slower to start, but exact, and the game itself can judge |
| M-2 | Own language, or one embedded in an existing format? | Own, small |
| M-3 | Unknown data from a pinned base on the disc, or written out in the source as raw bytes? | Base: readable, and a source with only your own work has no game bytes in it. `raw` for single words |
| M-4 | **Rule 2**: does "no decompiler output" cover decompiled mission scripts? | Treat it as covered for the repository (rule 1 covers it anyway), allowed on your machine: scripts are data, read by our specs, no game code |
| M-5 | **Rule 1**: the specs quote about 35 of the game's command names. May the language use them? | Our own words for what we know, numbers for the rest. What the specs quote may stay, or be replaced: your call |
| M-6 | **Rule 1**: may the repository ever hold a *playable* sample mission made by us? | No; made-up fixtures inside tests only, and the example above |
| M-7 | First: replace existing missions only, or a fifteenth? | Replace only |
| M-8 | R1 before a type is written at all? | Yes |
| M-9 | File names and words: `.mission`, `socom_mission`, `objective`, `task` ... | As shown |

Together with O-1 to O-6 of overrides.md. The first three here and O-2, O-3, O-5 there change what is built; the others can follow.
