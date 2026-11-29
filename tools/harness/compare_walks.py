#!/usr/bin/env python3
"""Compare walks in the engine with the same ones in the game. Takes an FTB2 ISO, the folder with the states that
watch_gameplay_state.py makes, and the sim_run program. Needs numpy and runs the program in the Flatpak SDK.

The game's frames take what time they take and the engine's steps are fixed, so places are compared at the same times, with
one shift of up to 30 ms for a whole walk: when in a frame the stick is noticed is not known. What happens at walls and at what is
too steep is not known well enough to claim anything: those walks are only shown.
"""
import pathlib
import subprocess
import sys

import numpy as np

import watch_gameplay_common as game
from psp import ROOT, launch

LEVEL = "PSP_GAME/USRDIR/RUN/MOUNTAIN_SP/ISLAND_M.ZDB"
# Name, state, then (seconds, stick x, stick y, L). Sticks from -1 to 1, up and right positive.
WALKS = [
    ("ahead", "mission-stand", [(1.5, 0, 1, 0)]),
    ("at half speed", "mission-stand", [(2, 0, .6, 0)]),
    ("back", "mission-stand", [(1.5, 0, -1, 0)]),
    ("to the right", "mission-stand", [(1.1, 1, 0, 1)]),
    ("to the left", "mission-stand", [(1.2, -1, 0, 1)]),
    ("on the spot", "mission-stand", [(0.7, .7, 0, 0), (0.5, -.6, 0, 0)]),
    ("in a bow", "mission-stand", [(2, .6, 1, 0)]),
    ("in a bow the other way", "mission-stand", [(2, -.5, .6, 0)]),
    ("ahead and back", "mission-stand", [(1, 0, 1, 0), (1, 0, -1, 0)]),
    ("ahead and stop", "mission-stand", [(1, 0, 1, 0), (0.5, 0, 0, 0)]),
    ("crouching", "mission", [(1.5, 0, 1, 0)]),
    ("crawling", "mission-prone", [(2, 0, 1, 0)]),
    ("crawling aside", "mission-prone", [(2, -1, 0, 1)]),
    ("far", "mission-stand", [(1, 0, 1, 0), (0.8, .5, 1, 0), (1.5, 0, 1, 0), (0.8, -.6, 1, 0), (1.5, 0, 1, 0)]),
    ("back and aside", "mission-stand", [(0.9, .7, -.7, 1)]),
    ("ahead and aside", "mission-stand", [(1.6, 1, 1, 1)]),
    ("ahead and a little aside", "mission-stand", [(1.5, -.3, 1, 1)]),
    ("aside, into water", "mission-stand", [(3, -1, .5, 1)]),
    ("back, along a steep side", "mission-stand", [(6, 0, -1, 0)]),
    ("far to the left, through water", "mission-stand", [(5, -1, .7, 1)]),
    ("crawling back and aside", "mission-prone", [(1, .8, -.5, 1), (1, .5, -.8, 1)]),
]
# Slows a part of the velocity in every frame, so it depends on how long frames are.
BY_FRAMES = {"back and aside"}
INTO_THINGS = [
    ("into a wall and along it", "mission-stand", [(4, 1, 0, 1)]),
    ("far to the left, into a wall", "mission-stand", [(5.5, -1, 0, 1)]),
    ("ahead and aside into a wall", "mission-stand", [(3.5, 1, 1, 1)]),
    ("back and aside into a wall", "mission-stand", [(3.5, -1, -1, 1)]),
]
STANCE = {"mission-stand": 0, "mission": 1, "mission-prone": 2}


def byte(v):
    return int(np.clip(128 + np.sign(v) * round(abs(v) * 127), 0, 255))


def main(disc, states, program):
    claims = game.Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for name, state, steps in WALKS + INTO_THINGS:
            game.buttons(psp, ltrigger=False)
            game.start(psp, states / f"{state}.ppst", 400_000)
            at, yaw = game.position(psp), game.yaw(psp)
            rows, t = [(0.0, *at, yaw)], 0.0
            for seconds, x, y, aside in steps:
                game.buttons(psp, ltrigger=bool(aside))
                game.stick(psp, x, y)
                until = t + seconds
                while t < until:
                    game.next_player_step(psp)
                    t += game.f32(psp, game.FRAME_TIME)
                    rows.append((t, *game.position(psp), game.yaw(psp)))
            rows = np.array(rows)
            lines = "".join(f"{round(s * 60)} {byte(x)} {byte(-y)} {int(l)} 0 0 0\n" for s, x, y, l in steps)
            run = subprocess.run(["flatpak", "run", "--allow=devel", f"--filesystem={ROOT}", f"--filesystem={disc}:ro", "--env=XDG_CACHE_HOME=/tmp",
                                  f"--command={program.resolve()}", "org.freedesktop.Sdk", str(disc), LEVEL, *map(str, at), str(yaw), str(STANCE[state])],
                                 input=lines, capture_output=True, text=True, check=True)
            own = np.array([[float(v) for v in line.split()] for line in run.stdout.splitlines()])
            own = np.vstack([[0, *at, yaw, 0, 0, STANCE[state], 1], own])
            own[:, 4], angles = np.unwrap(own[:, 4]), np.unwrap(rows[:, 4])
            best = None
            for shift in np.arange(-0.03, 0.0301, 0.002):
                use = rows[:, 0] < own[-1, 0]
                times = np.clip(rows[use, 0] + shift, 0, None)
                place = np.stack([np.interp(times, own[:, 0], own[:, k]) for k in (1, 2, 3)], 1)
                turned = np.interp(times, own[:, 0], own[:, 4])
                flat = np.hypot(*(place - rows[use, 1:4])[:, (0, 2)].T)
                found = (flat.max(), np.abs(place[:, 1] - rows[use, 2]).max(), np.abs(turned - turned[0] - angles[use] + angles[0]).max(), shift)
                best = min(best or found, found)
            went = np.hypot(*np.diff(rows[:, (1, 3)], axis=0).T).sum()
            flat, high, turn, shift = best
            if flat > max(1.5, 0.03 * went):
                where = int(np.argmax(np.hypot(*(np.stack([np.interp(rows[:, 0] + shift, own[:, 0], own[:, k]) for k in (1, 3)], 1) - rows[:, (1, 3)]).T) > 1.5))
                print(f"      more than 1.5 apart from {rows[where, 0]:.2f} s, game at {rows[where, 1:4].round(1)}; ends: game {rows[-1, 1:4].round(1)}, own {own[-1, 1:4].round(1)}")
            good = flat < (2.0 if name in BY_FRAMES else max(1.0, 0.03 * went)) and high < 2.5 and turn < 0.1
            found = f"{name}: {went:.0f} units in {t:.1f} s; farthest apart {flat:.2f} aside, {high:.2f} in height, {np.degrees(turn):.1f} degrees (shift {shift * 1000:.0f} ms)"
            if (name, state, steps) in WALKS:
                claims.check(good, found)
            else:
                print(f"  shown only: {found}")
        game.buttons(psp, ltrigger=False)
        game.stick(psp)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: compare_walks.py ISO STATES SIM_RUN")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
