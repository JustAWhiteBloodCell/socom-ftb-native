#!/usr/bin/env python3
"""How the teammate meets a wall, head on and at a slant (docs/re/gameplay-ai.md, "On edges, steps and walls").

Takes an FTB2 ISO, the state mission-stand.ppst that watch_gameplay_state.py makes, and the extracted file of the first mission's
level (ISLAND_M.ZDB). A wall 300 wide and 40 high is built 12 ahead, turned so many degrees; the player is put 10 beyond it walking
on, the teammate 14 before it. Every 50 ms for 6 s this reads the teammate's distance from the wall's plane and how far along it
it has gone. Prints what it measured, and checks what it claims.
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
TURNS = (0.0, 5.0, 10.0, 20.0, 45.0)


def run(psp, stand, a, turned):
    corners, n = arena.face(distance=NEAR, turned=turned, low=-40, high=40)
    foot = arena.GROUND + arena.AHEAD * NEAR
    side = np.array([n[2], 0, -n[0]])
    game.buttons(psp)
    game.start(psp, stand, 250_000)
    a.build([corners])
    who = mate(psp)
    psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in arena.GROUND + arena.AHEAD * (NEAR + 10))))
    put(psp, who, arena.GROUND + arena.AHEAD * (NEAR - 14))
    game.stick(psp, 0, 1)
    rows = []
    for _ in range(120):
        psp.run_for(50_000)
        p = where(psp, who)
        rows.append((float((p - foot) @ n), float((p - foot) @ side)))
    game.stick(psp)
    return np.array(rows)


def main(disc, stand, level):
    claims = game.Claims()
    seen, held = {}, {}
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        game.start(psp, stand, 300_000)
        _, _, base = collision.loaded_level(psp, level.parent)
        a = arena.Arena(psp, level, base)
        for turned in TURNS:
            rows = run(psp, stand, a, turned)
            off, along = rows[:, 0], rows[:, 1]
            near = np.where(off < 2.1)[0]
            if len(near):
                span = rows[near[0]:]
                close = span[span[:, 0] < 2.1]
                held[turned] = (float(np.ptp(close[:, 1])), float(close[:, 0].max()))
            else:
                held[turned] = (0.0, 99.0)
            touching = np.where(off < 7)[0]
            first = int(touching[0]) if len(touching) else None
            steps = np.abs(np.diff(along))[first:] if first is not None else np.array([])
            seen[turned] = dict(nearest=round(float(off.min()), 2), along=round(float(along[-1] - along[first]) if first is not None else 0.0, 2),
                                speed=round(float(np.median(steps)) * 20, 2) if len(steps) else 0.0, still=int((steps < 0.01).sum()))
            print(f"turned {turned}: nearest {seen[turned]['nearest']}, along the wall from first touch {seen[turned]['along']}, "
                  f"median speed along {seen[turned]['speed']}/s, still reads {seen[turned]['still']} of {len(steps)}; "
                  f"(off, along) every 0.5 s {[tuple(np.round(r, 2)) for r in rows[::10]]}")
    nearest = min(seen[t]["nearest"] for t in TURNS)
    claims.check(abs(nearest - 2.0) < 0.05 and all(seen[t]["nearest"] < 3.2 for t in TURNS),
                 f"it comes to 2.0 of a wall, far nearer than the player's 6.3: {[seen[t]['nearest'] for t in TURNS]}")
    slid = held[45.0]
    claims.check(slid[0] > 12 and slid[1] < 2.1, f"at 45 degrees it goes along the wall, at most 2.1 from it: {slid[0]:.1f} along, the farthest {slid[1]:.2f}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_mate_walls.py ISO mission-stand.ppst ISLAND_M.ZDB")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
