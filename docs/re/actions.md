# ACTN entries: which level nodes a mission starts without

FTB2 only. Evidence: `tools/re/check_actions.py` on all 55 ACTN entries (1,608 records); live,
`tools/harness/watch_actions.py` in one mission. Little-endian.

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04, 08 | 14, and twice the end of the list that starts there | confirmed |
| 0C | Zero | confirmed |
| 14 | Offsets of the records, which follow the list and fill the entry | confirmed |

A record is 100 bytes:

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | A class marker, and zero | likely, confirmed |
| 08 | Hash of the node it is about, or 0 | confirmed |
| 0C | Hash of a node, the first one again in 143 of 144 | unknown |
| 10 | Hash of another node, in 144: the one that takes its place later (guess) | unknown |
| 58 | Bit 27: the node starts hidden. The low bits are the record's number in most | confirmed |
| 4C | FFFFFFFF, or what looks like a mask of variants | guess |
| others | Unknown | unknown |

1,338 of the 1,896 hashes name a node of the same directory's level; the rest probably name nodes of other variants.

## The rule

A mission starts without the first node of every record with bit 27, and without the other node of every record that
has one different from the first. In the one mission watched the game hid exactly 64 nodes, all 64 of them by this rule (61 by
the bit and 3 as other nodes), and showed none that the file hides (confirmed for that mission). The rule names 67: 3 more were
shown all the same. Their records belong to groups of which the mission seems to pick one (guess), so this is not in
the ACTN entry. In a state from just before, with the level loaded, nothing was hidden yet.

Read from the code in RAM (likely): the game goes through the records and shows or hides up to three nodes by a
record's state. How missions change the state later is not known. A multiplayer level has one ACTN entry for each kind of game.
