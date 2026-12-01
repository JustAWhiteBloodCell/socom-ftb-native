#!/usr/bin/env python3
"""Play the ninth mission that the menus of FTB2 offer, WATER_RIG_SP, to its end, from its files
(docs/re/gameplay-missions.md). Takes an FTB2 ISO, its extracted files, and the start of that mission.
"""
import pathlib
import sys

from psp import launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_mission import deploy_next
from watch_gameplay_mission2 import named_node
from watch_gameplay_mission5 import DONE, beside
from watch_gameplay_mission7 import named_regions
from watch_gameplay_mission8 import Play

FOLDER = "WATER_RIG_SP"
DECK, POWER, GUNS, CIVILIAN, INTEL, PHOTO = 0, 1, 2, 6, 7, 8  # objectives
DOOR = 0xEE68221F  # the node whose record in ACTN has the script that sets the civilian's variable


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
        every = (DECK, POWER, GUNS, CIVILIAN, INTEL, PHOTO)
        claims.check(mission.level_there() and [play.value(i) for i in every] == [0] * 6, "the level is there and nothing is done")
        claims.check([play.active(i) for i in every] == [1, 0, 0, 0, 0, 0], "the first is the only objective of those")

        one, other = play.all_tasks(DECK)
        for k, task in enumerate((one, other)):
            for n, index in enumerate(mission.members(task)):
                claims.check(play.value(DECK) == 0, f"with {n} of the people of task {k} dead, the first objective is not done")
                mission.kill(index)
                play.wait(1)
        claims.check(play.wait(8, lambda: play.value(DECK) == 1), "with the last one dead of both it is")
        claims.check(not play.wait(8, lambda: play.active(POWER) == 1), "the power is still no objective")
        claims.check(play.enter(regions["controlroom1"], lambda: play.active(POWER) == 1, 40), "in the control room it becomes one")
        for index in range(15, max(mission.indices.values()) + 1):
            if index not in mission.members(play.all_tasks(GUNS)[0]):
                mission.kill(index)
                psp.run_for(30_000)
        # Before the power, as an ambush follows it that would kill the teammate meanwhile.
        task = play.all_tasks(INTEL)[0]
        if beside(mission, play.node(task), (12, 16, 22), 8):
            mission.tap(square=True)
        claims.check(play.wait(8, lambda: play.value(INTEL) == 1), "intel taken with Square (bonus)")
        task = play.all_tasks(PHOTO)[0]
        any(mission.photograph(named_node(mission, play.node(task)), lambda: play.variable(task) == DONE, d) for d in (45, 28, 60))
        claims.check(play.wait(5, lambda: play.value(PHOTO) == 1), "a photo (bonus)")
        if beside(mission, DOOR, (14, 20, 26), 8, most=20):
            mission.tap(square=True)
        claims.check(play.wait(40, lambda: play.value(CIVILIAN) == 1), "a door can be used on the way, which helps them (bonus)")
        task = play.all_tasks(POWER)[0]
        claims.check(play.value(POWER) == 0 and beside(mission, play.node(task), (14, 20, 26), 8), "its object can be used")
        mission.tap(square=True)
        claims.check(play.wait(15, lambda: play.variable(task) == DONE) and play.wait(8, lambda: play.value(POWER) == 1), "Square does it")

        claims.check(play.active(GUNS) == 0 and play.enter(regions["skytop"], lambda: play.active(GUNS) == 1, 15) is False, "the guns are not yet an objective, also not on the top")
        claims.check(play.enter(regions["RaidEnd"]), "two other regions first: one that ends an ambush")
        raiders = [i for k in range(12) if (i := play.index(f"raid_Dyn_{k}")) is not None]
        for _ in range(8):  # they come in waves, and would kill the teammate
            for index in raiders:
                if play.health(index) > 0:
                    mission.kill(index)
            play.wait(5)
        claims.check(play.enter(regions["civhelp1"]), "and one where someone calls for help")
        play.wait(15)
        claims.check(play.enter(regions["skytop"], lambda: play.active(GUNS) == 1, 40), "on the top they become one")
        people, first, second = play.all_tasks(GUNS)
        for n, index in enumerate(mission.members(people)):
            mission.kill(index)
            play.wait(1)
        claims.check(not play.wait(5, lambda: play.value(GUNS) == 1), f"the {n + 1} people there dead are not enough")
        claims.check(play.blow_up(first, regions["controlroom1"]) and play.value(GUNS) == 0, "nor with one gun blown up")
        claims.check(play.blow_up(second, regions["controlroom1"]) and play.wait(6, lambda: play.value(GUNS) == 1), "with the second it is done")
        claims.check(play.ended(90), "then the level leaves memory")
        if next_state:
            psp.run_for(20_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission9.py ISO DIRECTORY STATE [STATE to save at the start of the next mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
