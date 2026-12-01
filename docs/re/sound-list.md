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
| 10 | Offset of its settings | confirmed |

Kinds, by their first word: a sound of a bank (771, 912A28), a stream (5,778, 913148, and 6, 9130A0), a choice of others (730, 913840), 99 of three choices and three
streams (9135F0), and 29 that are timed (9133D8; likely, by what they hold). A choice has at 24 and 28 the begin and end of a list of offsets of sounds, all in the table, and at 34 as many
weights that add up to 1 (confirmed one-off, all 730). 622 streams name a file that no archive has.

Settings have two distances, 160 and 430 mostly, at 2 and 4 (likely). Byte 9 is 20 for the streams `645_` and `UIJUKE`, 60 for those that missions play as a whole, and 30 to 36 for speech
(names one-off; that it is the group of the options' volumes is a guess). Other bytes are unknown.

**Streams** are RIFF files in ATRAC3plus (format FFFE), 44,100 Hz, 5,628 of 5,633 with 376-byte frames of 2048 samples. Together 11.6 hours. `fact` has the number of samples and
those at the start that are not heard (likely); four have a `smpl` chunk with a loop. Entries named `padding` are none. `645_261`, `_262` and `_263` are damaged on the disc, the first with a byte too
many, as from a conversion of line ends. The first 12 frames of all others decode (`disc_sounds`).

## Who asks

Command 21 of scripts ([ui-scripts.md](ui-scripts.md)) plays a sound: its second operand is a symbol that is the name of one in the list in 9,416 of 9,896 (one-off). Its flags and other operands are
unknown. In the menus the script 028785FD plays `645_001`, which is what RAM holds of VAGSTORE in three states of menus (confirmed one-off, 3,198 pieces of 64 bytes); 44 with `FadeAllSounds` is in the
scripts `StopStreamingMusic` and `ForceQuitStreamingMusic`, before waits of a second (read). Movies name sounds with `sound_Play`.

The music is played at 5C5C of 8000 while its option is at 85: 85 squared is 7225, and 5C5C 7216 (confirmed one-off).
