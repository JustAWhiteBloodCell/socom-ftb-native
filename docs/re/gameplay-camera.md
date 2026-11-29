# Gameplay: camera

State and addresses: [gameplay-state.md](gameplay-state.md). Evidence, unless said otherwise:
`tools/harness/watch_gameplay_camera.py`, 14 of 14 claims. One mission, third person only.

| Finding | Confidence |
|---|---|
| The wanted eye is rigid in the player's frame: **3.99** right and **17.75** behind, with no lag when turning or moving | confirmed |
| Its height above the feet, standing still: 19.7 standing, 13.25 crouching, 9.0 prone. Moving, it bobs: 18.9 to 19.6 standing | confirmed for the first |
| The height follows a bone of the character (it bobs with the animation), not a fixed number | guess |
| At rest it looks 1.7 degrees down, along the facing direction | confirmed |
| After right on the pad is pressed (free look, a toggle), stick y pitches at 60 degrees/s at full stick, up for up, from **-70.6** to **59.4**. Stick x still turns the player, at the standing rate. | confirmed; x one-off |
| Without free look, stick y never pitches | confirmed |
| Projection: scale 1.571 and 2.7724 (39.7 degrees high, 65.0 wide), near 4, far 1000. 2,210 of 2,315 draws of a frame | confirmed |
| A second projection, near 20, is used by 58 draws, probably the sky | guess |

Where the offsets and limits come from: [gameplay-zrdr.md](gameplay-zrdr.md).

Pitched, the eye turns about a point near the head and comes closer. Right, up and back from the feet, standing
(one-off): level (3.99, 19.7, 17.75), -24 degrees (3.82, 26.0, 11.8), limit (3.58, 32.7, -2.6); up 20 (3.84, 13.5, 16.5),
limit (3.61, 6.9, 9.8). The formula is unknown. On steep ground the pitch also changed without input (one-off).

**Walls**: backing into a wall, the eye used for drawing (09BC95F4) was pulled in to as little as 6.9 behind and 0.5 to
the right, while the wanted eye (09BC7E8C) stayed at 17.75 (one-off). How it is computed, and from which polygons, is
unresolved. In the open the two differ by at most one frame's movement.

The eye read at any time may belong to the frame before the matrix: 09BC95F4 then appears to lag by one frame.
