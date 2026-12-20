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

The formula for the moving curves is unknown. The rows are standing. **At half speed each stance turns by its share of the
still rate**: crouching 0.75 of the row (0.5132 at 71 counts, 1.7853 at 102), prone 0.5 (0.3421, 1.1902). At full
speed crouching turns as standing does and prone half of it. Confirmed: write breakpoints on the facing (09BCB610) per
frame, every frame within 0.0002, `.harness/f2half.py` (scratch). The engine had crouching at half speed turn as
standing, 33% too fast, until this was seen.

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
first scripts were scratch (`.harness/f1*.py`, not kept). `tools/harness/watch_ftb1_player.py` reproduces the rows marked
confirmed, each per update by a write breakpoint on the position or the facing; the rest are at most `likely`. Every number was read by the
same script on Fireteam Bravo 2's mission state too, and **the games are compared through that script**, not through
the numbers above: it reads 0.990 of each FTB2 speed (64.37 for 65, 36.64 for 37, 10.893 for 11).

How: the position is at 08D55360 in that state, the facing at 08D2A940 (a matrix, rows right, up, back, within 0.6
degrees of the way it walks), the camera's eye at 08D2A7E8, its matrix at 08D57790, the frame time a float at 08C422DC
(0.0163 to 0.0170 s). A write breakpoint on the position or the facing stops once per update; the change over that
frame's time gives speeds and turn rates, each frame within 0.01% unless said.

