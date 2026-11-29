#!/usr/bin/env python3
"""Check what docs/re/speeding-up.md says about going two ways at once, target lock and water. Takes an FTB2 ISO and the folder
with the states that watch_gameplay_state.py makes. Needs numpy.
"""
import pathlib
import sys

import numpy as np

import watch_gameplay_common as game
from psp import launch
from watch_speeding_up import gain

# Forward, back and aside, by state.
MOST = {"mission-stand": (65, 37, 65), "mission": (65, 37, 65), "mission-prone": (11, 11, 5.5)}
WATER = -28.13362  # height of the pond's surface, from the level


def stick(degrees, size):
    """Stick values for an angle from aside, back being positive, after the dead zone is taken off."""
    x, y = np.cos(np.radians(degrees)) * size, -np.sin(np.radians(degrees)) * size
    return [np.sign(v) * (abs(v) * 103 + 25) / 127 if abs(v) > 0.005 else 0 for v in (x, y)]


def asked(psp):
    """What the game's own stick bytes ask for: right and back."""
    off = np.array([int(b) - 128 for b in psp.read(game.PAD_STICK, 2)])
    way = np.sign(off) * np.maximum(np.minimum(abs(off), 127) - 25, 0) / 103
    return way / max(np.hypot(*way), 1)


def angle(way):
    return np.degrees(np.arctan2(abs(way[1]), abs(way[0])))


def most(state, way):
    ahead, back, aside = MOST[state]
    return aside + ((back if way[1] > 0 else ahead) - aside) * angle(way) / 90


def velocity(psp):
    return np.array(game.vector(psp, game.LOCAL_VELOCITY))[[0, 2]]


def frames(psp, count):
    for _ in range(count):
        game.next_player_step(psp)


def main(disc, states):
    claims = game.Claims()

    def begin(psp, state, right=False):
        game.buttons(psp, ltrigger=True, rtrigger=right)
        game.start(psp, states / f"{state}.ppst", 300_000)

    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)

        # Ends at a speed between the two.
        for right, by in ((False, 1), (True, 0.6)):
            for degrees in (-80, -45, -20, 0, 10, 20, 30):
                begin(psp, "mission-stand", right)
                game.stick(psp, *stick(degrees, 0.7))
                frames(psp, 30)
                way, v = asked(psp), velocity(psp)
                claims.check(np.abs(v - way * most("mission-stand", way) * by).max() < 0.03,
                             f"{'locked, ' if right else ''}{angle(way):.1f} degrees {'back' if way[1] > 0 else 'ahead'}: {v.round(2)}")
        begin(psp, "mission-stand", True)
        game.stick(psp, 0, -0.9)
        frames(psp, 40)
        claims.check(abs(velocity(psp)[1] - asked(psp)[1] * 37 * 0.6) < 0.03, f"locked, back: {velocity(psp)[1]:.2f}")

        # Backing: every frame from the one before.
        errors, control = [], []
        for state in ("mission-stand", "mission"):
            for degrees, size in ((37, 0.9), (45, 1), (50, 0.5), (58, 0.8), (75, 0.6), (83, 0.9)):
                begin(psp, state)
                game.stick(psp, *stick(degrees, size))
                frames(psp, 2)
                way = asked(psp)
                aim, deep = way * most(state, way), angle(way)
                rows = []
                for _ in range(36):
                    frames(psp, 1)
                    rows.append((game.f32(psp, game.FRAME_TIME), velocity(psp)))
                for (dt, before), (_, after) in zip(rows, rows[1:]):
                    # Not the first, which has another part.
                    if np.abs(before).max() < 1e-3:
                        continue
                    change = gain(before, aim) * dt
                    free = aim if np.linalg.norm(change) >= np.linalg.norm(aim - before) else before + change
                    errors.append(np.abs(free * [1 - 28 / 65 * (deep - 10) / 80, 1] - after).max())
                    control.append(np.abs(free - after).max())
        good = sum(e < 0.01 for e in errors)
        claims.check(good > 0.95 * len(errors), f"backing: {good} of {len(errors)} frames within 0.01")
        claims.check(np.median(control) > 0.5, f"control, without slowing the way aside: half are off by {np.median(control):.2f} or more")

        # Where backing starts and ends. The part aside of the speed shows it.
        for run, backs in (((34,), False), ((36,), True), ((50, 14), True), ((50, 8), False), ((50, 8, 30), False), ((50, 8, 38), True), ((50, None, 30), True)):
            begin(psp, "mission-stand")
            for degrees in run:
                game.stick(psp, *((0, 0) if degrees is None else stick(degrees, 0.5)))
                frames(psp, 40 if degrees == run[-1] else 14)
            way, v = asked(psp), velocity(psp)
            found = v[0] < 0.985 * way[0] * most("mission-stand", way)
            claims.check(found == backs, f"angles {run}: {'backing' if found else 'stepping aside'}")

        # Crawling goes one way.
        for run, aside in (((36,), True), ((40,), False), ((-36,), True), ((-40,), False), ((80, 37), True), ((80, 40), False), ((10, 50), True), ((10, 52), False),
                           ((10, -50), True), ((10, None, 45), False)):
            begin(psp, "mission-prone")
            for degrees in run:
                game.stick(psp, *((0, 0) if degrees is None else stick(degrees, 0.9)))
                frames(psp, 12)
            way, v = asked(psp), velocity(psp)
            own = way * most("mission-prone", way) * ([1, 0] if aside else [0, 1])
            claims.check(np.abs(own - v).max() < 0.01, f"crawling, angles {run}: {v.round(2)}")

        # Into water.
        begin(psp, "mission-stand")
        game.stick(psp, -1, 0.5)
        rows = []
        for _ in range(220):
            frames(psp, 1)
            rows.append((game.position(psp)[1], np.hypot(*velocity(psp))))
        heights, speeds = np.array(rows).T
        dry = speeds.max()
        wet = heights[:-1] < WATER - 0.2
        off = np.abs(speeds[1:][wet] / dry - (1 - 0.05 * (WATER - heights[:-1][wet])))
        claims.check(wet.sum() > 20 and off.max() < 1e-3,
                     f"in water to {WATER - heights.min():.2f} deep: {wet.sum()} frames, at most {off.max():.5f} off; at the end {speeds[-1] / dry:.3f} of the speed")
        game.buttons(psp, ltrigger=False, rtrigger=False)
        game.stick(psp)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_diagonals.py ISO STATES")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
