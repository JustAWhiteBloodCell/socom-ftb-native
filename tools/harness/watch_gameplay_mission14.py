#!/usr/bin/env python3
"""Play the fourteenth and last mission that the menus of FTB2 offer, RIVERBED_SP, to its end, from its files
(docs/re/gameplay-missions.md). Takes an FTB2 ISO, its extracted files, and the start of that mission.
"""
import pathlib
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_mission2 import named_node
from watch_gameplay_mission5 import DONE, LOCKED, READY, beside
from watch_gameplay_mission7 import named_regions
from watch_gameplay_mission8 import Play
from watch_gameplay_mission11 import by_teammate
from watch_gameplay_sight import HEALTH_AT

FOLDER = "RIVERBED_SP"
MAN, CLEARING, GUNS, VEHICLES, PHOTO, CHARGE = range(6)  # objectives
SURRENDERED = 42  # a stance


def main(disc, directory, state, after=None):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(1_000_000)
        play = Play(psp, directory, FOLDER)
        mission = play.mission
        regions = named_regions(next(p for p in directory.rglob("SP.ZDB") if p.parent.name == FOLDER).read_bytes())
        every = (MAN, CLEARING, GUNS, VEHICLES, PHOTO, CHARGE)
        away = regions["r_CHARLIE"]
        claims.check(mission.level_there() and [play.value(i) for i in every] == [0] * 6, "the level is there and nothing is done")
        claims.check([play.active(i) for i in every] == [1, 1, 0, 0, 0, 0] and [play.variable(t) for t in play.all_tasks(VEHICLES)] == [LOCKED] * 2, "two are objectives; the vehicles have 3")
        man = play.index("condor")
        people = play.all_tasks(CLEARING)
        for t in people:
            for index in mission.members(t):
                mission.kill(index)
                play.wait(0.5)
            if t != people[-1]:
                claims.check(not play.wait(2, lambda: play.value(CLEARING) == 1), f"with the people of task {t} dead clearing is not done")
        claims.check(play.wait(6, lambda: play.value(CLEARING) == 1), "with those of all four it is")
        for index in range(3, max(mission.indices.values()) + 1):
            if play.health(index) > 0:
                mission.kill(index)
                psp.run_for(30_000)

        claims.check(play.enter(regions["r_ShipReveal"], lambda: play.active(GUNS) == 1, 20), "in a region the guns become an objective")
        play.wait(10)
        claims.check(play.enter(regions["r_AtVehicles"], lambda: play.active(VEHICLES) == 1, 60) and [play.variable(t) for t in play.all_tasks(VEHICLES)] == [READY] * 2,
                     "in another the vehicles, and their variables are 0")
        task = play.all_tasks(PHOTO)[0]
        any(mission.photograph(named_node(mission, play.node(task)), lambda: play.variable(task) == DONE, d) for d in (45, 28, 60))
        claims.check(play.wait(5, lambda: play.value(PHOTO) == 1), "a photo (bonus)")
        task = play.all_tasks(CHARGE)[0]
        claims.check(play.blow_up(task, away, (20, 28, 36, 14)) and play.wait(5, lambda: play.value(CHARGE) == 1), "a charge (bonus)")
        for t in play.all_tasks(GUNS):
            claims.check(play.value(GUNS) == 0 and play.blow_up(t, away, (20, 28, 36, 14)), "a charge at a gun")
        claims.check(play.wait(5, lambda: play.value(GUNS) == 1), "with the third they are done")
        for n, t in enumerate(play.all_tasks(VEHICLES)):
            claims.check(play.value(VEHICLES) == 0, f"the vehicles are not done with {n}")
            if n == 0 and beside(mission, play.node(t), (20, 28, 36, 46), 8, most=30):
                mission.tap(square=True)
                play.wait(2.5)
                play.enter(away)
                claims.check(play.wait(25, lambda: play.variable(t) == DONE), "a satchel with Square")
            else:
                claims.check(by_teammate(play, t, away), "a satchel by the teammate, told to")
        claims.check(play.wait(8, lambda: play.value(VEHICLES) == 1), "with the second they are done")

        psp.save(state.with_name("mission14-man.ppst"))
        claims.check(mission.level_there() and play.value(MAN) == 0, "the mission goes on for the man")
        mission.go(*(mission.where(man)[k] + (20 if k == 2 else 0) for k in (0, 2)), mission.where(man)[1], 500_000)
        before = mission.stance(man)
        claims.check(not play.wait(8, lambda: mission.stance(man) == SURRENDERED) and play.health(man) == 1.0, f"near him, unhurt, he does not surrender; his stance was {before}")
        psp.write(mission.object_at(man) + HEALTH_AT, struct.pack("<f", 0.9))
        play.wait(20)
        print(f"      20 s after: stance {mission.stance(man)}, health {play.health(man):.3f}")
        claims.check(play.health(man) < 0.05 and play.value(MAN) == 0, "with health 0.9 he does; a script sets his health to 0.01")
        mission.restrain(man)
        claims.check(play.wait(20, lambda: play.value(MAN) == 1), "restrained, his objective is done")
        claims.check(play.ended(120), "then the level leaves memory")
        if after:
            psp.run_for(20_000_000)
            psp.save(after)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission14.py ISO DIRECTORY STATE [STATE to save after it]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
