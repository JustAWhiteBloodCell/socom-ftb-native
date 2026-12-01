#!/usr/bin/env python3
"""Watch what Square does beside someone armed (docs/re/gameplay-missions.md).

Takes an FTB2 ISO, its extracted files, and the starts of the eighth and the thirteenth mission.
"""
import math
import pathlib
import sys

import watch_gameplay_collision as collision
from psp import HarnessError, launch
from watch_gameplay_common import Claims, position, stick, u32
from watch_gameplay_mission5 import ACTION, SHOWN, unhurt
from watch_gameplay_mission8 import Play

KILL, RESTRAIN, STRIKE = 0x40, 0x80, 0x100  # values of ACTION
STRUCK = 16  # a stance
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


def after(play, who):
    """[(seconds, stance, health)] of them after a press."""
    out = []
    play.mission.tap(square=True)
    for n in range(1, 46):
        play.psp.run_for(STEP)
        unhurt(play.mission)
        out.append((n * STEP / 1e6, play.mission.stance(who), play.health(who)))
    return out


def wear_down(play, who):
    """Has Mission.restrain press Square until it is done. What was offered at each press and their stance then, and whether it was done."""
    psp, mission, presses = play.psp, play.mission, []
    tap = mission.tap

    def watched(**button):
        presses.append((u32(psp, ACTION) if u32(psp, SHOWN) == 1 else 0, mission.stance(who)))
        tap(**button)

    mission.tap = watched
    try:
        done = mission.restrain(who)
    except HarnessError:  # no script waits any more: the mission has failed
        done = False
    mission.tap = tap
    return presses, done


def main(disc, directory, eighth, thirteenth):
    claims = Claims()
    killed, struck, worn = [], [], []
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(eighth)
        stick(psp)
        psp.run_for(500_000)
        play = Play(psp, directory, "OLYMPIC_CAMP_SP")
        for who in (15, 16, 25):
            if meet(play, eighth, who, False) == KILL:
                killed.append(next((t for t, _, health in after(play, who) if health == 0), None))
            if meet(play, eighth, who, True) == STRIKE:
                seen = after(play, who)
                down = [t for t, stance, _ in seen if stance == STRUCK]
                if down:
                    struck.append((round(down[-1] - down[0], 1), seen[-1][2]))
        psp.load(thirteenth)
        stick(psp)
        psp.run_for(500_000)
        play = Play(psp, directory, "BORDER_TOWN_SP")
        capture = 4
        for n in range(4):
            psp.load(thirteenth)
            stick(psp)
            psp.run_for(400_000 + 150_000 * n)
            for index in range(7, max(play.mission.indices.values()) + 1):
                play.mission.kill(index)
            psp.run_for(300_000)
            before = play.value(capture)
            presses, done = wear_down(play, 6)
            now = play.value(capture) if done else None
            first = next((i for i, (action, _) in enumerate(presses) if action == RESTRAIN), None)
            blows = sum(action == STRIKE for action, _ in presses[:first])
            print(f"      the man of the capture: {len(presses)} presses, {blows} of them of 100, the first of 80 is number {None if first is None else first + 1}, done {done}, the objective {before} and then {now}")
            worn.append((len(presses), blows, first, done, before, now))
    claims.check(len(killed) >= 2 and all(t is not None and t <= 0.6 for t in killed), f"unaware ones: action 40, dead after {killed} s")
    claims.check(len(struck) >= 2 and all(1.0 <= t <= 2.0 and health == 1 for t, health in struck), f"alarmed ones: action 100, struck down for {[t for t, _ in struck]} s, unhurt")
    done = [one for one in worn if one[3]]
    claims.check(len(done) >= 3 and all(blows >= 2 and first is not None and first == presses - 1 and (before, now) == (0, 1) for presses, blows, first, _, before, now in done),
                 f"the man of a capture is offered for restraining (80) only after {[one[1] for one in done]} presses of 100, and the first press of that does it and the objective ({len(done)} of {len(worn)} tries)")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit("usage: watch_gameplay_mission_armed.py ISO DIRECTORY EIGHTH THIRTEENTH")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
