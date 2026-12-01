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

Kinds: a sound of a bank (771), a stream (5,778 and 6), a choice of others (730: offsets and equal weights), 99 of three choices and three streams, and 29 that are
timed (likely, by what they hold). Settings have two distances, 160 and 430 mostly, at 2 and 4 (likely), and six bytes that are unknown.
622 streams name a file that no archive has.

**Streams** are RIFF files in ATRAC3plus (format FFFE), 44,100 Hz, 48 or 64 kbit/s with few exceptions: 5,628 of 5,633 have 376-byte frames. Together 11.6 hours. Entries named
`padding` are none. That the menu's music and speech are played from them was seen only as calls to the PSP's decoder.
