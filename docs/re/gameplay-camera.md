# Gameplay: camera

State and addresses: [gameplay-state.md](gameplay-state.md). Evidence, unless said otherwise:
`tools/harness/watch_gameplay_camera.py`, 14 of 14 claims. One mission, third person only.

| Finding | Confidence |
|---|---|
| The wanted eye is rigid in the player's frame: **3.99** right and **17.75** behind, with no lag when turning or moving | confirmed |
| Its height above the feet, standing still: 19.7 standing, 13.25 crouching, 9.0 prone. Moving, it bobs: 18.9 to 19.6 standing | confirmed for the first |
| **Crouching and moving it rises**, while the stance stays crouching (618 is 2): going forward its height came to 16.8 at 8 units a second, 17.5 at 25, 18.8 at 40 and 18.9 to 19.0 at 52 to 64, as high as standing; backward at 37 it was 19.2. It takes about 0.4 s to get there from 13.25. Stopped after running, it stays up about 0.25 s as they slow, and is back at 13.25 some 0.75 s later. Turning in place it barely moves (14.4) | confirmed: `.harness/gp/crouchcam*.py` (not kept), one run at each speed, in the first mission |
| The height follows a bone of the character (it bobs with the animation), not a fixed number | guess |
| Standing still with the weapon up after a shot (clip 7), the eye is 19.06, not 19.66, and 19.66 again when it is lowered (clip 5): 0.6 lower, as the hips are (10.7 against 11.3). Right, back and pitch stay | one-off, `.harness/clay/eye7.py` (scratch), from the saved state standing in the first mission; the engine's picture after it within some 3 of 816 pixels |
| At rest it looks 1.7 degrees down, along the facing direction | confirmed |
| After right on the pad is pressed (free look, a toggle), stick y pitches at 60 degrees/s at full stick, up for up, from **-70.6** to **59.4**. Stick x still turns the player, at the standing rate. | confirmed; x one-off |
| Without free look, stick y never pitches | confirmed |
| Projection: scale 1.571 and 2.7724 (39.7 degrees high, 65.0 wide), near 4, far 1000. 2,210 of 2,315 draws of a frame | confirmed |
| A second projection, near 20, is used by 58 draws, probably the sky | guess |

In the engine `sim::cameraHeight` gives the camera that height by the player's speed, between the measured ones in proportion (ours), and the
same going backward and sideways (ours; backward the game's is 0.3 higher). It moves toward it at 12 a second, as for a change of stance (ours).
Pitched, crouching, the eye is where standing puts it, 6.41 lower (seen at -70.6 and 59.4), as the engine had it. **The eye it draws from stays 4.4 over the ground**: crouched and
looking up, the wanted eye goes as low as 0.35 over the feet, but the drawn one (09BC95F4) was at 4.4 from a pitch of 33 degrees on, moved along
the line to a point about 0.81 under the eye's height and 5.0 behind, on the player's middle (right, up, back from the feet: at 33.3 degrees wanted
(3.75, 4.11, 14.72), drawn (3.62, 4.40, 14.39); at 51.7 (3.64, 1.19, 11.41) and (2.63, 4.40, 9.72); at 59.4 (3.61, 0.35, 9.82) and (2.40, 4.40,
8.21); confirmed, one run, on level ground, `.harness/gp/lookup.py`, not kept). So the game shows sky there and not the player. Whether it is
4.4 over the ground under the eye or over the feet was not seen; the engine takes the ground (ours). Standing, it never comes so low. What the AI sees of a player
and where shots come from still use the stance's height.

Where the offsets and limits come from: [gameplay-zrdr.md](gameplay-zrdr.md).

Pitched, the eye turns about a point near the head and comes closer. Right, up and back from the feet, standing
(one-off): level (3.99, 19.7, 17.75), -24 degrees (3.82, 26.0, 11.8), limit (3.58, 32.7, -2.6); up 20 (3.84, 13.5, 16.5),
limit (3.61, 6.9, 9.8). The formula is unknown. On steep ground the pitch also changed without input (one-off).

**Walls**: backing into a wall, the eye used for drawing (09BC95F4) was pulled in to as little as 6.9 behind and 0.5 to
the right, while the wanted eye (09BC7E8C) stayed at 17.75 (one-off). How it is computed, and from which polygons, is
unresolved. In the open the two differ by at most one frame's movement.

The eye read at any time may belong to the frame before the matrix: 09BC95F4 then appears to lag by one frame.
