#!/usr/bin/env python3
"""How steep a face the player slides down, and from what steepness it is a wall (docs/re/gameplay-collision.md, "Rules").

Takes an FTB2 ISO, the state mission-stand.ppst that watch_gameplay_state.py makes, and the extracted file of the first mission's
level (ISLAND_M.ZDB). It builds a slope of a given steepness ahead of the player's start, puts the player on it 40 up, as high as the
sphere of the body rests there and a little more, and watches for a second: the move state (5 slides, 2 falls) and how far from the
face the feet are. Prints what it measured.
"""
import pathlib
import struct
import sys

import numpy as np

import contact_arena as arena
import watch_gameplay_collision as collision
import watch_gameplay_common as game
from psp import launch

NEAR, R, UP_IT = 25.0, 6.0, 40.0


def main(disc, stand, level):
    claims = game.Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        game.start(psp, stand, 300_000)
        _, _, base = collision.loaded_level(psp, level.parent)
        a = arena.Arena(psp, level, base)
        seen = {}
        for ny in (0.80, 0.70, 0.60, 0.50, 0.44, 0.435, 0.40, 0.25):
            wall, n = arena.face(distance=NEAR, ny=ny, low=-40, high=200)
            game.buttons(psp)
            game.start(psp, stand, 250_000)
            a.build([wall])
            rise = arena.UP - n * (ny / (1 - ny * ny) ** 0.5)
            foot = arena.GROUND + arena.AHEAD * NEAR
            on = foot + rise * UP_IT + arena.UP * (R * (1 / ny - 1) + 0.3)
            psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in on)))
            rows = []
            for _ in range(20):
                psp.run_for(50_000)
                p = np.array(game.position(psp))
                state = game.u32(psp, game.MOVE_STATE) & 0x1F
                # Height of the feet over the face, straight up from where they are.
                over = float((p - foot) @ arena.UP - ((p - foot) @ -n) * arena.steep(ny))
                rows.append((state, round(float((p - arena.GROUND) @ arena.UP), 1), round(over, 2)))
            states = sorted({s for s, _, _ in rows})
            seen[ny] = (states, rows[0][1], rows[-1][1], max(o for _, _, o in rows))
            print(f"ny {ny}: states {states}; height {rows[0][1]} after 0.05 s, {rows[-1][1]} after 1 s; feet over the face at most {seen[ny][3]}: {rows[::4]}", flush=True)
        print(f"(ny: move states, height after 0.05 s and 1 s, feet over the face at most) {seen}")
        claims.check(seen[0.80][0] == [1], "a face of ny 0.8 is stood on (state 1)")
        claims.check(all(5 in seen[ny][0] and 2 not in seen[ny][0] for ny in (0.70, 0.60, 0.50, 0.44)), "faces of ny 0.70 down to 0.44 are slid down (state 5)")
        claims.check(all(2 in seen[ny][0] and 5 not in seen[ny][0] for ny in (0.435, 0.40, 0.25)), "faces of ny 0.435 and steeper are fallen down (state 2): walls")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_steep.py ISO mission-stand.ppst ISLAND_M.ZDB")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
