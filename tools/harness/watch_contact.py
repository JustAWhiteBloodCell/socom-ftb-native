#!/usr/bin/env python3
"""Check docs/re/contact.md against the running game. Takes an FTB2 ISO, the folder with the states that
watch_gameplay_state.py makes, and the extracted file of the first mission's level (ISLAND_M.ZDB). Needs numpy.
"""
import pathlib
import sys

import numpy as np

import contact_arena as arena
import watch_gameplay_collision as collision
import watch_gameplay_common as game
from psp import launch

R, LOW, HIGH = 6.3, 8.6, 13.6
TOP = 65 * 102 / 103


def main(disc, states, level):
    claims = game.Claims()
    stand = states / "mission-stand.ppst"
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        game.start(psp, stand, 300_000)
        _, _, base = collision.loaded_level(psp, level.parent)
        a = arena.Arena(psp, level, base)

        # Upright: how near, and how fast along it.
        for turned in (0, 20, 40, 60):
            corners, n = arena.face(turned=turned)
            rows = a.walk(stand, [corners], 1.6)
            d, along, _ = arena.apart(rows, n)
            near = d < 6.31
            speed = np.diff(along[near]).sum() / rows[near, 7][:-1].sum()
            own = 6.2 + 0.1 * np.cos(np.radians(turned))
            claims.check(abs(d[near].max() - own) < 0.005 and abs(d[near].min() - own) < 0.005 and abs(speed - TOP * np.sin(np.radians(turned))) < 0.02 * TOP,
                         f"an upright wall turned by {turned}: {d[near].min():.3f} to {d[near].max():.3f} from it, rule {own:.3f}, {speed:.1f} along it")
        corners, n = arena.face()
        d, _, _ = arena.apart(a.walk(stand, [corners[::-1]], 1.0), n)
        claims.check(d[-1] < -20, f"control, its back: walked through, to {d[-1]:.1f}")
        corners, n = arena.face(ny=0.8)
        _, _, height = arena.apart(a.walk(stand, [corners[::-1]], 1.0), n)
        claims.check(height.max() < 0.1, f"nor does the back of a ramp hold: {height.max():.2f} high")

        # Two spheres, by the edges of walls that end.
        for name, low, high, middle in (("high", -40, 6, LOW), ("high", -40, 7, LOW), ("high", -40, 8, LOW), ("from a height of", 14, 300, HIGH), ("from a height of", 14.5, 300, HIGH),
                                        ("high", -40, 12, None), ("from a height of", 3, 300, None), ("from a height of", 10, 300, None)):
            corners, n = arena.face(low=low, high=high)
            d, _, height = arena.apart(a.walk(stand, [corners], 1.0), n)
            edge = high if low < 0 else low
            own = R if middle is None else (R * R - (middle + height[-1] - edge) ** 2) ** 0.5
            claims.check(abs(d[-1] - own) < 0.015, f"a wall {name} {edge}: {d[-1]:.3f} from it, spheres {own:.3f}")
        for name, low, high in (("high", -40, 2), ("high", -40, 5), ("from a height of", 15, 300), ("from a height of", 18, 300)):
            corners, n = arena.face(low=low, high=high)
            d, _, _ = arena.apart(a.walk(stand, [corners], 1.1), n)
            claims.check(d[-1] < -5, f"a wall {name} {high if low < 0 else low}: gone past, to {d[-1]:.1f}")
        for ny, middle in ((0.3, LOW), (0.45, LOW), (-0.1, HIGH), (-0.3, HIGH), (-0.5, HIGH)):
            corners, n = arena.face(ny=ny, low=0, high=120)
            d, _, height = arena.apart(a.walk(stand, [corners], 1.0), n)
            off = d[-1] * (1 - ny * ny) ** 0.5 + (height[-1] + middle) * ny
            claims.check(abs(off - R) < 0.02, f"a face with normal y {ny}: the sphere at {middle} is {off:.3f} from it")

        # What holds.
        for ny in (0.64, 0.65):
            corners, n = arena.face(ny=ny)
            high = arena.GROUND + arena.AHEAD * 45 + arena.UP * (20 * arena.steep(ny) + 8)
            rows = a.walk(stand, [corners], 0.8, (0, 0), at=high)
            claims.check((rows[-1, 6] == 5) == (ny > 0.6428), f"dropped on a face with normal y {ny}: state {int(rows[-1, 6])}")
        for ny in (0.8, 0.9):
            corners, n = arena.face(ny=ny, low=0)
            d, _, height = arena.apart(a.walk(stand, [corners], 1.3, (0, 0.6)), n)
            own = np.maximum(-d * arena.steep(ny) + 6 * (1 / ny - 1), height[0])
            claims.check(np.abs(height - own)[:-1].max() < 0.04, f"onto a ramp with normal y {ny}: the sphere of 6 within {np.abs(height - own)[:-1].max():.3f}, also before its foot")
        for step in (1, 3, 5, 7, 9):
            corners, n = arena.face(high=step)
            rows = a.walk(stand, [corners, arena.floor(25, step)], 1.8, (0, 0.6))
            d, _, height = arena.apart(rows, n)
            claims.check((height[-1] > step - 0.1) == (step < 6), f"a step of {step}: {'climbed' if height[-1] > step - 0.1 else 'stopped'}")

        # Uphill.
        for ny, turned in ((0.9, 0), (0.78, 0), (0.9, 50)):
            corners, n = arena.face(ny=ny, turned=turned, low=0)
            rows = a.walk(stand, [corners], 1.4)
            speed = np.hypot(rows[:, 4], rows[:, 5])
            part = np.cos(np.radians(turned)) ** 2
            own = TOP * (1 - (1 - ny * ny) * part)
            moved = np.linalg.norm(np.diff(rows[:, 1:4], axis=0), axis=1) / rows[:-1, 7]
            flat = np.hypot(*np.diff(rows[:, (1, 3)], axis=0).T) / rows[:-1, 7]
            across = np.hypot(np.cos(np.radians(turned)) * ny, np.sin(np.radians(turned)))
            claims.check(abs(speed[-1] - own) < 0.02 and abs(moved[-5:].mean() - own) < 0.05 and abs(flat[-5:].mean() - own * across) < 0.1,
                         f"up a ramp with normal y {ny} at {turned} degrees: {speed[-1]:.2f}, along the surface {moved[-5:].mean():.2f}, level {flat[-5:].mean():.2f}")
            angle = np.arcsin(np.sqrt(np.clip((1 - speed / TOP) / part, 0, 1)))
            turning = (angle > 0.03) & (angle < np.arccos(ny) - 0.08) & (rows[:, 0] > 0.45)
            rate = np.degrees(np.polyfit(rows[turning, 0], angle[turning], 1)[0])
            claims.check(turning.sum() > 8 and abs(rate - 90) < 3, f"  by a slope that tilts by {rate:.1f} degrees a second")

        # Sliding.
        for ny in (0.75, 0.70):
            for name, stick, aside in (("no stick", (0, 0), False), ("across", (1, 0), True), ("down", (0, -1), False), ("against", (0, 1), False)):
                corners, n = arena.face(ny=ny, low=-60, high=600)
                high = arena.GROUND + arena.AHEAD * 95 + arena.UP * (70 * arena.steep(ny) + 6 * (1 / ny - 1) + 0.05)
                rows = a.walk(stand, [corners], 1.0, stick, aside, at=high)
                d, along, _ = arena.apart(rows, n)
                frame = rows[:-1, 7]
                out, beside = np.diff(d) / frame, np.diff(along) / frame
                # Starts in the first frame that has the state.
                begun = np.argmax(rows[:, 6] == 5)
                slide = 235 * ((1 - ny * ny) ** 0.5 - 0.8 * ny) * (rows[:-1, 0] - rows[begun, 0] + rows[begun, 7])
                own = slide * ny + {"down": 37 * 102 / 103 * ny, "against": 0}.get(name, 0)
                if name == "against":
                    own = (slide - 50 / (1 + slide)) * ny
                late = rows[:-1, 0] > 0.5
                good = np.abs(out - own)[late].max() < 0.35 and abs(beside[late].mean() - (TOP if name == "across" else 0)) < 0.1
                claims.check(good, f"sliding on normal y {ny}, {name}: outwards within {np.abs(out - own)[late].max():.2f} of {own[-1]:.2f}, {beside[late].mean():.2f} along")
        for ny in (0.67, 0.69):
            corners, n = arena.face(ny=ny, low=-60, high=600)
            high = arena.GROUND + arena.AHEAD * 95 + arena.UP * (70 * arena.steep(ny) + 6 * (1 / ny - 1) + 0.05)
            rows = a.walk(stand, [corners], 1.0, (0, 0), at=high)
            d, _, _ = arena.apart(rows, n)
            late = rows[:-1, 0] > 0.4
            gain = np.polyfit(rows[:-1, 0][late], (np.diff(d) / rows[:-1, 7])[late] / ny, 1)[0]
            free, rough = 235 * (1 - ny * ny) ** 0.5, 235 * ((1 - ny * ny) ** 0.5 - 0.8 * ny)
            print(f"  reported: normal y {ny}: {gain:.1f} a second each second; with friction {rough:.1f}, without {free:.1f}")
        game.buttons(psp, ltrigger=False)
        game.stick(psp)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_contact.py ISO STATES ISLAND_M.ZDB")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
