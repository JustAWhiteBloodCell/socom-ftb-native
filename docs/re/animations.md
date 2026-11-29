# BONE entries: animation clips

FTB2 only. Evidence: `tools/re/check_animations.py` on all 4 entries (466 clips, 8,343 tracks), no exceptions; live,
`tools/harness/watch_animation.py` on two frames of one mission, and `tools/harness/watch_walk.py`, 39 of 39 claims. Little-endian.

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | Begin and end of a list of unknown things | unknown |
| 10, 14 | Begin and end of the clips, 60 bytes each | confirmed |
| 20, 24 | Begin and end of the blends, 40 bytes each. The clips of blends follow 10 bytes after the end | confirmed |

A clip:

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | Begin and end of its tracks, 16 bytes each | confirmed |
| 1C | Of an empty clip: offset of its blend. Else 0 | confirmed |
| 20 | Byte: number of frames | confirmed |
| 22 | Byte: number of tracks | confirmed |
| 24 | Hash of its name, different in all clips of an entry | confirmed, see [animsets.md](animsets.md) |
| 2C | Length in seconds | confirmed |
| 30 | 100 times the length by 34, where that is not 0 (checked for clips of blends) | confirmed, not used |
| 34 | How far one turn of it carries a character, 0 if it stays in place | confirmed, live, for clips of blends |
| 58 | Low 10 bits: the number that animation sets call it by | confirmed, see [animsets.md](animsets.md) |
| others | Unknown | unknown |

Of the 368 in the list 72 are empty: no frames, no tracks and no length. Each has a blend. 98 more clips are only part of blends; a
clip of a blend has the number of the first blend it is in.

A blend:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | D1D1D1D1; in memory, the address of the clip it belongs to | confirmed; address one-off |
| 04 | Number of its clips, 1 to 3 | confirmed |
| 08, 0C | Lowest and highest speed. The lowest is the first clip's, or above it in 3 of 72 | confirmed |
| 10 | 12 bytes for each clip: its offset, and its lowest and highest speed | confirmed |

Speeds go up; a clip's range overlaps the next one's, or touches it in 3 blends, and never the one after (confirmed).

A track:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Hash of a node of the skeleton | confirmed |
| 04 | Start of its positions, three signed 16-bit values each, in 256ths of a unit | likely |
| 08 | Start of its rotations, four signed 16-bit values each: x, y, z, w, of length 32767 | confirmed |
| 0C | Number of position values (low half) and rotation values (high half): of one key, or of one for each frame | confirmed |

## How it is played

Live, 5 of 7 characters were in the pose of a stored clip: half of their bones or more within 0.0002 in every element
of the rotation, between frames too (confirmed). The order x, y, z, w was right; the only other order tried was off by 0.5 and more. The other two were in
no clip's pose, perhaps between two. Single bones can be off in others: the game turns some itself (likely).

One-off, with one clip over 2.8 seconds: the frame is the time times the number of frames divided by the length, the last
frame leads back to the first, and between frames the rotations are mixed evenly and made to have length 1 again
(likely). Whether every clip repeats is not known.

One-off, two characters in that clip: the first bone's position is its track's, within 0.001 units, as if the root were at zero. The other bones
keep the position of the rest pose, not their track's (0.0003 against 0.0035). The root's track has positions that
change; they are left out of the pose and probably move the character (likely).

## Blends: how walking is played

Watched on the player, walking forward, back and sideways at 4 to 64 units a second in three stances, 36 walks, 11 of them with two
clips at once (confirmed, in one mission):

- The speed picks the clips. In the part of two ranges that overlaps, both are played: with speed s, the second one's
  lowest speed a and the first one's highest b, the second's weight is (s - a) / (b - a), and the first's is the rest.
- Both are at the same place in their turn. That place advances by speed / distance (34) turns a second, for two clips the mean by their
  weights. All 36 rates were within 0.2%. Time of a frame as in [gameplay-player.md](gameplay-player.md).
- Crawling back plays the clip of crawling forward backwards. How the game knows is unknown.
- The pose drawn is the rotations of both mixed by weight, bone by bone: half of the bones within 0.0012 in three walks. Either clip alone
  or the weights exchanged are off by 0.026 and more.

The player's object has the clips being mixed from 1058 on, in steps of 24 (hex): the address of a clip, its weight at 4 and its place in its turn
at C (confirmed by the script's use). Standing still, one clip in its own length.

The ends of the ranges of walking forward and back are the player's top speeds, 65 and 37 (one-off), which were measured
on their own.

Not watched: diagonal walks, other characters, swimming and the other blends whose clips stay in place (18 clips),
starting, stopping, and how the game goes from one animation to another.