| Finding | Confidence |
|---|---|
| **Forward: 64.370** going down a gentle slope (0.04 to 0.13 of the way), 64.365 to 64.375 in five headings, as FTB2's 64.37. Any climb slows it: 64.30 rising 0.01 to 0.05, 63.0 rising 0.12 to 0.17; how is not worked out, nor whether level ground is the full speed | confirmed, `tools/harness/watch_ftb1_player.py` |
| **What sets the top speed**: the stance's speed for the way (65 ahead) times the stick's size (0.99 at full), times a factor of the character at +0x404 where it is under 1. At MOROCCO_CONVOY's start that factor is 0.96 and the top speed on level ground 61.79; written 1, it is 64.37. On a slope a factor of the ground's normal is squared in too. What sets +0x404 is the weight carried, below | the factor confirmed, `tools/harness/watch_ftb1_creep.py`; the rest likely, the reader's notes |
| **The weight carried**: +0x404 is 1 − 0.2 × ((weight − 50) / 100), held between 0.8 and 1, set again whenever the weight changes, and 1 when a character is made. The weight is the sum of what is carried, each weapon's in its WEAP record (the upper half of the word at 158, in thousandths), with 50 for an empty first weapon's place and 20 for an empty second's. MOROCCO_CONVOY's player carries 50 and no second weapon, 70 in all: 0.96. P311 carries 45 and P341 55, of which only 50 is in weapon records (O63); the other starts 1 | the reader's notes, from the code (likely); the record's weight read from the disc equals the one PPSSPP holds for MOROCCO_CONVOY's first weapon; the engine's top speed there 61.80, the game's 61.79, `socom_play MOROCCO_CONVOY --do 240,0,1,-` with `SOCOM_TRACE=1` (confirmed for that mission). FTB2 has no such factor (the reader, likely) |
| **Speeding up** from rest is the FTB2 rule (*Starting*, the gain's 5 and 1000): 5.28 a second in the first frame, then 5.0, 4.6, down to 2.35 and up again, at the wanted speed from the 19th frame | likely: matches the formula within 0.05 a second over 19 frames, one run |
| Backward: 36.645 going down a gentle slope, 36.640 to 36.649 in eight headings, as FTB2's 36.64; climbing it is slower too | confirmed, `tools/harness/watch_ftb1_player.py` |
| Half stick forward 24.2 (FTB2 24.61), and prone forward 10.75 (FTB2 10.89), both only on the slope | likely, one run each |
| Turning in place, crouched, by t = counts past the dead zone over 103: **0.46438 t + 2.32201 t^5, at most 2.3220 rad/s** (10 points from 7 to 96 counts within 0.0001; 102 counts gives 2.3220, where the curve would give 2.67). FTB2's is 0.64138 t + 2.30563 t^5, and reaches 2.831 | confirmed, `tools/harness/watch_ftb1_player.py` at 7, 32, 71 and 102 counts; the other points likely, one run |
| Standing turns 4/3 of that, prone 2/3, the cap with it (3.0960, 1.5480 at 102 counts), as FTB2's stances | confirmed, `tools/harness/watch_ftb1_player.py` at 102 counts |
| Turning while going forward, rad/s, crouched; standing the same at full speed, prone half; at half speed each stance by its still share (standing 4/3, prone 2/3), as FTB2 (above) | likely, one run |
| The stick at x moves FTB2's and FTB1's counts alike: (x*128) - 25 | likely, from the counts above |
| Free look (right on the pad): stick y pitches at **49.27 degrees/s**, every frame, to 59.45 up and -70.56 down; at rest -1.73. FTB2's limits and rest read the same by this script; its rate is 60 | confirmed, `tools/harness/watch_ftb1_player.py` (down it reads 49.32, within 0.1%) |
| Triangle goes crouch, prone, stand, crouch, as FTB2. The eye's height over the position settles at 8.91 prone, 19.76 standing, 13.254 crouched (FTB2 9.03, 19.66, 13.254) | confirmed, `tools/harness/watch_ftb1_player.py` for prone and standing; crouched likely (it settles at one of three, gameplay-camera.md) |
| A change of stance takes about as long as FTB2's: 90% of the eye's move in 1.20, 1.00 and 0.73 s (crouch to prone, prone to standing, standing to crouch) against 1.00, 0.97 and 0.71 in FTB2's clock. The first started from an eye of 14.0, not 13.25, which may explain its 0.2 s | one run |
| The camera's eye, crouched and still: 3.96 right, 18.17 behind in the player's frame (FTB2 3.99, 17.75); 17.76 was first read along the world's axes, which the heading turns. Moving crouched it rises to 18.9, as FTB2's | confirmed, `tools/harness/watch_ftb1_player.py` for the eye still; moving likely, one run |
| Stick left or right turns in place, as in FTB2 | likely |

| counts | 7 | 13 | 20 | 32 | 45 | 58 | 71 | 83 | 90 | 96 | 102 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| still | .0315 | .0587 | .0908 | .1510 | .2398 | .3930 | .6815 | 1.1632 | 1.5885 | 2.0660 | 2.3220 |
| moving | .0419 | .0769 | .1163 | .1820 | .2589 | .3574 | .5028 | .7137 | .8909 | 1.0875 | 1.3372 |
| half forward | .0305 | .0533 | .0764 | .1157 | .1702 | .2557 | .4125 | .6871 | .9435 | 1.2435 | 1.6381 |

`game::Ftb1::rules()` holds these: FTB2's numbers but the still curve and its cap, the moving table (half forward as
standing, 4/3 of the row) and the pitch rate. Not measured: how slope slows the walk, the eye while pitched, and the turn
when the stick is not exactly at these counts (the engine interpolates between them, ours).

## Wrong turns

- Gravity was first put at 240. The frame time had been paired with the wrong step, which scatters by 10%.
- Turning was first measured over 0.8 s windows, which is off by up to a frame; per frame it is exact.
- FTB1's forward speed first read 2% under FTB2's: it was measured up a slope. Going down a gentle one it is the same.
- The kept check first sampled every 1/60 s and paired each change with the frame time after it: turning read up to 1.2%
  low. Per update, by a write breakpoint, it is exact. It also first took frames whose rise was under 2% as level, which
  kept frames of the player against something, and read backward at 30.7.
- FTB1's stance changes first read 1.5 times as long as FTB2's: FTB2's time was summed from one frame time per sample of
  1/60 s, where it often runs two frames. Its own clock (08CF33DC) gives the times above.
- A matrix at 08D2AF70 turns with the player in place but not while it walks: it is not the facing (08D2A940 is).
