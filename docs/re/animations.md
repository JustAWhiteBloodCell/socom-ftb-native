# BONE entries: animation clips

FTB2 only. Evidence: `tools/re/check_animations.py` on all 4 entries (368 clips, 6,259 tracks), no exceptions; live,
`tools/harness/watch_animation.py` on two frames of one mission. Little-endian.

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | Begin and end of a list of unknown things | unknown |
| 10, 14 | Begin and end of the clips, 60 bytes each | confirmed |
| 20, 24 | Begin and end of another list, perhaps of events | unknown |

A clip:

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | Begin and end of its tracks, 16 bytes each | confirmed |
| 20 | Byte: number of frames | confirmed |
| 22 | Byte: number of tracks | confirmed |
| 24 | Hash of its name, different in all clips of an entry | confirmed, see [animsets.md](animsets.md) |
| 2C | Length in seconds | confirmed |
| 58 | Low 10 bits: the number that animation sets call it by | confirmed, see [animsets.md](animsets.md) |
| others | Unknown | unknown |

72 of the 368 have no frames, no tracks and no length.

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
