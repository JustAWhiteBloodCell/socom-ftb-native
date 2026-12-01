#!/usr/bin/env python3
"""Play the thirteenth mission that the menus of FTB2 offer, BORDER_TOWN_SP, to its end, from its files
(docs/re/gameplay-missions.md). Takes an FTB2 ISO, its extracted files, and the start of that mission.
"""
import pathlib
import sys

from psp import launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_mission import deploy_next
from watch_gameplay_mission2 import named_node
from watch_gameplay_mission5 import DONE, LOCKED, READY, beside
from watch_gameplay_mission7 import named_regions
from watch_gameplay_mission8 import WOUNDED, Play
from watch_gameplay_mission12 import told

FOLDER = "BORDER_TOWN_SP"
BRIDGE, PAPERS, INJURED, CHARGES, CAPTURE, TANK, EVIDENCE, DEPOT, INFORMER = range(9)  # objectives
AFTER_INFORMER = (CHARGES, CAPTURE, EVIDENCE, DEPOT)  # whose record names the informer's


def main(disc, directory, state, next_state=None):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(1_000_000)
        play = Play(psp, directory, FOLDER)
        mission = play.mission
        regions = named_regions(next(p for p in directory.rglob("SP.ZDB") if p.parent.name == FOLDER).read_bytes())
        claims.check(mission.level_there() and [play.value(i) for i in range(9)] == [0] * 9, "the level is there and nothing is done")
        claims.check(play.active(INFORMER) == 1 and [(play.can(i), play.active(i)) for i in (*AFTER_INFORMER, TANK)] == [(0, 0)] * 5,
                     "the informer is the objective; four that name it, and the tank, are not and cannot be done")
        civilians = [play.index(f"Civ{k}") for k in (1, 2, 3)]
        target, informer = play.index("gr_VIP_A01_Dyn_0"), play.index("citizen")
        for index in range(7, max(mission.indices.values()) + 1):
            mission.kill(index)
            psp.run_for(30_000)
        for i in (PAPERS, EVIDENCE):
            ready = [t for t in play.all_tasks(i) if play.variable(t) in (READY, LOCKED)]
            print(f"      objective {i}: {len(ready)} of {len(play.all_tasks(i))} things are in this run, by variables {[play.variable(t) for t in ready]}")

        claims.check(play.value(INFORMER) == 0, "the informer's is not done")
        mission.restrain(informer)
        claims.check(play.wait(8, lambda: play.value(INFORMER) == 1), "with them restrained it is")
        claims.check(play.wait(6, lambda: [(play.can(i), play.active(i)) for i in AFTER_INFORMER] == [(1, 1)] * 4), "then those four are objectives and can be done")

        claims.check(play.active(INJURED) == 0 and play.enter(regions["InjuredCivs"], lambda: play.active(INJURED) == 1, 20), "in a region the injured become an objective")
        play.wait(10)
        for n, i in enumerate(civilians):
            claims.check(mission.stance(i) == WOUNDED and play.value(INJURED) == 0, f"one lies wounded; with {n} helped the objective is not done")
            healed = play.heal(i)
            mission.restrain(i)
            claims.check(healed == 0.75 and play.wait(6, lambda: mission.stance(i) in (1, 3)), "healed, and restrained")
        claims.check(play.wait(8, lambda: play.value(INJURED) == 1), "with the third it is")

        claims.check(play.value(DEPOT) == 0 and play.enter(regions["EnterDepot"], lambda: play.value(DEPOT) == 1, 10), "being in a region does the depot's")
        claims.check(play.value(CAPTURE) == 0, "the man to capture is free")  # before what lies with them
        mission.restrain(target)
        claims.check(play.wait(8, lambda: play.value(CAPTURE) == 1), "the man captured alive does that")
        claims.check(play.active(TANK) == 0, "the tank is still no objective")
        for i in (PAPERS, EVIDENCE):
            for t in [t for t in play.all_tasks(i) if play.variable(t) == READY]:
                claims.check(play.value(i) == 0, f"objective {i} is not done")
                if play.tasks[t][1] == 6:
                    any(mission.photograph(named_node(mission, play.node(t)), lambda: play.variable(t) == DONE, d) for d in (28, 45, 60))
                elif beside(mission, play.node(t), (10, 14, 18), 8, most=30):
                    mission.tap(square=True)
                claims.check(play.wait(8, lambda: play.variable(t) == DONE), f"a {'photo' if play.tasks[t][1] == 6 else 'thing taken with Square'}")
            claims.check(play.wait(8, lambda: play.value(i) == 1), f"objective {i} is done with one of each set")
        for t in play.all_tasks(CHARGES):
            claims.check(play.value(CHARGES) == 0 and play.blow_up(t, regions["InjuredCivs"]), "a charge")
        claims.check(play.wait(5, lambda: play.value(CHARGES) == 1), "with the fourth the secondary one is done")
        claims.check(play.wait(30, lambda: play.active(TANK) == 1 and play.can(TANK) == 1), "then the tank is an objective")
        task = play.all_tasks(TANK)[0]
        psp.save(state.with_name("mission13-tank.ppst"))
        offered = beside(mission, play.node(task), (14, 20, 28), 8, low=-45, most=24)
        print(f"      using it is {'' if offered else 'not '}offered to the player")
        if offered:
            mission.tap(square=True)
            play.wait(3)
            play.enter(regions["InjuredCivs"])
            claims.check(play.wait(25, lambda: play.variable(task) == DONE), "Square does it")
        else:
            claims.check(told(play, task, (70, 80, 64)), "the teammate, told to, uses it (on screen: to create a signal)")
        claims.check(play.wait(5, lambda: play.value(TANK) == 1), "which is the objective")
        claims.check(play.ended(90), "then the level leaves memory")
        if next_state:
            psp.run_for(20_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission13.py ISO DIRECTORY STATE [STATE to save at the start of the next mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
