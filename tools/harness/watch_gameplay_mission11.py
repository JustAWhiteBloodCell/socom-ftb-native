#!/usr/bin/env python3
"""Play the eleventh mission that the menus of FTB2 offer, FORT_SP, to its end, from its files
(docs/re/gameplay-missions.md). Takes an FTB2 ISO, its extracted files, and the start of that mission.
"""
import pathlib
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, position, stick
from watch_gameplay_mission import deploy_next
from watch_gameplay_mission2 import named_node
from watch_gameplay_mission5 import DONE, READY, beside
from watch_gameplay_mission7 import named_regions
from watch_gameplay_mission8 import Play

FOLDER = "FORT_SP"
GETTING_IN, TANKS, GENERATORS, ROOM, EXTRACTION, WALL, RADAR = 0, 1, 2, 3, 4, 8, 9  # objectives
INTEL = (5, 6, 7)


def order_charge(play):
    """Puts the teammate beside the player and orders them to plant a charge (watch_gameplay_mission7.py)."""
    mission, psp = play.mission, play.psp
    here = position(psp)
    psp.write(mission.object_at(1) + 0x18, struct.pack("<3f", here[0] - 10, here[1] + 0.5, here[2] - 4))
    play.wait(1)
    for button in ("circle", "right", "cross"):
        mission.tap(**{button: True})
        psp.run_for(700_000)
    play.wait(7)  # they plant it, and it goes off 5 s later


def by_teammate(play, task, away):
    """Orders the teammate to plant until the thing is done; how often it took. Where they are put they cannot always get to it."""
    for n in range(1, 6):
        if beside(play.mission, play.node(task), (14, 20, 28, 36, 46), 8, low=-45, most=40):
            order_charge(play)
        play.enter(away)
        if play.wait(15, lambda: play.variable(task) == DONE):
            return n
    return 0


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
        every = (GETTING_IN, TANKS, GENERATORS, RADAR, ROOM, EXTRACTION)
        away = regions["player_start"]
        claims.check(mission.level_there() and [play.value(i) for i in every] == [0] * 6, "the level is there and nothing is done")
        claims.check([play.active(i) for i in every] == [1, 1, 1, 1, 1, 0] and play.can(EXTRACTION) == 0, "all but the extraction are objectives")
        room = mission.members(play.all_tasks(ROOM)[0])
        for index in range(2, max(mission.indices.values()) + 1):
            if index not in room:
                mission.kill(index)
                psp.run_for(30_000)

        first, second = play.all_tasks(GETTING_IN)
        places = [play.tasks[t][2][0] for t in (first, second)]
        claims.check(play.enter(places[0], lambda: play.value(GETTING_IN) == 1, 8), "being in one region of two does the first objective")
        # First, as intel lies with them, and they would kill the teammate.
        for n, i in enumerate(room):
            claims.check(play.value(ROOM) == 0, f"the room is not done with {n} of its people dead")
            mission.kill(i)
            play.wait(1)
        claims.check(play.wait(8, lambda: play.value(ROOM) == 1), "with all of them it is")
        for i in INTEL:
            ready = [t for t in play.all_tasks(i) if play.variable(t) == READY]
            claims.check(len(ready) == 1 and sum(play.variable(t) == 2 for t in play.all_tasks(i)) == 2, f"one of the three places of intel {i} is in use, the others have 2")
            if beside(mission, play.node(ready[0]), (10, 14, 18), 8, most=30):
                mission.tap(square=True)
            claims.check(play.wait(8, lambda: play.value(i) == 1), f"intel {i} taken with Square (bonus)")
        task = play.all_tasks(WALL)[0]
        mission.photograph(named_node(mission, play.node(task)), lambda: play.variable(task) == DONE)
        claims.check(play.wait(5, lambda: play.value(WALL) == 1), "a photo (bonus)")

        for n, task in enumerate(play.all_tasks(GENERATORS)):
            claims.check(play.value(GENERATORS) == 0 and play.blow_up(task, away), f"with {n} generators gone the objective is not done; a charge blows up another")
        claims.check(play.wait(5, lambda: play.value(GENERATORS) == 1), "with the fourth it is")

        psp.save(state.with_name("mission11-satchels.ppst"))
        for name, objective in (("the tanks", TANKS), ("the radar", RADAR)):
            task = play.all_tasks(objective)[0]
            claims.check(play.value(objective) == 0 and beside(mission, play.node(task), (14, 20, 28, 36, 46), 8, low=-45, most=40), f"something at {name} can be used")
            mission.tap(square=True)
            play.wait(6)
            play.enter(away)
            told = 0 if play.wait(15, lambda: play.variable(task) == DONE) else by_teammate(play, task, away)
            if told:
                print(f"      {name}: Square did not do it (on screen, the player has none left), the teammate was told to, {told} times")
            claims.check(play.wait(10, lambda: play.value(objective) == 1) and bool(told) == (objective == RADAR), f"{name}: done{' by the teammate' if told else ''}")

        claims.check(play.wait(60, lambda: play.active(EXTRACTION) == 1 or play.can(EXTRACTION) == 1), "then the extraction can be done")
        region = play.tasks[play.all_tasks(EXTRACTION)[0]][2][0]
        claims.check(play.value(EXTRACTION) == 0 and play.enter(region, lambda: play.value(EXTRACTION) == 1, 30), "in its region it is done")
        claims.check(play.ended(90), "then the level leaves memory")
        if next_state:
            psp.run_for(20_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission11.py ISO DIRECTORY STATE [STATE to save at the start of the next mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
