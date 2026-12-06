# Gameplay: tick, stick, movement

State and addresses: [gameplay-state.md](gameplay-state.md). Evidence, unless said otherwise:
`tools/harness/watch_gameplay_player.py`, 42 of 42 claims. World: y up. Distances in the units of the level files.

## Tick (O2)

| Finding | Confidence |
|---|---|
| One update per drawn frame. No fixed step, no catching up, no splitting of a long frame | confirmed |
| A frame's time is the difference of a microsecond clock between frames, in seconds, at most **0.125** | confirmed |
| Not locked to the vertical blank in the mission: frames take 11.0 to 13.5 ms here, about 80 a second | confirmed, in PPSSPP only |
| The player moves speed x frame time in one step, for times from 13 ms to 125 ms | confirmed |
| What a frame does uses the time of the frame before it: taken so, rates are constant to four digits; taken otherwise they scatter | confirmed |

The test for the clamp puts the game's stored clock back and looks at the next frame: 30 and 90 ms are passed on, 120 ms
and 2 s become 0.125 s. Frame rates on a real PSP are unknown, as PPSSPP only estimates GPU time; 30 is a `guess`.

So there is no tick to copy. The engine needs a fixed step of its own, and what is below is in units per second. Whether
results depend on the step size was checked only for straight movement.

## Stick

The game reads a stick byte (0 to 255, 128 the centre) per axis. Up and left are low.

    deflection = max(min(|byte - 128|, 127) - 25, 0) / 103        from 0 to 102/103

| Finding | Confidence |
|---|---|
| The formula, on both axes | confirmed |
| Byte 0 gives 102/103, not 1 | confirmed |
| The dead zone is per axis, not of the pair | confirmed |
| Movement needs a squared deflection over 0.001: three counts past the dead zone do nothing, four move. Turning has no such limit | confirmed |
| With L, x is sidestepping; a deflection pair longer than 1 is scaled to 1 | `likely`: diagonal (-1, 1) gave 45.96 on both axes, 65.0 in all |

## Movement

Stick y moves along the facing direction, stick x turns. Speed = deflection x maximum:

| Maximum, units/s | Standing | Crouching | Prone | Confidence |
|---|---|---|---|---|
| Forward | 65 | 65 | 11 | confirmed |
| Back | 37 | 37 | 11 | confirmed (crouching one-off) |
| Sidestep (L) | 65 | 65 | 5.5 | confirmed (crouching one-off) |

- Holding R multiplies forward speed by 0.6 (confirmed). It is target lock ([gameplay-zrdr.md](gameplay-zrdr.md)); an
  earlier note called it firing. Holding cross does not slow the player (one-off). Circle does a little (one-off).
- Back combined with sidestep is a mix of the two maxima by the angle (`likely`; the mixing was not measured).
- Crouching, the character runs as fast as standing and the camera rises to the standing height while it moves.

**Starting** is gradual, **stopping** is not (confirmed):

- Full speed forward takes 0.33 s, half speed 0.17 s, back 0.24 s, always snapping to the target at the end.
- Released at full speed, the player is below 5.5 units/s within two frames. It then drifts by a few units/s for half a
  second, probably from the stopping animation (`guess`); released at half speed it is at 0.
- The gain per second depends mostly on what is still missing, r = target - speed. Read off the three curves (`likely`,
  the formula is unknown; just after the press it is lower at small targets):

| r | 60 | 50 | 34 | 24 | 17 | 13 | 11 | 9.5 | 7.5 | 5.4 | below 4 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| gain/s | 305 | 275 | 200 | 165 | 141 | 140 | 141 | 155 | 170 | 212 | reached in the next step |

Reversing from full forward to full back takes about 0.43 s, through 0 (one-off).

## Turning

Turning is immediate: no build-up and none left after release (one-off for the release).
With t the deflection of x, standing still:

    rate = scale x (0.64138 t + 2.30563 t^5)  radians/s        scale 4/3 standing, 1 crouching, 2/3 prone

Confirmed at six deflections, each frame within 0.1%, and at one per stance. The fit over 18 deflections leaves 0.00003
rad/s; exponents 4.8 and 5.2 leave 0.013. At full stick that is 216, 162 and 108 degrees/s.

Moving at full forward speed the curve is another one, the same standing and crouching and half of it prone. Measured
per frame (`likely`; the point at 71 counts is confirmed), rad/s, by counts past the dead zone (t = counts/103):

| counts | 7 | 13 | 20 | 32 | 45 | 58 | 71 | 83 | 90 | 96 | 102 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| moving | .0578 | .1061 | .1604 | .2492 | .3481 | .4671 | .6322 | .8614 | 1.0493 | 1.2550 | 1.5137 |
| standing still | .0581 | .1080 | .1669 | .2746 | .4226 | .6556 | 1.0680 | 1.7337 | 2.3131 | 2.9593 | 3.7747 |
| half forward | .0562 | .0981 | .1405 | .2120 | .3078 | .4477 | .6842 | 1.0759 | 1.4320 | 1.8435 | 2.3804 |

The formula for the moving curves is unknown.

## Stance

Triangle, tapped: crouch, prone, stand, crouch (confirmed by `watch_gameplay_state.py ISO stances`). Prone is reached
about 0.8 s after the press (one-off). Holding it does nothing more. No jump was found: each button was held for 1 s,
standing and running, and none raised the player (one-off). Climbing is below.
Right on the pad toggles free look ([gameplay-camera.md](gameplay-camera.md)). What the other buttons do is in
[gameplay-zrdr.md](gameplay-zrdr.md). The turn law above, in the game's own values, is there too.

