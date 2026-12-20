#!/usr/bin/env python3
"""How the teammate meets a wall at 0, 20, 45 and 70 degrees (docs/re/gameplay-collision.md, "The teammate at walls").

Takes an FTB2 ISO, the state mission-stand.ppst that watch_gameplay_state.py makes, and the extracted file of the first mission's
level (ISLAND_M.ZDB). A wall 300 wide and 40 high is built 12 ahead, turned so many degrees; the player is put 10 beyond it walking
on, the teammate 14 before it. Every frame for 3 s this reads the teammate's distance from the wall's plane and its velocity. It
first stops where its probe, 4.9 past its step along its way, first meets the wall: from 4.9 to 4.9 and a step times the cosine of
its way to the wall's normal. Prints what it measured, and checks what it claims.
"""
import pathlib
import struct
import sys

import numpy as np

import contact_arena as arena
import watch_gameplay_collision as collision
import watch_gameplay_common as game
from psp import launch
from watch_gameplay_mate_edges import mate, put, where

NEAR = 12.0
TURNS = (0.0, 20.0, 45.0, 70.0)
REACH = 4.9
FRAME = 16_667
VELOCITY = 0x390  # of the character, a frame's step after walls


def run(psp, stand, a, turned):
    corners, n = arena.face(distance=NEAR, turned=turned, low=-40, high=40)
    foot = arena.GROUND + arena.AHEAD * NEAR
    game.buttons(psp)
    game.start(psp, stand, 250_000)
    a.build([corners])
    who = mate(psp)
    psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in arena.GROUND + arena.AHEAD * (NEAR + 10))))
    put(psp, who, arena.GROUND + arena.AHEAD * (NEAR - 14))
    game.stick(psp, 0, 1)
    rows = []
    for _ in range(180):
        psp.run_for(FRAME)
        p = where(psp, who)
        v = np.array(struct.unpack("<3f", psp.read(who + VELOCITY, 12)))
        rows.append((float((p - foot) @ n), v[0], v[2]))
    game.stick(psp)
    return np.array(rows), np.array([n[0], n[2]]) / np.hypot(n[0], n[2])


def rest(rows, n):
    """The first frame it moved before and then came no nearer, within reach of the wall: the frame, the distance over the cosine,
    and the step before it."""
    off = rows[:, 0]
    for k in range(2, len(rows) - 2):
        step = rows[k - 1, 1:]
        size = float(np.hypot(*step))
        towards = -float(step @ n) / size if size > 0.05 else 0.0
        if off[k] < REACH + 1 and towards > 0.1 and off[k - 1] - off[k] < 0.01 and off[k] - off[k + 2] < 0.01 and off[k - 2] - off[k - 1] > 0.02:
            return k, float(off[k]) / towards, size
    return None


def main(disc, stand, level):
    claims = game.Claims()
    found = {}
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        game.start(psp, stand, 300_000)
        _, _, base = collision.loaded_level(psp, level.parent)
        a = arena.Arena(psp, level, base)
        for turned in TURNS:
            rows, n = run(psp, stand, a, turned)
            found[turned] = rest(rows, n)
            print(f"turned {turned}: nearest {rows[:, 0].min():.2f}; first stop (frame, distance over the cosine, step) {found[turned]}; "
                  f"distance every 0.25 s {np.round(rows[::15, 0], 2).tolist()}")
    met = {t: r for t, r in found.items() if r}
    claims.check(len(met) >= 3 and all(REACH - 0.02 <= r[1] < REACH + r[2] + 0.02 for r in met.values()),
                 f"it first stops at a wall from 4.9 to 4.9 and a step times the cosine to the wall's normal (over the cosine, and the step): "
                 f"{ {t: (round(r[1], 2), round(r[2], 3)) for t, r in met.items()} }")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_mate_walls.py ISO mission-stand.ppst ISLAND_M.ZDB")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
