#!/usr/bin/env python3
"""How the teammate meets the edge of a step or a desk (docs/re/gameplay-ai.md, "The teammate at edges").

Takes an FTB2 ISO, the state mission-stand.ppst that watch_gameplay_state.py makes, and the extracted file of the first mission's
level (ISLAND_M.ZDB). The player's body rests on the edge of what is lower than a step, its feet in the air beside it
(watch_gameplay_edges.py). This puts a step ahead, the player on it, and has the teammate follow from the floor; and puts the
teammate still in the air beside the edge, where its sphere would rest. Prints what it measured, and checks what it claims.
"""
import pathlib
import struct
import sys

import numpy as np

import contact_arena as arena
import watch_gameplay_collision as collision
import watch_gameplay_common as game
from psp import launch
from watch_gameplay_mission import u32

CHARACTERS = 0x08D58910
NEAR, R = 12.0, 6.0


def edge_rest(d, h):
    return h - R + (R * R - d * d) ** 0.5


def mate(psp):
    return u32(psp, u32(psp, CHARACTERS) + 4)


def where(psp, who):
    return np.array(struct.unpack("<3f", psp.read(who + 0x18, 12)))


def put(psp, who, at):
    psp.write(who + 0x18, struct.pack("<3f", *(float(v) for v in at)))


def main(disc, stand, level):
    claims = game.Claims()
    h = 5.0
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        game.start(psp, stand, 300_000)
        _, _, base = collision.loaded_level(psp, level.parent)
        a = arena.Arena(psp, level, base)

        def step(h):
            return [arena.face(distance=NEAR, low=-40, high=h)[0], arena.floor(NEAR, h)]

        _, n = arena.face(distance=NEAR, low=-40, high=h)
        edge = arena.GROUND + arena.AHEAD * NEAR

        def ahead_up(p):
            return float((p - edge) @ n), float(p[1] - arena.GROUND[1])

        # A: the player walks from the floor up the step and on; the teammate, 8 behind it, follows.
        climbs = {}
        for h in (5.0, 6.0, 6.5, 6.6, 7.0, 9.0):
            game.buttons(psp)
            game.start(psp, stand, 250_000)
            a.build(step(h))
            who = mate(psp)
            psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in arena.GROUND + arena.AHEAD * (NEAR - 6))))
            put(psp, who, arena.GROUND + arena.AHEAD * (NEAR - 14))
            game.stick(psp, 0, 1)
            rows = []
            for i in range(120):
                psp.run_for(50_000)
                # The player does not walk up a step of 6 or more: put on its top while walking, the teammate still has to come.
                if i == 20 and ahead_up(np.array(game.position(psp)))[1] < h - 0.5:
                    psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in arena.GROUND + arena.AHEAD * (NEAR + 8) + arena.UP * h)))
                rows.append(ahead_up(where(psp, who)))
            game.stick(psp)
            player = ahead_up(np.array(game.position(psp)))
            near = [(round(x, 2), round(y, 2)) for x, y in rows if -3 < x < 9]
            print(f"player last {player}; teammate following up a step of {h}: (in front of the riser, height) {near}")
            off = [abs(y - max(0.0, edge_rest(x, h))) for x, y in rows if 0.5 < x < R - 0.1]
            last = rows[-1]
            print(f"teammate last {last}, nearest the riser on the floor {min((x for x, y in rows if y < 0.3), default=None)}, most off the edge rest {max(off) if off else None}")
            climbs[h] = (any(abs(y - h) < 0.3 for x, y in rows if -6 < x < 0), round(min((x for x, y in rows if y < 0.3), default=99), 2), max((y for x, y in rows if 0.5 < x < R - 0.1), default=0))
        print(f"(step: stood on its top, nearest the riser on the floor, highest in front of it) {climbs}")
        claims.check(climbs[6.5][0] and not climbs[6.6][0], f"a step of 6.5 is gone up and one of 6.6 is not: {climbs}")
        claims.check(all(climbs[h][0] and climbs[h][1] < 0.3 for h in (5.0, 6.0)),
                     f"steps of 5 and 6 are gone up at once: on the floor to within 0.3 of the riser, then on its top: {climbs}")
        claims.check(not any(climbs[h][0] for h in (7.0, 9.0)), "steps of 7 and 9 are not gone up")
        claims.check(all(climbs[h][2] < 0.3 for h in climbs), "in front of the riser the feet are on the floor: never on its edge in the air")

        # C: a wall 40 high; the player beyond it walks on away, the teammate comes from before it. How near does it come?
        held = []
        for start in (14.0, 24.0):
            game.buttons(psp)
            game.start(psp, stand, 250_000)
            a.build([arena.face(distance=NEAR, low=-40, high=40)[0]])
            who = mate(psp)
            psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in arena.GROUND + arena.AHEAD * (NEAR + 10))))
            put(psp, who, arena.GROUND + arena.AHEAD * (NEAR - start))
            game.stick(psp, 0, 1)
            nearest = 99.0
            for _ in range(100):
                psp.run_for(50_000)
                nearest = min(nearest, ahead_up(where(psp, who))[0])
            game.stick(psp)
            held.append(round(nearest, 2))
            print(f"wall 40 high, teammate from {start} before it, the player beyond: nearest {nearest:.2f}")
        claims.check(min(held) < 2.6, f"the teammate comes to 2.6 or nearer of a wall: {held}")

        # B: the teammate put still beside the edge, in the air where the sphere rests; the player stands 15 before it.
        h = 5.0
        stayed = {}
        for d in (-2.0, -1.0, -0.5, 0.5, 1.0, 2.0, 3.0, 5.0):
            game.buttons(psp)
            game.start(psp, stand, 250_000)
            a.build(step(h))
            who = mate(psp)
            psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in arena.GROUND + arena.AHEAD * (NEAR - 15))))
            put(psp, who, arena.GROUND + arena.AHEAD * (NEAR - d) + arena.UP * (h if d <= 0 else edge_rest(d, h)))
            psp.run_for(1_000_000)
            x, y = ahead_up(where(psp, who))
            stayed[d] = (round(edge_rest(d, h), 2), round(y, 2), round(x, 2))
            print(f"teammate put {d} in front at {edge_rest(d, h):.2f}: after 1 s {y:.2f} high, {x:.2f} in front")
        claims.check(all(stayed[d][1] < 0.3 for d in stayed if d > 0) and all(abs(stayed[d][1] - h) < 0.3 for d in (-1.0, -2.0)),
                     f"put in the air in front of a desk of {h} it is on the floor within a second, and put over its top it stays on it: (rest height, after 1 s, in front) {stayed}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_mate_edges.py ISO mission-stand.ppst ISLAND_M.ZDB")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
