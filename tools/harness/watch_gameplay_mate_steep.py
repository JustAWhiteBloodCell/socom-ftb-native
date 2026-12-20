#!/usr/bin/env python3
"""Whether the teammate slides down a steep face as the player does (docs/re/gameplay-collision.md, "The teammate on steep ground").

Takes an FTB2 ISO, the state mission-stand.ppst that watch_gameplay_state.py makes, and the extracted file of the first mission's
level (ISLAND_M.ZDB). As watch_gameplay_steep.py does, it builds a face of a given steepness ahead and puts someone on it 40 up:
first the player, then the teammate with the player standing at the face's foot. Every frame for 1.5 s it reads their height over
the ground. Prints what it measured, and checks what it claims.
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

NEAR, R, UP_IT = 25.0, 6.0, 40.0
FRAME = 16_667
FACES = (0.80, 0.70, 0.60, 0.50, 0.44)


def on_face(ny):
    wall, n = arena.face(distance=NEAR, ny=ny, low=-40, high=200)
    rise = arena.UP - n * (ny / (1 - ny * ny) ** 0.5)
    foot = arena.GROUND + arena.AHEAD * NEAR
    return wall, foot + rise * UP_IT + arena.UP * (R * (1 / ny - 1) + 0.3), foot


def heights(psp, read):
    out = []
    for _ in range(90):
        psp.run_for(FRAME)
        out.append(float((read() - arena.GROUND) @ arena.UP))
    return np.array(out)


GRAVITY, FRICTION = 235.0, 0.8


def gain(h, ny):
    """How fast the slide down the face gains speed, a second each second, from the height's fall between 0.25 s and the foot."""
    lean = (1 - ny * ny) ** 0.5
    speed = -np.diff(h) * 60
    frames = [k for k in range(15, len(speed)) if h[k + 1] > 3 and speed[k] > 1]
    if len(frames) < 8:
        return 0.0
    t = np.array(frames) / 60
    return float(np.polyfit(t, speed[frames], 1)[0]) / lean


def describe(h):
    """Height after 0.1 s, 0.5 s and 1.5 s, and the most it fell in a frame, per second."""
    return round(float(h[5]), 1), round(float(h[29]), 1), round(float(h[-1]), 1), round(float(-np.diff(h).min()) * 60, 1)


def main(disc, stand, level):
    claims = game.Claims()
    seen = {}
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        game.start(psp, stand, 300_000)
        _, _, base = collision.loaded_level(psp, level.parent)
        a = arena.Arena(psp, level, base)
        for ny in FACES:
            wall, on, foot = on_face(ny)
            game.buttons(psp)
            game.start(psp, stand, 250_000)
            a.build([wall])
            psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in on)))
            player = heights(psp, lambda: np.array(game.position(psp)))
            game.buttons(psp)
            game.start(psp, stand, 250_000)
            a.build([wall])
            psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in foot - arena.AHEAD * 8)))
            who = mate(psp)
            put(psp, who, on)
            teammate = heights(psp, lambda: where(psp, who))
            seen[ny] = (gain(player, ny), gain(teammate, ny))
            lean = (1 - ny * ny) ** 0.5
            print(f"ny {ny}: player {describe(player)} gains {seen[ny][0]:.0f}, teammate {describe(teammate)} gains {seen[ny][1]:.0f} "
                  f"(height after 0.1, 0.5, 1.5 s, fastest down a second; slide gain a second each second). With friction "
                  f"{GRAVITY * (lean - FRICTION * ny):.0f}, without {GRAVITY * lean:.0f}", flush=True)
    sliding = [ny for ny in FACES if ny < 0.766]
    claims.check(all(abs(seen[ny][1] - GRAVITY * ((1 - ny * ny) ** 0.5 - FRICTION * ny)) < 20 for ny in sliding),
                 f"the teammate slides down faces of ny 0.70 to 0.44 gaining 235 (sin - 0.8 ny), with friction on all of them: "
                 f"{ {ny: round(seen[ny][1]) for ny in sliding} }")
    claims.check(all(seen[ny][0] > seen[ny][1] + 40 for ny in sliding if ny < 0.695),
                 f"faster the player, who has no friction under ny 0.695: { {ny: round(seen[ny][0]) for ny in sliding} }")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_mate_steep.py ISO mission-stand.ppst ISLAND_M.ZDB")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
