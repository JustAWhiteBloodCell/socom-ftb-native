# Contact: walls, steps, slopes

FTB2 (UCUS-98645), the player in one mission. Evidence, unless said otherwise: `tools/harness/watch_contact.py`, 46 of 46 claims. It puts
polygons of the level where they are wanted in memory (`contact_arena.py`) and walks the player at them, so each is met alone.
It completes [gameplay-collision.md](gameplay-collision.md), which says what is collided with.

What the parts are was taken from one frame's collision queries: four capsules along the way, at two heights, and a ray down
(one-off). The numbers below are from walking.

## Faces

| Finding | Confidence |
|---|---|
| A polygon has **one side**: its back neither stops nor holds. The front is where its corners, in order, turn as a right-handed screw does | confirmed for one wall and one ramp |
| Bits 0 and 1 of word 0C change nothing | one-off, 14 walls and ramps |
| A node's polygons are in groups. Between the list and the first polygon each has a count and a box, 28 bytes; outside the box its polygons are skipped | likely: moved polygons were met only once these boxes were made larger |

## What stops

| Finding | Confidence |
|---|---|
| **Two spheres of radius 6.3**, their middles 8.6 and 13.6 over the feet, standing, crouching and prone | confirmed standing; the others one-off |
| That is met head on. At an angle to the face it is 6.2 + 0.1 cos of it: 6.25 at 60 degrees. The engine has 6.3 throughout | confirmed at four angles |
| They are kept out sideways. The player goes on along a wall with the part of the speed that is along it | confirmed at four angles |
| Faces up to **50 degrees** steep (normal y at least 0.643) do not stop that way: they hold | confirmed between 0.64 and 0.65 |
| Edges stop too, by the same spheres. An edge that the sphere meets with a direction up of over about 0.49 is gone over: a wall of 5.5 is, one of 5.6 not. One that is met with a direction down of over about 0.165 is gone under: from 14.7 | likely, between those heights; just beyond them the player lost up to a unit, or got stuck |
| Faces that lean over stop, at -0.5 still | confirmed |
| Gone over, the player is lifted by the lower sphere, and slowed at 5 | one-off, not in the engine |

## What holds

| Finding | Confidence |
|---|---|
| The sphere of 6 at the feet (gameplay-collision.md) rests on faces up to 50 degrees and their edges, before the foot of a ramp already. Upright faces and steeper ones hold nothing | confirmed |
| **Steps**: that is all there is to them. The step's edge is met by the sphere of 6 before the wall by 6.3 up to a height of 6.6. 1, 3 and 5 are climbed, 7 and 9 not. From 5.4 to 6.6 the player slips back or hangs, by speed | confirmed for those five; the rest one-off |
| Faces steeper than that stop the spheres in 3D if they are more up than about 0.44 (between 0.435 and 0.44, [gameplay-collision.md](gameplay-collision.md), "Rules"): the player hangs on them, or slides down them. Not in the engine, which takes them as walls, and has one fall down them | confirmed for the limit, `watch_gameplay_steep.py` |

## Uphill

| Finding | Confidence |
|---|---|
| The speed aimed at is 1 - (1 - y squared) cos squared of the speed, y of the normal, the angle between the way and straight up | confirmed at three ramps |
| That normal is not the ground's, but one that turns to it by **90 degrees a second** | confirmed |
| The way is as long along the surface as the velocity says: the part up or down the slope is y times that along x and z | confirmed going up and, sliding, down |

## Sliding, between 40 and 50 degrees (state 5)

With s the speed down the slope, along it:

| Finding | Confidence |
|---|---|
| s grows by **235 (sin - 0.8 cos)** a second | confirmed at 0.75 and 0.70 |
| On steeper ones without the friction: at 0.69, 0.67 and 0.66 it was 235 sin | one-off; it begins between 0.69 and 0.70 |
| The stick still counts: across in full, down along the slope, up no more than 50 / (1 + s) | confirmed |
| No limit of s was seen up to 160 | one-off |

## The engine beside the game

`tools/harness/compare_walks.py` walks both at such walls and through the level: 37 of 37 walks stay together. Left out or ours: hanging on faces of 50 to 60 degrees,
the lift over low edges, all of wedges, where the game jams and slips by turns, and ceilings.

## Wrong turns

- The walls that were first put up stopped nobody. The boxes of the groups kept them out.
- A first run "with the stick" while sliding had let go of it and seemed to show that it does nothing.
- The first rule uphill, y squared along x and z, was the velocity's and not the way's. It cost two units in a second.
