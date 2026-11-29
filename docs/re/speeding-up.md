# How the player speeds up and slows down

FTB2 (UCUS-98645), the player in one mission, on flat ground. Evidence: `tools/harness/watch_speeding_up.py`, which predicts the
velocity of every frame from the one before. It completes what [gameplay-player.md](gameplay-player.md) says about starting. The states are made by
`watch_gameplay_state.py`.

With v the velocity in the player's frame (to the right and back), a what is aimed at and e = a - v, the velocity changes along e by

    5 |e| + 1000 / |e| * (1 + cos(v, a)) / 2        units a second each second

up to a, and then is a. cos is of the angle between v and a, 0 if one of them is zero. Standing and crouching (confirmed: 470 of 472 frames within a thousandth of the gain).

- It is one law for starting, for more and less speed, for turning round and for steps aside. Turning round the second part is gone while the
  player still goes the old way, starting from rest it is half.
- Aiming at zero is not by this law: the speed is gone within two frames, see gameplay-player.md.
- Crawling, the speed is what is aimed at in the next frame (`likely`, seen while watching animations).
- Controls: without the second part, and with all of it whatever the angle, the frames are off.

The time of a frame's change is that of the frame before, as everywhere ([gameplay-player.md](gameplay-player.md)). Uphill the target is lower and changes
on the way; such runs are left out.

Found by guessing: the gains of reversing at speed were 5 times what was missing, and what was left over in other runs
was 1000 divided by it.

# Going two ways at once

Evidence for this and what follows: `tools/harness/watch_diagonals.py`, 35 of 35 claims, the player in one mission. The stick asks for a
way in the player's frame, with L. Its angle from aside is 0 going straight aside and 90 straight ahead or back. What is asked for is
at most 1 long.

| Finding | Confidence |
|---|---|
| The maximum goes **evenly with the angle** from the one aside to the one ahead or back. Both parts of what is aimed at are that maximum times what is asked for | confirmed at 14 angles |
| Target lock (R) makes it 0.6 of that **in every direction**, not only ahead as gameplay-player.md says | confirmed |
| Going back and aside, standing or crouching, the velocity aside is multiplied **in every frame** by 1 - 28/65 (angle - 10) / 80, after the change above. 28/65 is what back is slower than aside | confirmed: 420 of 420 frames within 0.01; without it half are off by 1.7 |
| That begins when the angle is over 35, in the first frame with (angle - 35) / 55 in place of the rest, and ends below 10. A rest does not end it | thresholds confirmed within a degree or two; the first frame `likely` |
| As it is done per frame, how far aside the player gets **depends on the frame rate**: at 80 frames a second a quarter of what is asked for | follows |
| Crawling goes one way only, at the speed that both together would have on it. Aside to ahead or back when that asks for more than 1.25 of the other, and the other way round; from a rest as from ahead | confirmed between 36 and 40 and between 50 and 52 degrees; 1.25 is a `guess` in between |

Unresolved: whether going ahead ends backing (`guess`: yes), other characters, and what else slows or mixes speeds.

# In water

Where water (material 15) is above the feet, the player aims at 1 - 0.05 x depth of the speed, with the depth of the frame before
(confirmed: 52 frames to 1.65 deep, at most 0.00024 off). Deeper water was not seen, so where that ends is unknown.

# Seen on the way

- Something round stands near (-253, -24, 10) at the mission's start that is not in the level's collision: the player goes around it.
  Probably another character (`guess`).
- Along a slope too steep to stand on, the player gets about 2.5 units nearer than its sphere would touch it (one-off).
- Straight into a corner of an upright wall and a slope the player jams, climbs 4 units without moving, and slips loose after 3 s (one-off).
  It is the wedge of [gameplay-collision.md](gameplay-collision.md).
