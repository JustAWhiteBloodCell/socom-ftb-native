# ASST and ISLE entries: the part wrapper

Discs as in [zdb.md](zdb.md). Evidence: `tools/re/check_parts.py` on every ASST and ISLE entry of each disc
(344 on FTB2, 373 on FTB1, no exceptions). Static only. Little-endian.

The wrapper, the part header and its three object tables are known. Objects of the first table are meshes
([meshes.md](meshes.md)). Those of the second are scene nodes ([levels.md](levels.md)).

## Wrapper

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Number of parts, 0 to 4 on these discs | confirmed |
| 04 | Size of the entry | confirmed |
| 08 | One offset per part, from the start of the entry, ascending | confirmed |
| then | The first part, right after the offsets | confirmed |

An entry with no parts is zero after word 04. FTB2 has 25 of these and FTB1 157. Why is unknown.

## Part header

Offsets in this table are from the start of the part. The offsets stored in it reach past the part's own
size but never past the entry, so they count from the start of the entry (likely).

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Hash, see below | confirmed for ISLE |
| 04 | 2, or 6 in the second part of most ASST entries | confirmed value, meaning unknown |
| 08 | 0 in most; 3 or 4 in most FTB2 two-part ASST entries | meaning unknown |
| 0C, 10 | Zero | confirmed |
| 14 | Zero, or what looks like an address left by the tool that wrote it | likely |
| 18, 1C | Start and end of the second object table | confirmed |
| 20 | End of zero bytes that follow the second table; equals 1C in most parts | confirmed |
| 24 | No larger than the part; probably an offset from the part's start | guess |
| 34 | Start of the scroll table ([scrolls.md](scrolls.md)), from the part's start | confirmed, FTB2 |
| 28, 2C | Start and end of the first object table | confirmed |
| 30 | Equal to 2C | confirmed |
| 38, 3C | Start and end of the third object table, which comes first in the part | confirmed |
| 40 | Equal to 3C | confirmed |

## Object tables

Each table is a list of words: offsets from the start of the entry, strictly ascending, multiples of 16
(confirmed). The first table's objects lie between it and the second table. The second table's objects lie
between it and the end of the part (confirmed). A part can have both tables empty. The third
table is of the same kind, and its objects lie between it and the first table (confirmed): 22,313 on FTB2 and
7,296 on FTB1. They are texture records ([textures.md](textures.md)).

Every object starts with one of very few values: on FTB2 two across all 18,237 objects of the first table
and one across all 13,794 of the second; on FTB1 one for each (11,073 and 1,093). So the first word marks the
object's class (likely), probably as an address from the build that wrote the file (guess). The values differ
between the discs. A parser must not treat them as pointers or match them without knowing the disc.

The tables were first taken for hash tables. They are not: no value ever has its high bit set, and all are
aligned positions.

In every ISLE, exactly one part's hash is the CRC-32 of the entry's name (confirmed). It is the last part on
both discs. ASST hashes match no name tried: the entry's name, its stem, or its file's name.

## For the parser

- Do not follow a stored address such as word 14.
- Check every offset against the entry size before use.
