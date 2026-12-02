# ZAR archive

Discs as in [zdb.md](zdb.md). Evidence: `tools/re/check_zar.py` on all 9 ZARs of each disc, no exceptions.
Partly observed live: while booting, FTB2 reads 64 bytes of the largest voice archive and then exactly its
string table (45,327 bytes); the rest is static. Little-endian. All of them are in the sound directory.

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Zero | confirmed |
| 04 | Number of entries, counting the root | confirmed |
| 08 | Size of the string table | confirmed |
| 0C | Address the string table had in the tool that wrote it; only good for subtracting | confirmed |
| 10 | 800: the data area starts at the next multiple of this after the table | confirmed |
| 14-5F | Zero | confirmed |
| 60 | 00020002 | confirmed value, meaning a guess: format version |
| 64 | String table, zero-terminated names | confirmed |
| then | Entries, 16 bytes each, with no alignment | confirmed |

Entry: name address (subtract 0C for an offset into the strings), offset from the data start, size, number
of children. The first entry is an unnamed root. Children follow their parent, so the counts describe a
tree, but only the root has any on these discs: deeper nesting is a guess.

Data is in table order without overlaps, at multiples of 128, and gaps hold AF. Except in the 4096-byte
files, which hold one padding entry, the file ends with the last data padded to 128. One entry in each
disc's largest ZAR sits at a multiple of 2048 and so does the next, so do not compute offsets: read them.

**Found by name** (confirmed, `tools/harness/watch_sound_names.py`): booted with no saved game, the menus stream `645_001.AT3` of
VAGSTORE.ZAR. In a copy whose strings have the names `645_001.AT3` and `645_002.AT3` swapped, the data where it was, they stream the
data that is named `645_001.AT3` now, which was `645_002.AT3`'s. As the strings are read at boot, a state saved after it keeps the
old names. One-off: a new entry of that name after all others, in a copy where the disc's was renamed, is streamed; renamed without
it, nothing is. Which of a name that an archive has twice the game takes is not known.

What is in them: [sound-list.md](sound-list.md).
