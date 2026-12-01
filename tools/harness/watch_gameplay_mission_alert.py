#!/usr/bin/env python3
"""Watch parameter 7 of characters, by which scripts ask how alarmed someone is (docs/re/gameplay-ai.md).

Takes an FTB2 ISO, its extracted files, and the start of the eighth mission.
"""
import math
import pathlib
import sys

from psp import launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_gates import ask
from watch_gameplay_mission import BY_INDEX, PARAM, command
from watch_gameplay_mission5 import unhurt
from watch_gameplay_mission8 import FOLDER, Play

ALERT, EQUAL = 7, 2
TEAMMATE, FIRST = 1, 15  # indices: of the teammate, and of the first enemy


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(500_000)
        play = Play(psp, directory, FOLDER)
        mission = play.mission

        def level(index):
            found = [v for v in range(7) if ask(mission, command(PARAM, 2, 0, EQUAL << 16 | ALERT, v, BY_INDEX, index)) & 1]
            return found[0] if len(found) == 1 else None

        enemies = range(FIRST, max(mission.indices.values()) + 1)
        claims.check(level(TEAMMATE) == 2 and all(level(i) == 0 for i in enemies), f"2 for the teammate, 0 for all {len(enemies)} enemies at the start")
        seen, after, kept = {}, {}, {}
        for who in (15, 16, 25):
            for tries in range(3):
                psp.load(state)
                stick(psp)
                psp.run_for(400_000 + 170_000 * tries)
                for index in enemies:
                    if index != who:
                        mission.kill(index)
                psp.run_for(300_000)
                x, y, z = mission.where(who)
                for k in range(8):
                    px, pz = x + 11 * math.sin(k * math.pi / 4), z + 11 * math.cos(k * math.pi / 4)
                    if mission.room(px, pz, y, 6) >= 2:
                        break
                mission.go(px, pz, y, 60_000)
                levels = [level(who)]
                for _ in range(40):
                    psp.run_for(150_000)
                    unhurt(mission)
                    now = level(who)
                    if now != levels[-1]:
                        levels.append(now)
                if levels[-1] != 0:
                    break
            seen[who] = levels
            if levels[-1] == 0:
                continue
            mission.go(2314, -460, 216, 400_000)  # where the mission starts, far off
            for _ in range(30):
                psp.run_for(2_000_000)
                unhurt(mission)
            after[who] = level(who)
            mission.set_param(who, ALERT, 0)
            psp.run_for(500_000)
            kept[who] = level(who)
        noticed = {who: levels for who, levels in seen.items() if levels[-1] != 0}
        claims.check(len(noticed) >= 2 and all(levels[-1] == 4 and set(levels) <= {0, 2, 4} and levels == sorted(levels) for levels in noticed.values()), f"beside the player it rises, by 2 in some, to 4: {seen}")
        claims.check(after and all(v == 4 for v in after.values()) and all(v == 4 for v in kept.values()), f"60 s after the player has gone it is as it was: {after}; setting it to 0 does not lower it: {kept}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_mission_alert.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
