# Textures that move

FTB2 only. Evidence: `tools/re/check_scrolls.py` on all 462 parts (451 records), no exceptions; live,
`tools/harness/watch_scrolls.py` at two places in one mission.

Word 34 of a part's header ([parts.md](parts.md)), counted from the part's start, is where a table starts. It is made of records
of 24 bytes and then 64 bytes, up to the second object table. If there are records, the first 24 of the 64 are zero
(confirmed; that the rest is empty too is likely).

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Word 08 of a mesh of the same entry, its hash | confirmed |
| 04 | Low half: which of its state blocks. High half unknown | confirmed |
| 08, 0C | Speed of u and v, in textures a second | confirmed |
| 10, 14 | FFFFFFFF and 0 | confirmed |

450 of the records are in levels. Live, all 33 records' blocks moved and no other did. In each step the floats at 110 and 114 of
the state block, zero on disc (one-off), changed by speed times time within 0.006 of a texture. They wrap at 1. Read from the code
in RAM: they are added to the offset at 108 and 10C when a block is drawn, after the scale, and 64 of them can move at a time
(likely). The game's table also held one whose mesh is not the level's; where it comes from is not known. While a message is
shown they stand still (one-off).
