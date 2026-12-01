#!/usr/bin/env python3
"""Watch what Square does beside someone armed (docs/re/gameplay-missions.md).

Takes an FTB2 ISO, its extracted files, and the starts of the eighth and the thirteenth mission.
"""
import math
import pathlib
import sys

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, position, stick, u32
from watch_gameplay_mission5 import ACTION, SHOWN, unhurt
from watch_gameplay_mission8 import Play

KILL, STRIKE = 0x40, 0x100  # values of ACTION
STRUCK, RESTRAINED = 16, 3  # stances
STEP = 100_000


def meet(play, state, who, alarmed):
    """Everyone else dead, the player beside them and facing them. What is offered then, or None if nothing is."""
    psp, mission = play.psp, play.mission
    psp.load(state)
    stick(psp)
    psp.run_for(400_000)
    for index in range(6, max(mission.indices.values()) + 1):
        if index != who:
            mission.kill(index)
    psp.run_for(300_000)
    x, y, z = mission.where(who)
    for k in range(8):
        px, pz = x + 11 * math.sin(k * math.pi / 4), z + 11 * math.cos(k * math.pi / 4)
        if mission.room(px, pz, y, 6) < 2:
            continue
        mission.go(px, pz, y, 60_000)
        unhurt(mission)
        if alarmed:
            play.wait(4)
            mission.ahead(who)
        psp.run_for(100_000)
        there, here = mission.where(who), position(psp)
        collision.face(psp, math.atan2(there[0] - here[0], there[2] - here[2]))
        psp.run_for(250_000)
        unhurt(mission)
        if u32(psp, SHOWN) == 1 and math.dist(here, mission.where(who)) < 25:
            return u32(psp, ACTION)
    return None


def after(play, who, again):
    """[(seconds, stance, health)] of them after a press, and perhaps more presses while they are struck down; and what was offered then."""
    psp, out, offered = play.psp, [], set()
    play.mission.tap(square=True)
    for n in range(1, 46):
        psp.run_for(STEP)
        unhurt(play.mission)
        stance = play.mission.stance(who)
        out.append((n * STEP / 1e6, stance, play.health(who)))
        if stance == STRUCK and again and n % 3 == 0:
            play.mission.ahead(who)
            psp.run_for(STEP)
            if u32(psp, SHOWN) == 1:
                offered.add(hex(u32(psp, ACTION)))
            play.mission.tap(square=True)
    return out, offered


def main(disc, directory, eighth, thirteenth):
    claims = Claims()
    killed, struck, held = [], [], {}
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for folder, state, people, task in (("OLYMPIC_CAMP_SP", eighth, (15, 16, 25), None), ("BORDER_TOWN_SP", thirteenth, (6,), 6)):
            psp.load(state)
            stick(psp)
            psp.run_for(500_000)
            play = Play(psp, directory, folder)
            for who in people:
                if who != task and meet(play, state, who, False) == KILL:
                    seen, _ = after(play, who, False)
                    dead = next((t for t, _, health in seen if health == 0), None)
                    print(f"      {folder} {who}, not alarmed: dead after {dead}")
                    killed.append(dead)
                for again in (False, True, True, True) if who == task else (False, True):
                    offered = meet(play, state, who, True)
                    if offered != STRIKE:
                        print(f"      {folder} {who}, alarmed: {offered}")
                        continue
                    seen, while_down = after(play, who, again)
                    down = [t for t, stance, _ in seen if stance == STRUCK]
                    end = any(stance == RESTRAINED for _, stance, _ in seen)
                    print(f"      {folder} {who}, alarmed{', and pressed again' if again else ''}: struck from {down[0] if down else None} to {down[-1] if down else None}, restrained {end}, offered in between {sorted(while_down)}")
                    if again and down:
                        held[folder, who] = held.get((folder, who), False) or end
                    elif down:
                        struck.append((down[-1] - down[0], end, seen[-1][2]))
    claims.check(len(killed) >= 2 and all(t is not None and t <= 0.6 for t in killed), f"unaware ones: action 40, dead after {killed} s")
    claims.check(len(struck) >= 2 and all(1.0 <= t <= 2.0 and not end and health == 1 for t, end, health in struck), f"alarmed ones: action 100, struck down for {[round(t, 1) for t, _, _ in struck]} s, unhurt, and not restrained by that")
    print(f"  reported: restrained by presses while struck down, by person: {held}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit("usage: watch_gameplay_mission_armed.py ISO DIRECTORY EIGHTH THIRTEENTH")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
