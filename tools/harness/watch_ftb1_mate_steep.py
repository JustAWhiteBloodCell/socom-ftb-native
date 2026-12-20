#!/usr/bin/env python3
"""Whether Fireteam Bravo 1's teammate slides down a steep face as the player does (docs/re/gameplay-collision.md, "The teammate on
steep ground"), as watch_gameplay_mate_steep.py does for the second game.

Faces built in memory hold nobody in the first game, so this uses the level's own: from the free state of the first mission, the
three largest faces within 150 of the player, between 0.45 and 0.74 up and over 12 high. On each, the player and then the teammate
are put at its middle, and every frame for 1.5 s this reads their height and how far downhill they went.

usage: watch_ftb1_mate_steep.py FTB1_ISO EXTRACTED_FTB1 [STATE]
STATE is a saved state in WORK/states with the player free in CHILE_VILLAGE (qa-ftb1-o39-free.ppst). Compares numbers only.
"""
import math
import pathlib
import sys

import numpy as np

from psp import WORK, launch
from watch_ftb1_mate_walls import MATE, PLAYER, at, put
from watch_ftb1_rock_face import LEVEL, position
from watch_gameplay_collision import World, loaded_level
from watch_gameplay_common import Claims, stick

R, FRAME = 6.1, 16_667


def faces(world, start):
    out = []
    for polygon in world.polygons:
        c = np.array(polygon[3], dtype=float)
        if len(c) < 3:
            continue
        n = np.cross(c[1] - c[0], c[2] - c[0])
        area = float(np.linalg.norm(n))
        if area < 1:
            continue
        n = n / area * (1 if n[1] > 0 else -1)
        middle = c.mean(axis=0)
        if 0.45 < n[1] < 0.74 and np.ptp(c[:, 1]) > 12 and math.dist(middle[::2], start[::2]) < 150:
            out.append((area, middle, n))
    return sorted(out, key=lambda f: -f[0])[:3]


def main(disc, extracted, state):
    claims = Claims()
    seen = []
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.load(state)
        stick(psp)
        psp.run_for(50_000)
        _, entry, _ = loaded_level(psp, extracted / LEVEL)
        for _, middle, n in faces(World(entry), position(psp)):
            on = middle + np.array([0, R * (1 / n[1] - 1) + 0.3, 0])
            down = np.array([n[0], 0, n[2]]) / math.hypot(n[0], n[2])
            runs = []
            for who in (PLAYER, MATE):
                psp.load(state)
                stick(psp)
                psp.run_for(50_000)
                put(psp, who, on)
                places = []
                for _ in range(90):
                    psp.run_for(FRAME)
                    places.append(at(psp, who))
                places = np.array(places)
                runs.append((places[:, 1] - on[1], (places - on) @ down))
            (height, downhill), (mate_height, mate_downhill) = runs
            seen.append((round(float(n[1]), 3), float(np.abs(downhill - mate_downhill)[:40].max()), float(-height[40]), float(downhill[40])))
            print(f"ny {n[1]:.3f}: player height every 1/6 s {np.round(height[::10], 1).tolist()}, downhill {np.round(downhill[::10], 1).tolist()}; "
                  f"teammate {np.round(mate_height[::10], 1).tolist()}, {np.round(mate_downhill[::10], 1).tolist()}", flush=True)
    claims.check(len(seen) == 3 and all(s[1] < 0.3 and s[2] > 5 for s in seen),
                 f"on each face the teammate slides down as the player does, its way downhill within 0.3 for 2/3 s (ny, most apart, the player's "
                 f"fall and way downhill by then): {[tuple(round(v, 2) for v in s) for s in seen]}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]),
                  WORK / "states" / (sys.argv[3] if len(sys.argv) == 4 else "qa-ftb1-o39-free.ppst")))
