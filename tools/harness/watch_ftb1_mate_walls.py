#!/usr/bin/env python3
"""How Fireteam Bravo 1's teammate meets a wall (docs/re/gameplay-collision.md, "The teammate at walls"), as
watch_gameplay_mate_walls.py does for the second game.

From the free state of the first mission a wall is built of two of the level's triangles 12 ahead of the player, turned so
many degrees; the player is put 10 beyond it walking on, the teammate 14 before it. Every frame for 5 s this reads the
teammate's distance from the wall's plane. It first stops where its probe, 4.9 past its step along its way, first meets the
wall: from 4.9 to 4.9 and a step times the cosine of its way to the wall's normal.

usage: watch_ftb1_mate_walls.py FTB1_ISO EXTRACTED_FTB1 [STATE]
STATE is a saved state in WORK/states with the player free in CHILE_VILLAGE at (1985, -70.5, 2435) (qa-ftb1-o39-free.ppst).
Compares numbers only.
"""
import math
import pathlib
import struct
import sys

import numpy as np

from psp import WORK, launch
from watch_ftb1_rock_face import LEVEL, position
from watch_gameplay_collision import World, center, loaded_level
from watch_gameplay_common import Claims, stick

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_collision import word  # noqa: E402

# Where writing a position moves them, in that state: the player's, and the teammate's 0x6D40 after it.
PLAYER, MATE = 0x09B72FC8, 0x09B79D08
NEAR = 12.0
TURNS = (0.0, 10.0, 20.0)
REACH = 4.9
FRAME = 16_667


def at(psp, address):
    return np.array(struct.unpack("<3f", psp.read(address, 12)))


def put(psp, address, place):
    psp.write(address, struct.pack("<3f", *map(float, place)))


def first_stop(places, foot, n):
    """The first frame it moved before and then came no nearer, within reach of the wall: the frame, the distance over the cosine
    of its way to the wall's normal, and its step before."""
    off = (places - foot) @ n
    for k in range(2, len(places) - 2):
        step = places[k - 1] - places[k - 2]
        step[1] = 0
        size = float(np.linalg.norm(step))
        towards = -float(step @ n) / size if size > 0.05 else 0.0
        if off[k] < REACH + 1 and towards > 0.1 and off[k - 1] - off[k] < 0.01 and off[k] - off[k + 2] < 0.01 and off[k - 2] - off[k - 1] > 0.02:
            return k, round(float(off[k]) / towards, 3), round(size, 3)
    return None


def main(disc, extracted, state):
    claims = Claims()
    seen = {}
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.load(state)
        stick(psp)
        psp.run_for(50_000)
        _, entry, base = loaded_level(psp, extracted / LEVEL)
        world, start = World(entry), position(psp)
        node = min(world.under(start[0], start[2]), key=lambda u: abs(u[0] - start[1]))[2][4]
        spare = [p for p in world.polygons if p[4] == node and not p[5] and len(p[3]) == 3 and math.dist(center(p[3])[::2], start[::2]) > 120]
        stick(psp, 0, 1)
        psp.run_for(600_000)
        a = position(psp)
        psp.run_for(300_000)
        ahead = position(psp) - a
        stick(psp)
        ahead[1] = 0
        ahead /= np.linalg.norm(ahead)
        right = np.array([-ahead[2], 0, ahead[0]])
        ground = lambda p: min(world.under(p[0], p[2]), key=lambda u: abs(u[0] - start[1]))[0]
        for turned in TURNS:
            psp.load(state)
            stick(psp)
            psp.run_for(50_000)
            spot = start + ahead * NEAR
            foot = np.array([spot[0], ground(spot), spot[2]])
            r = math.radians(turned)
            n = -ahead * math.cos(r) + right * math.sin(r)
            side, up = np.array([n[2], 0, -n[0]]), np.array([0, 1.0, 0])
            c = [foot - side * 150 - up * 40, foot + side * 150 - up * 40, foot + side * 150 + up * 300, foot - side * 150 + up * 300]
            for polygon, corners in zip(spare, ([c[0], c[1], c[2]], [c[0], c[2], c[3]])):
                corners_at = base + word(entry, polygon[0] + 0x14)
                for k, corner in enumerate(corners):
                    psp.write(corners_at + 16 * k, struct.pack("<3f", *map(float, corner)))
                psp.write(base + polygon[0] + 0xC, struct.pack("<I", polygon[1] & ~0x3FC00 | 12 << 10))
            beyond, before = start + ahead * (NEAR + 10), start + ahead * (NEAR - 14)
            put(psp, PLAYER, (beyond[0], ground(beyond), beyond[2]))
            put(psp, MATE, (before[0], ground(before), before[2]))
            stick(psp, 0, 1)
            places = []
            for _ in range(300):
                psp.run_for(FRAME)
                places.append(at(psp, MATE))
            stick(psp)
            seen[turned] = first_stop(np.array(places), foot, n)
            print(f"turned {turned}: first stop (frame, distance over the cosine, step) {seen[turned]}")
    # At 45 degrees it walks through the built wall: past the node's own box, which the teammate's look at the ground may keep to.
    met = {t: r for t, r in seen.items() if r}
    claims.check(len(met) == len(TURNS) and all(REACH - 0.02 <= r[1] < REACH + r[2] + 0.02 for r in met.values()),
                 f"it first stops at a wall from 4.9 to 4.9 and a step times the cosine to the wall's normal: {met}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]),
                  WORK / "states" / (sys.argv[3] if len(sys.argv) == 4 else "qa-ftb1-o39-free.ppst")))
