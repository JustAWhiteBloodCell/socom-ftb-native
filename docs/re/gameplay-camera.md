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

## Fireteam Bravo 1

UCUS98615, `ftb1-play.ppst`, scratch scripts (`.harness/f1eyes.py`, `f1crouch.py`, `f1pitch2.py`), each also run on
Fireteam Bravo 2's mission state, whose numbers it reproduced (3.99, 17.75, the crouched table and the pitched points
above within 0.1). Eye at 08D2A7E8, its matrix at 08D57790, the player's facing at 08D2A940 (rows right, up, back),
position at 08D55360. One run each, so `likely` at most.

| Finding | Confidence |
|---|---|
| The eye is **3.96 right and 18.17 behind** crouched and still, 18.35 standing, and **13.12 prone** (FTB2 3.99 and 17.75 in every stance), in the player's frame (08D2A940) | confirmed, `tools/harness/watch_ftb1_player.py` |
| Standing still it is 19.76 over the position (FTB2 19.66); prone 8.91 (9.03) | likely |
| Crouched and still it settles at **one of three heights**, each steady for seconds: 12.77 (4 of 6 stops after walking 0.6 to 1.5 s forward or back), 13.25 (once, after 1 s forward), and 13.92 to 14.00 (from the saved state, and after 0.3 s). Where it stood did not decide it (the same slope gave 12.77 and 13.25). So probably the still clip it settles in (`guess`); which clip, and what picks it, was not found. FTB2's is 13.25 every time | one run of seven stops, `.harness/f1still.py` |
| Crouched and moving it rises as FTB2's: 17.21 at 7.8 a second, 17.68 at 23, 18.72 at 42, 18.88 at 60, 19.18 going back at 35 (FTB2 by the same script 16.68, 17.44, 18.77, 18.85, 19.17). It also goes 0.15 farther back (18.32) | likely |
| At rest it looks 1.73 degrees down, as FTB2 | likely |
| **Projection: scale 1.4281 and 2.5202** (43.3 degrees high, 70.0 wide), near 4, **far 800**: 714 of 832 draws of a frame; the rest use far about 6,560. FTB2's is 1.571 and 2.7724, far 1000, so FTB1 sees wider, and its sight's 800 is its far plane | confirmed, `tools/harness/watch_ftb1_player.py`, the display list of one frame from `ftb1-play.ppst` |
| **Pitched, it moves the other way along the facing.** Looking up it comes down and forward: (right, up, back) 13.1 degrees (3.86, 15.37, 13.34), 27.9 (3.75, 11.74, 8.26), 42.6 (3.66, 8.98, 3.59), 57.4 (3.59, 7.05, -0.41), limit 59.44 (3.58, 6.85, -0.90). Looking down it rises and goes back: -14.7 (3.86, 23.54, 20.05), -29.4 (3.76, 27.13, 22.22), -44.2 (3.68, 29.88, 24.79), -59.0 (3.61, 31.78, 27.68), limit -70.56 (3.59, 32.67, 30.02). FTB2's by the same script: up 59.44 (3.61, 6.75, 9.82), down -70.56 (3.58, 32.63, -2.62) | likely, one run |

In the engine the camera takes the game's points (`sim::viewOf`, `Rules::eyePoints`, FTB1's from the table above), nearer by
stance as each game's eye is (`Rules::eyeNearer`, by the eye's height), and so do the player's sight and lock-on. A mission is
drawn with its game's projection (`game::Profile::viewScale`). The player's shots start at the body as below (`Rules::shotStarts`), each game's from its own
row of the table.

## Sight and shots, both games

A shot in each game, from saved states with the rifle (FTB1 `ftb1-o39-free.ppst`, FTB2 `mission-stand.ppst`), stance
changed with triangle and the rifle raised by a first tap of cross; scratch scripts `.harness/o42start.py` (FTB1: stops
in the routine that reads the weapon's accuracy, at 089DD610, found by gameplay-re, and reads the start at a1+104 and
the way at a1+110), `.harness/o42f2rays.py` (FTB2: the ray written at 08E0163C, start and end, after each of 4 shots
in each stance).

| Finding | Confidence |
|---|---|
| **The sight** is a line from the camera's eye along its axis, 800 long in FTB1 (08DCC1E4, start and end; FTB2's was not looked for). Where it first meets the world is kept (FTB1 08DCC280, FTB2 09BCC25C): on the axis within 0.01, 64 to 185 along it in the places tried | likely: the point in both games, one place and three stances each |
| **A shot starts at the body**, in the middle (0 to the right, not the eye's 3.96) and a little ahead, at a height by stance. From the feet, up and ahead: FTB2 standing 15.90 and 3.50, crouched 9.20 and 3.50, prone 4.00 and 4.54; FTB1 16.00 and 3.02, 9.30 and 3.22, 4.19 and 4.89 | likely: the same in every shot of a stance, both games; one place each, at rest, the view not pitched |
| **It aims at where the sight meets the world**: FTB1's way, read before the scatter turns it, points from the start at that point within 0.001 degrees in all three stances. FTB2's ray, read after the scatter, is 0.1 to 3.2 degrees off that line, shot by shot, more standing, as its scatter is ([weapons.md](weapons.md)) | FTB1 likely, three shots; FTB2 likely, 12 shots |
| The shot's ray is 800 long in both | likely |

Not looked at: whether the start moves with the view's pitch or while going, where a shot aims when the sight meets
nothing within 800, and what the enemies' sight is.

