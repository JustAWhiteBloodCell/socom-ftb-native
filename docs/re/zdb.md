# ZDB container

Discs: UCUS98645 1.00 (FTB2) and the FTB1 USA disc. Evidence: `tools/re/check_zdb.py` run on every ZDB of
each disc (393 and 407 files, no exceptions), and for FTB2 `tools/harness/watch_zdb.py`, which watches the
game load the 15 ZDBs it opens while booting to the first menu.
Little-endian. All sizes are in bytes.

## Header, 0xC8 bytes

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Header size, C8 | confirmed |
| 04 | Entry size, 58 | confirmed |
| 08 | 7 in every file | confirmed value, meaning a guess: format version |
| 0C | 1, or 10 in 30 FTB1 files | confirmed value, meaning unknown |
| 10 | Data start: the table's end rounded up to the alignment | confirmed |
| 14 | Data length; start plus length is the file size | confirmed |
| 18 | Build time, Unix seconds (FTB2 values fall on 7-8 October 2006 UTC) | likely |
| 20 | Varies | unknown |
| 24-C3 | Zero | confirmed |
| C4 | Number of entries; the table follows at C8 | confirmed |

The alignment is 64 on FTB2 and 16 on FTB1. No header field is known to say which.

## Entry, 0x58 bytes

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Name, zero padded to 64 bytes | confirmed |
| 40 | Type, four characters | confirmed |
| 44 | One value per type on FTB2; perhaps the type's version | guess |
| 48 | Offset from the data start, a multiple of the alignment | confirmed |
| 4C | Size | confirmed |
| 50 | CRC-32 (the zlib one) of the data | confirmed |
| 54 | Zero | confirmed |

Data is stored uncompressed at this level, packed without gaps or overlaps, zero padded to the
alignment, and fills the data area. It need not be in table order.

Type `DEP_` has no data: offset and CRC are 0, and size is 2 or FFFFFFFF on FTB2 and 0 on FTB1. Its name
probably refers to another ZDB that must be loaded (likely): 85 of 125 on FTB2 match a file name on the
disc. What the rest refer to, and what the two size values mean, is unknown.

## How FTB2 loads one

Confirmed in the harness on all 15 loads: the game opens the file by disc sector, not by name. It reads C8
bytes, then the table (entry count times 58), seeks to the data start, reads the whole data area at once,
and closes the file. Some loads use synchronous calls and some asynchronous, with the same sequence.

Once in RAM the game fills word 54 of every entry, which is zero on disc, so it is a run-time field. It later
changes word 48 in some entries (confirmed, seen on 2 of 14 loads sampled). Its meaning is unknown; probably
it turns an offset into an address (guess).

The data area is seen in RAM as stored for most loads. In AUX_ZRDR the game was already rewriting it in
place at the first sample. So a type's bytes in RAM are not evidence of its layout on disc.

## For the parser

- Check the CRC. It makes damage visible before a type's own parser runs.
- ASST and ISLE: the wrapper and object tables are known ([parts.md](parts.md)). Nothing else inside a type is.
