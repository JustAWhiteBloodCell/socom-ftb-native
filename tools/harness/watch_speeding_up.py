#!/usr/bin/env python3
"""Check docs/re/speeding-up.md against the player. Takes an FTB2 ISO and the folder with the states that
watch_gameplay_state.py makes. Needs numpy.

Starts, changes speed, turns round and steps aside, and predicts the velocity of every frame from the frame before.
"""
import pathlib
import sys

import numpy as np

import watch_gameplay_common as game
from psp import launch

RUNS = {
    "ahead": [(0, 1, 0), (0, .5, 0), (0, 1, 0), (0, -1, 0), (0, 1, 0)],
    "slower": [(0, .5, 0), (0, .8, 0), (0, .4, 0), (0, -.5, 0)],
    "aside": [(1, 0, 1), (-1, 0, 1), (0, 1, 1), (.7, .7, 1)],
    "back": [(0, -1, 0), (0, -.5, 0), (0, 1, 0)],
}


def gain(now, aim, near=1000.0, alike=True):
    """Change of velocity per second."""
    missing = aim - now
    much = np.linalg.norm(missing)
    both = np.linalg.norm(now) * np.linalg.norm(aim)
    cosine = now @ aim / both if both > 1e-6 else 0.0
    return missing / much * (5 * much + near / much * ((1 + cosine) / 2 if alike else 1.0))


def flat(x, y, aside):
    """What is aimed at on flat ground."""
    def deflection(v):
        return np.sign(v) * max(min(round(abs(v) * 127), 127) - 25, 0) / 103
    side, ahead = deflection(x) if aside else 0.0, deflection(y)
    size = np.hypot(side, ahead)
    side, ahead = (side / size, ahead / size) if size > 1 else (side, ahead)
    return np.array([side * 65, 0, -ahead * (65 if ahead > 0 else 37)])


def main(disc, states):
    claims = game.Claims()
    errors, controls = [], {"without the second part": [], "with all of it, whatever the angle": []}
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for state in ("mission-stand", "mission"):
            for name, steps in RUNS.items():
                game.buttons(psp, ltrigger=False)
                game.start(psp, states / f"{state}.ppst", 400_000)
                for x, y, aside in steps:
                    game.buttons(psp, ltrigger=bool(aside))
                    game.stick(psp, x, y)
                    rows = []
                    for _ in range(60):
                        game.next_player_step(psp)
                        rows.append((game.f32(psp, game.FRAME_TIME), np.array(game.vector(psp, game.LOCAL_VELOCITY))))
                    aim = rows[-1][1]
                    # Going up slows the player, and then what is aimed at changes on the way.
                    if max(np.abs(v - aim).max() for _, v in rows[-12:]) > 1e-3 or np.abs(aim - flat(x, y, aside)).max() > 0.1:
                        print(f"  left out, not on flat ground: {state} {name} {x},{y}")
                        continue
                    own = []
                    for (dt, before), (_, after) in zip(rows, rows[1:]):
                        # Not the last step, which ends there, nor the first, whose stick came in the middle of a frame.
                        if np.linalg.norm(after - aim) < 1e-3 or np.linalg.norm(after - before) < 1e-3 or np.linalg.norm(aim - before) < 4:
                            continue
                        done = (after - before) / dt
                        size = np.linalg.norm(done)
                        own.append(np.linalg.norm(done - gain(before, aim)) / size)
                        controls["without the second part"].append(np.linalg.norm(done - gain(before, aim, near=0)) / size)
                        if before @ aim < 0.9 * np.linalg.norm(before) * np.linalg.norm(aim) and np.linalg.norm(before) > 1:
                            controls["with all of it, whatever the angle"].append(np.linalg.norm(done - gain(before, aim, alike=False)) / size)
                    own = own[1:]
                    errors += own
                    # A change of stance can make one frame odd.
                    off = sum(e > 1e-3 for e in own)
                    claims.check(len(own) > 4 and off <= 2, f"{state} {name} {x},{y}: {len(own)} frames, {off} off by over a thousandth of the gain")
        game.buttons(psp, ltrigger=False)
        game.stick(psp)
    print(f"{len(errors)} frames, {sum(e > 1e-3 for e in errors)} off by over a thousandth of the gain")
    for name, values in controls.items():
        print(f"  control, {name}: half within {np.median(values):.4f}")
        claims.check(np.median(values) > 0.01, f"control, {name}: {len(values)} frames")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_speeding_up.py ISO STATES")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
