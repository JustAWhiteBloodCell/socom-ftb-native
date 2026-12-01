#!/usr/bin/env python3
"""Check that the player cannot climb what is too high to step on (docs/re/gameplay-player.md). Takes an FTB2 ISO, the folder with the
states that watch_gameplay_state.py makes, and the extracted file of the first mission's level (ISLAND_M.ZDB). Needs numpy.
"""
import pathlib
import sys

import contact_arena as arena
import watch_gameplay_collision as collision
import watch_gameplay_common as game
from psp import launch
from watch_gameplay_mission import u32
from watch_gameplay_mission5 import SHOWN

HEIGHTS = (8, 10, 13, 16, 20, 24, 28, 35, 60)
BUTTONS = ("square", "cross", "triangle", "circle")
NEAR, OFF_GROUND = 8, 2.0


def main(disc, states, level):
    claims = game.Claims()
    stand = states / "mission-stand.ppst"
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        game.start(psp, stand, 300_000)
        _, _, base = collision.loaded_level(psp, level.parent)
        a = arena.Arena(psp, level, base)

        def tried(height, button):
            """How high the player gets, walking at a ledge, and whether anything is offered there."""
            game.buttons(psp)
            game.start(psp, stand, 250_000)
            wall, _ = arena.face(distance=NEAR, low=-40, high=height)
            a.build([wall, arena.floor(NEAR, height)])
            game.stick(psp, 0, 0)
            psp.run_for(400_000)
            offered = u32(psp, SHOWN)
            game.stick(psp, 0, 1)
            psp.run_for(100_000)
            game.buttons(psp, **{button: True})
            psp.run_for(150_000)
            game.buttons(psp)
            high = 0.0
            for _ in range(12):
                psp.run_for(150_000)
                high = max(high, float(game.position(psp)[1] - arena.GROUND[1]))
            return high, offered

        steps = {b: tried(5, b)[0] for b in BUTTONS}
        claims.check(all(h > 5 - OFF_GROUND / 2 for h in steps.values()), f"control, a step of 5 is walked up: {steps}")
        out = {(h, b): tried(h, b) for h in HEIGHTS for b in BUTTONS}
        claims.check(all(high < OFF_GROUND for high, _ in out.values()), f"ledges of {HEIGHTS} high: the player stays below with each of {BUTTONS}, {len(out)} of {len(out)}")
        claims.check(not any(offered for _, offered in out.values()), "and nothing is offered")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_climb.py ISO STATES ISLAND_M.ZDB")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
