#!/usr/bin/env python3
"""How the player meets the edge of what is lower than a step (docs/re/gameplay-collision.md, "Edges and steps").

Takes an FTB2 ISO, the state mission-stand.ppst that watch_gameplay_state.py makes, and the extracted file of the first mission's
level (ISLAND_M.ZDB). The body is a sphere of radius 6: resting on an edge with its middle beside it, its feet are in the air
over the floor. This finds out whether the game lets the player so rest, standing still and walking, and how a step is
walked up: rolled up its edge from 6 away, or stepped up at once. Prints the rows it measured, and checks what it claims.
"""
import pathlib
import struct
import sys

import numpy as np

import contact_arena as arena
import watch_gameplay_collision as collision
import watch_gameplay_common as game
from psp import launch

NEAR = 12.0  # how far ahead of the player the riser is
R = 6.0


def edge_rest(d, h):
    """The feet of a sphere that rests on an edge h high, its middle d from it."""
    return h - R + (R * R - d * d) ** 0.5


def main(disc, stand, level):
    claims = game.Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        game.start(psp, stand, 300_000)
        _, _, base = collision.loaded_level(psp, level.parent)
        a = arena.Arena(psp, level, base)

        def desk(h):
            wall, n = arena.face(distance=NEAR, low=-40, high=h)
            return [wall, arena.floor(NEAR, h)], n

        # A: walking at a step, how high the feet are by how far the riser is.
        climbed = {}
        for h in (2.0, 4.0, 5.0, 6.0):
            things, n = desk(h)
            rows = a.walk(stand, things, seconds=1.6, stick=(0, 1))
            ahead, _, up = arena.apart(rows, n, NEAR)
            # apart is how far in front of the face's foot: the riser is at 0, the player before it at positive values.
            profile = [(round(float(x), 2), round(float(y), 2)) for x, y in zip(ahead, up) if -2 < x < 8]
            print(f"step {h}: (in front of the riser, height) {profile}")
            rising = [x for x, y in zip(ahead, up) if 0.3 < y < h - 0.3]
            # Where the sphere can touch the edge, its feet are as high as resting on it, and not lower than the floor.
            off = [abs(y - max(0.0, edge_rest(x, h))) for x, y in zip(ahead, up) if 0.5 < x < R - 0.1]
            climbed[h] = (float(up[-1]), max(rising) if rising else None, max(off) if off else None)
            print(f"step {h}: last height {up[-1]:.2f}, first in front of the riser while between floor and top: {climbed[h][1]}, most off the edge rest {climbed[h][2]}")
        claims.check(all(abs(climbed[h][0] - h) < 0.3 for h in (2.0, 4.0, 5.0)), f"steps of 2, 4 and 5 are walked up: {climbed}")
        claims.check(all(climbed[h][2] is not None and climbed[h][2] < 0.1 for h in (2.0, 4.0, 5.0)),
                     "they are rolled up: from 6 in front of the riser the feet are where the sphere rests on its edge, within 0.1")
        claims.check(climbed[6.0][0] < 5.5, f"a step of 6 is not walked up: the player rocks on its edge, last at {climbed[6.0][0]:.2f}")

        # B: put still in the air beside a desk 5 high, at the height the sphere would rest on its edge.
        h = 5.0
        things, n = desk(h)
        stayed = {}
        for d in (2.0, 3.0, 4.0, 5.0):
            game.buttons(psp)
            game.start(psp, stand, 250_000)
            a.build(things)
            # The player's middle d in front of the riser's top edge.
            at = arena.GROUND + arena.AHEAD * (NEAR - d) + arena.UP * edge_rest(d, h)
            psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in at)))
            psp.run_for(1_000_000)
            still = float(game.position(psp)[1] - arena.GROUND[1])
            # Then a little walk along the edge, to the right.
            game.stick(psp, 1, 0)
            psp.run_for(400_000)
            game.stick(psp)
            psp.run_for(200_000)
            p = np.array(game.position(psp))
            front = float((p - (arena.GROUND + arena.AHEAD * NEAR)) @ n)
            walked = float(p[1] - arena.GROUND[1])
            stayed[d] = (round(edge_rest(d, h), 2), round(still, 2), round(walked, 2), round(front, 2))
            print(f"desk {h}, put {d} in front at {edge_rest(d, h):.2f}: after 1 s still {still:.2f}; after walking aside {walked:.2f}, {front:.2f} in front")
        claims.check(all(abs(still - rest) < 0.3 and abs(walked - rest) < 0.3 for rest, still, walked, _ in stayed.values()),
                     f"beside a desk of 5 the player stands in the air on its edge, still and walking along it: (rest height, still, after walking aside, in front) {stayed}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_edges.py ISO mission-stand.ppst ISLAND_M.ZDB")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