## Climbing: none

| Finding | Confidence |
|---|---|
| A ledge of 8 to 60 is not climbed, walking at it with Square, Cross, Triangle or Circle pressed, and nothing is offered there. A step of 5 is walked up | confirmed, `tools/harness/watch_gameplay_climb.py`, 3 of 3 claims in the first mission |
| AUX_ZRDR has heights for climbing, 1.3, 2.15 and 2.65, which are in memory times ten. Nothing read them beside five such ledges, with nine buttons | one-off |
| No text of the disc names a ladder but those of clans, no name of a node that is written out has one, and no record of ACTN ([actions.md](actions.md)) is one: the ways there are 0, 2, 4, 9, 10, 11 and 13, of which 4 and 9 are only in multiplayer | one-off, static |
| The kinds of cells ([gameplay-ai.md](gameplay-ai.md)) on the disc are 0 to 7 and 9 to 12. At 145 places of the first mission on kinds 1, 2, 4, 5, 6, 9 and 12, four ways each, nothing was offered | one-off |

The program has words for climbing and for sliding down a ladder, and the paths a name for each. That they are left from an earlier game is a guess, and so is
that FTB2 has no ladders at all: that it has none was looked for and not seen.

## Falling

Velocity changes by 235 units/s^2 downwards, then the height by the new velocity, both x frame time (confirmed: -235.00
on every frame). The move state is 2 while falling and 12 for over a second after a fall of 150 units (one-off).

| Finding | Confidence |
|---|---|
| Landing takes health by how fast the player falls: about 0.01475 for each unit a second above 170 (a drop of some 61). Dropped from 30 to 200 above the ground in the first mission: none at 30 and 60, then 0.167, 0.359, 0.506, 0.700, 0.849 and 0.991 at 70 to 120 (within 0.02 of that line, closer than to one by height), and dead from 140 on | one-off, ten drops; the player put up by the harness, flat ground |
| A drop of 120 plays .BONE_BRK_1, those of 8, 30 and 60 only the landing (the gameplay session) | one-off; the engine plays the sound of pain instead |

## Object

Offsets in the player object (09BCB580 in the state). Characters share the class: others were seen to have the same
layout at the same distances (one-off).

| Offset | Meaning | Confidence |
|---|---|---|
| 18 | Position, at the feet. Changing it moves the player and all copies of it; none of seven other copies do | `likely`, one-off |
| 30 | Velocity in the player's frame: right, up, back | confirmed by the scripts' use |
| 3C, 74 | Velocity in the world | likely |
| 60 | Rotation as a quaternion | likely |
| 90 | 4x4 matrix: rows right, up, back, position | confirmed by the scripts' use |
| 368 | Low 5 bits: move state. 1 ground, 2 falling, 5 sliding, 6 another kind of falling, 12 landing | 1, 2, 5 confirmed, rest guess |
| 390, 398 | Ground moved in the last step | likely |
| 618 | Stance: 1 standing, 2 crouching, 3 prone | confirmed |

Frame time 08CF33D8, its clock 08CF33DC, stick bytes 09B5CFD8.

## Fireteam Bravo 1

UCUS98615, from the saved state `ftb1-play.ppst` (crouched, in the open, on ground that climbs about 0.14 a unit). The
scripts were scratch (`.harness/f1find.py`, `f1write.py`, `f1eye.py`, not kept). So all of this is at most `likely`.

How it was measured: the player was found as the floats that move with the stick, with the position at 08D55360 in that
state. The frame time is a float at 08C422DC (0.0163 to 0.0170 s, changing every frame). A write breakpoint on the position
stops once per update, and the distance moved over that frame's time gives the speed. **The same script on Fireteam Bravo
2** (09BCB598, 08CF33D8) reads 0.990 of every speed above: 64.37 for 65, 36.64 for 37, 10.893 for 11. So the two games
are compared through it, not through the 65.

| Finding | Confidence |
|---|---|
| Backward at full stick, crouching or standing: 36.64 to 36.65, each frame within 0.07. **The same as FTB2's** (36.64 by the same script) | likely, one run each |
| Forward at full stick, crouching or standing: 63.15, moving between 62.3 and 64.1 along the slope, against 64.37 flat in FTB2. In four other headings it was 61.8 to 64.3 (6 frames apart). So either a little slower or slowed by the slope. Not settled, and needs flat ground | one run each |
| Prone forward 10.75, against 10.89 in FTB2: 1.3% slower | one run |
| Half stick forward, crouching: 24.2, against 24.61 in FTB2 | one run |
| Stick left or right turns the player in place and does not move it, as in FTB2 | one run each stance |
| One press of triangle from crouching goes prone (the prone speed); after a second press the speeds are crouching's again. Whether that is standing was not seen, so "standing" above means two presses | one run |
| The camera's eye, crouched and still: 3.96 right, 17.76 behind, 14.0 above the position. FTB2's is 3.99, 17.75 and 13.25 above the feet; whether 08D55360 is at the feet was not checked. Crouched and moving it was at 18.9, as FTB2's rises to 18.9 | one run; eye at 08D2A7E8 and two copies |

Not measured: the turn rates (the matrices tried were not the facing), pitch and its limits, and how long a stance change
takes. Until they are, `game::Ftb1::rules()` stays an error. Every speed differs from FTB2's by at most 3%, and backward
not at all. So the profile can probably take FTB2's movement numbers once the turn and camera numbers agree as closely.

## Wrong turns

- Gravity was first put at 240. The frame time had been paired with the wrong step, which scatters by 10%.
- Turning was first measured over 0.8 s windows, which is off by up to a frame; per frame it is exact.
