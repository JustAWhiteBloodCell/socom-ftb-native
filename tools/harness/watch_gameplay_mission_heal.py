#!/usr/bin/env python3
"""Measure healing someone wounded: from how far, at which angle, and how long it takes (docs/re/gameplay-missions.md).

Takes an FTB2 ISO, its extracted files, and the start of the eighth mission.
"""
import math
import pathlib
import sys

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, position, stick, u32
from watch_gameplay_mission5 import ACTION, SHOWN, unhurt
from watch_gameplay_mission8 import FOLDER, HEAL, WOUNDED, Play

WHO = ("gr_Host_A01_Dyn_0", "gr_Host_C01_Dyn_0", "gr_Host_D02_Dyn_0", "gr_Host_E03_Dyn_0")
STEP = 50_000


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(1_000_000)
        play = Play(psp, directory, FOLDER)
        mission = play.mission
        for index in range(15, max(mission.indices.values()) + 1):
            mission.kill(index)
            psp.run_for(30_000)
        before = state.with_name("mission8-heal.ppst")
        psp.save(before)
        near, far, sides, off, taken, health = 0.0, 99.0, 0.0, 180.0, [], []
        for name in WHO:
            psp.load(before)
            psp.run_for(300_000)
            i = play.index(name)
            x, y, z = mission.where(i)

            def offered():
                return u32(psp, SHOWN) == 1 and u32(psp, ACTION) == HEAL

            def put(away, k, turn=0.0):
                """Where the player really is from them, or None if that is not where it was put."""
                px, pz = x + away * math.sin(k * math.pi / 4), z + away * math.cos(k * math.pi / 4)
                if mission.room(px, pz, y, 4) < 3:
                    return None
                mission.go(px, pz, y, 200_000)
                unhurt(mission)
                here = position(psp)
                if math.dist((here[0], here[2]), (px, pz)) > 2:
                    return None
                collision.face(psp, math.atan2(x - here[0], z - here[2]) + turn)
                psp.run_for(400_000)
                return math.hypot(here[0] - x, here[2] - z)

            free = [k for k in range(8) if all(put(away, k) is not None for away in (10, 20))][:2]
            for k in free:
                line = []
                for away in range(8, 36, 2):
                    there = put(away, k)
                    if there is not None:
                        line.append((round(there, 1), offered()))
                print(f"      {name}, side {k}: {' '.join(f'{d}{'' if on else ' no'}' for d, on in line)}")
                # A wall or a ledge between them ends some sides early.
                near = max([near] + [d for d, on in line if on])
                for degrees in range(0, 181, 15):
                    if put(10, k, math.radians(degrees)) is not None:
                        if offered():
                            sides = max(sides, degrees)
                        else:
                            off = min(off, degrees)
            if free and put(10, free[0]) is not None and offered():
                mission.tap(square=True)
                start, stood = psp.status()["us"], None
                for _ in range(160):
                    psp.run_for(STEP)
                    if play.health(i) > 0:
                        taken.append((psp.status()["us"] - start) / 1e6)
                        health.append(play.health(i))
                        break
                play.wait(4)
                stood = mission.stance(i)
                claims.check(health and stood != WOUNDED, f"{name}: {taken[-1]:.2f} s after the press the health is {health[-1]}, then the stance is {stood}")
        claims.check(20 < near < 26, f"offered up to {near:.1f} on the ground")
        claims.check(sides > 90, f"offered with the player turned up to {sides} degrees away, in one place not from {off}")
        claims.check(len(taken) >= 2 and max(taken) - min(taken) < 0.3 and set(health) == {0.75}, f"it takes {min(taken):.2f} to {max(taken):.2f} s and gives {set(health)}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_mission_heal.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
