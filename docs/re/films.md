# Films (PMF)

FTB2. Static: `tools/re/check_films.py`, all 17 files of the disc (15 films, and an icon twice), no exceptions. Of FTB1's 7, three have another word in the frames of sound.
Big-endian, but for what MPEG says.

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | `PSMF` and 0012 or 0014 | confirmed |
| 08, 0C | Where the stream starts, 800, and its size, the rest of the file | confirmed |
| 54, 5A | Times of its begin and end, 6 bytes each, in 90,000ths of a second | confirmed, by the number of pictures |

The stream is an MPEG program stream: packs (1BA), system headers (1BB), padding (1BE) and 1BF, which hold nothing that is needed, and

- **picture** (1E0): H.264, each unit of it after the mark 00 00 00 01 09. As many as the times have at 30000/1001 a second, give or take two (confirmed)
- **sound** (1BD): 4 bytes, then one stream of frames: 8 bytes, 0FD0 2845 and zeros, and 560 bytes of ATRAC3plus. The low ten bits of 2845 and one, times 8, are the 560, and the next three say 2 channels
  (confirmed sizes; that it is the format of [sound-list.md](sound-list.md) is likely, as it decodes). As long as the picture to 0.2 s (confirmed). The icon has none.

Pictures are 480 by 272 (decoded, `disc_films`). Their colors are taken to be BT.601 with the smaller range, which nothing says (guess).
