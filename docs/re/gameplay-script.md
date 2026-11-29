# ZANM and ACTN: the mission scripts

FTB2. Static: `tools/re/check_gameplay_script.py`, all 241 ZANM and 55 ACTN entries, no exceptions. Live:
`tools/harness/watch_gameplay_script.py`, 19 of 19 claims, in one mission. Little-endian, offsets from the start of the entry. The
container is in [zdb.md](zdb.md). **ZANM is the script language**: it holds mission logic, AI orders, effects and camera work.
Nothing of the scripts' own text is given here.

## ZANM layout

An entry holds animations (scripts that can run at the same time), each of blocks (sequences) of commands.

| Header word | Meaning | Confidence |
|---|---|---|
| 0 | 10 | confirmed |
| 4 | 14, or 18 in 64 entries; those have one more word here and the rest of the header shifted by 4 | confirmed for the parser |
| 20 | Symbols: offset of {offset of the list (next), number}, then the hashes | confirmed |
| 24 | End of the symbols | confirmed |
| 40, 44 | List of offsets of animations: begin, end | confirmed |
| 48 | The first animation | confirmed |
| others | Unknown. Loading turns offsets into addresses (word 0 becomes base + 10) | unknown; confirmed for word 0 |

A symbol is the CRC-32 of a name. 6,278 of 43,317 are found among strings on the disc, 4 if each is off by one (one-off).
Of the 241 entries 167 have animations, 12,963 in all.

| Offset in an animation | Meaning | Confidence |
|---|---|---|
| 28, 2C | 16-bit numbers of its symbols in the entry's list: offset, count. All different | confirmed |
| 60, 64 | Code: offset, length | confirmed |
| others | Unknown | unknown |

The code is used up by blocks: 1C bytes of header, the first word the number of a symbol of the animation (its name,
`likely`), word 4 seen as 102, 104 and 2 (unknown), word C the length with the header, 8 and 10 to 18 zero. A block is used
up by commands (25,354 blocks, confirmed):

| Offset in a command | Meaning |
|---|---|
| 00 | Command number, 16 bits; the high byte is a bank (always 0 on the disc) |
| 02 | Bits 4 to 15: length in words, with this one. Bits 0 to 3: flags, the same for every use of a command |
| 04 | Operands |

117,218 commands, 89 of 172 numbers. Controls: other widths of the length field match 4 and 386 blocks of 25,354, other
headers 418 and 0. A copy with one length changed fails.

IF, ELSEIF, WHILE and WAIT_UNTIL hold their conditions as commands inside themselves, from 8 (WAIT_UNTIL: 12). IF to
ENDIF and WHILE to END_WHILE nest properly in every block (confirmed). Word 4 of IF was taken for the number of conditions;
it is not in a third of the cases.

## Commands

The game has a table of 172 rows of 5 words at 09B94640: the CRC-32 of the name, its number, and three routines (start,
every frame, end; 0 for none). Any name can be checked by hashing. All 172 names were found among strings on the disc
(one-off); 13 are tried by the script (confirmed). The numbers are 1 to 1 with the names.

| Number | Name | Meaning | Confidence |
|---|---|---|---|
| 04-07 | IF ELSEIF ELSE ENDIF | As named | structure confirmed |
| 0C | RANDOM_WEIGHT | A condition, a chance as a float | likely |
| 10 | LOOP | Repeat, -1 for ever | likely |
| 11 | WAIT | Operands: a kind (9 in most), seconds as a float. Time already waited counts against the length read each frame | confirmed for kind 9 |
| 12 | WAIT_UNTIL | Every frame until the conditions hold. Keeps its state in its own words | confirmed |
| 2C, 2D | WHILE END_WHILE | As named | structure confirmed |
| 30 | EXPRESSION | Joins conditions | guess |
| 37 | CALL_SEQUENCE | Operand: a symbol. Runs a block; the caller goes on at once | confirmed for running, `likely` for the rest |
| 63 | VALVE | Operands: a symbol, a value, a kind. Low byte of the kind 2: equal; 0B: set | confirmed for these two |

The other kinds of VALVE (1 to 6, 8, 0C, 0D; second byte 02 a value, 03 and 1A something else) are unknown; 1 to 6 are
probably the other comparisons and 0C, 0D add and subtract (`guess`). The other commands by group, from their names: AI
orders (numbers 7B to A1, among them going to a place, stance, team, region and state tests), HUD, sound, light, particles
and moving objects, camera and cutscenes, loading of files (46 to 48), timers and messages. Not tested.

## Variables

Mission logic turns on named variables ("valves"). In memory they are records of 8 bytes, the hash and a value in the
low 16 bits; the top byte is a tag (0A). Some, like those set only inside a script, have no such record.

| Finding | Confidence |
|---|---|
| A script that waits for one to be 1 goes on when it is set to 1, within a frame. Not when left, at 2, or when another is set | confirmed |
| The scripts of a mission run all the time: the code of the mission and level entries is read every frame | confirmed, in PPSSPP |
| Blocks of one animation run side by side | one-off, trace |

## ACTN

A word 14, a place twice, 0 and an unknown word; offsets, then that many 100-byte records in order, to the end. 55 entries,
1,608 records, one marker (confirmed). Hashes at 8 and 14 resolve in all of them, 4 and 20 never do (one-off). They hold
floats of 30 and -1. Meaning: things that can be used in a level, with their ranges (`guess`). Not read live.

## Wrong turns

- The wait was first tested by setting the variable and timing the next command. All lengths gave 6 ms: the sequence had
  already waited 28 s, so short lengths had passed and the rest ran in parallel with what was being watched.
- Setting "the variable" first overwrote its hash: the value is the second word. Those runs tested nothing.
