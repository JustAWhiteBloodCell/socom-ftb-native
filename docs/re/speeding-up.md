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
