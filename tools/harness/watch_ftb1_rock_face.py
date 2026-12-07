#!/usr/bin/env python3
"""Check docs/re/gameplay-collision.md, "Along a wall", in Fireteam Bravo 1.

The player held ahead from the free state of the first mission meets a rock face nearly head on and stops dead there. Then
walls are built 25 ahead from two of the level's triangles, turned a few degrees off head on: under 0.1 a frame along the
wall the player stops, over it they go along, every frame by 0.1 or more, and they stop 6.2 from the wall.

usage: watch_ftb1_rock_face.py FTB1_ISO EXTRACTED_FTB1 [STATE]
STATE is a saved state in WORK/states with the player free in CHILE_VILLAGE at (1985, -70.5, 2435) (qa-ftb1-o39-free.ppst).
Compares numbers only.
"""
import math
import pathlib
import struct
import sys
import time

import numpy as np

from psp import WORK, launch
from watch_gameplay_collision import World, center, loaded_level
from watch_gameplay_common import Claims, f32, stick

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_collision import word  # noqa: E402

POSITION, FRAME_TIME = 0x08D55360, 0x08C422DC  # gameplay-player.md, "Fireteam Bravo 1"
FACE = (2221.9, -35.8, 2487.5)  # where the game's player stops, ahead of a face of ny 0.42 met about 5.5 degrees off head on
LEVEL = "PSP_GAME/USRDIR/RUN/CHILE_VILLAGE"
# Degrees off head on, stick, whether they go along. Full stick is 64.37 a second, half 24.2: along the wall per 1/60 s
# 5 degrees is 0.094 and 6 is 0.112; at half, 10 is 0.070 and 15 is 0.104.
WALLS = [(5, 1.0, False), (6, 1.0, True), (10, 0.5, False), (15, 0.5, True)]


def position(psp):
    return np.array(struct.unpack("<3f", psp.read(POSITION, 12)))


def updates(psp, n):
    """The position after each of n writes of it by the game, and the frame time then."""
    out, on = [], dict(address=POSITION, size=12, read=False, write=True, enabled=True, log=False)
    try:
        for _ in range(n):
            psp.client.call("memory.breakpoint.add", **on)
            psp.client.send("cpu.resume")
            since = time.time()
            while not psp.status()["stepping"]:
                time.sleep(0.0005)
                if time.time() - since > 5:
                    raise RuntimeError("the position was not written for 5 s")
            psp.client.call("memory.breakpoint.remove", address=POSITION, size=12)
            psp.run_for(2_000)
            out.append((position(psp), f32(psp, FRAME_TIME)))
    finally:
        psp.client.call("memory.breakpoint.remove", address=POSITION, size=12)
    return out


def rock_face(psp, state, claims):
    psp.load(state)
    stick(psp, 0, 1.0)
    rows = []
    for _ in range(40):
        psp.run_for(250_000)
        rows.append(position(psp))
    stick(psp)
    there = rows[23:]  # from 6 s
    print("  reported: at 6 s", there[0].round(2), "at 10 s", there[-1].round(2))
    claims.check(math.dist(there[0], FACE) < 0.5, f"at 6 s at the rock face, {math.dist(there[0], FACE):.2f} from {FACE}")
    gone = max(math.dist(p, there[0]) for p in there)
    claims.check(gone < 0.3, f"held ahead for 4 s more it stays: at most {gone:.2f} from there")


def built_walls(psp, state, level, claims):
    psp.load(state)
    stick(psp)
    psp.run_for(50_000)
    _, entry, base = loaded_level(psp, level)
    world, start = World(entry), position(psp)
    node = min(world.under(start[0], start[2]), key=lambda u: abs(u[0] - start[1]))[2][4]
    # Triangles of the node under the player, far from it. The node's own box already holds a wall 25 ahead; widening the
    # boxes as for FTB2 (contact_arena.py) stops the player in FTB1.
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
    for turned, amount, along in WALLS:
        psp.load(state)
        stick(psp)
        psp.run_for(50_000)
        at = start + ahead * 25
        foot = np.array([at[0], min(world.under(at[0], at[2]), key=lambda u: abs(u[0] - start[1]))[0], at[2]])
        r = math.radians(turned)
        n = -ahead * math.cos(r) + right * math.sin(r)
        side, up = np.array([n[2], 0, -n[0]]), np.array([0, 1.0, 0])
        c = [foot - side * 150 - up * 40, foot + side * 150 - up * 40, foot + side * 150 + up * 300, foot - side * 150 + up * 300]
        for polygon, corners in zip(spare, ([c[0], c[1], c[2]], [c[0], c[2], c[3]])):
            corners_at = base + word(entry, polygon[0] + 0x14)
            for k, corner in enumerate(corners):
                psp.write(corners_at + 16 * k, struct.pack("<3f", *map(float, corner)))
            psp.write(base + polygon[0] + 0xC, struct.pack("<I", polygon[1] & ~0xFC00 | 12 << 10))
        stick(psp, 0, amount)
        psp.run_for(int(25 / (64 * amount) * 1e6) + 300_000)
        rows = updates(psp, 120)
        stick(psp)
        places = np.array([p for p, _ in rows])
        away = (places - foot) @ n
        moved = np.hypot(*np.diff(places[:, (0, 2)], axis=0).T)
        going = moved[moved > 0.01]
        what = f"{turned} degrees off head on at {amount} of the stick"
        print(f"  reported: {what}: {len(going)} of {len(moved)} frames moved, the least {going.min() if len(going) else 0:.4f}, "
              f"{away.min():.2f} to {away.max():.2f} from the wall, frames of {np.median([t for _, t in rows]) * 1000:.1f} ms")
        claims.check(len(going) > 100 and going.min() >= 0.1 if along else len(going) <= 2, f"{what}: {'goes along' if along else 'stops'}")
        claims.check(abs(away.min() - 6.2) < 0.02 and away.max() < 6.25, f"{what}: 6.2 from the wall ({away.min():.2f})")


def main(disc, extracted, state):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        rock_face(psp, state, claims)
        built_walls(psp, state, extracted / LEVEL, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]),
                  WORK / "states" / (sys.argv[3] if len(sys.argv) == 4 else "qa-ftb1-o39-free.ppst")))
