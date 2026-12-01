#!/usr/bin/env python3
"""Play the twelfth mission that the menus of FTB2 offer, SOVIET_BASE_SP, to its end, from its files
(docs/re/gameplay-missions.md). Takes an FTB2 ISO, its extracted files, and the start of that mission.
"""
import math
import pathlib
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, position, stick, u32
from watch_gameplay_mission import deploy_next
from watch_gameplay_mission2 import named_node
from watch_gameplay_mission5 import DONE, LOCKED, READY, beside
from watch_gameplay_mission7 import named_regions
from watch_gameplay_mission8 import Play

ORDER = 0x08D3DC88  # 1 while the screen says what the teammate can be told to do with what the crosshair is at
FOLDER = "SOVIET_BASE_SP"
VALLEY, RADAR, ENTRY, BASE, INTEL, TARGET, HOSTAGES, POWER = 0, 1, 2, 3, 4, 5, 7, 8  # objectives
AFTER_RADAR = (ENTRY, BASE, INTEL, HOSTAGES)  # whose record names the radar's


def told(play, task, distances=(16, 12, 20), off=5, shown=True):
    """Stands around an object, facing it, with the teammate beside, and gives the order at its place in the wheel, until it is done."""
    mission, psp = play.mission, play.psp
    x, y, z = named_node(mission, play.node(task))
    for away in distances:
        for k in range(8):
            px, pz = x + away * math.sin(k * math.pi / 4), z + away * math.cos(k * math.pi / 4)
            floor = mission.ground(px, pz, y - 8)
            if floor is None or abs(floor - (y - 8)) > off or mission.room(px, pz, floor) < 1.5:
                continue
            mission.go(px, pz, floor, 500_000)
            here = position(psp)
            side = max(((mission.room(here[0] + dx, here[2] + dz, floor), dx, dz) for dx, dz in ((14, 0), (-14, 0), (0, 14), (0, -14))))
            psp.write(mission.object_at(1) + 0x18, struct.pack("<3f", here[0] + side[1], floor + 0.5, here[2] + side[2]))
            mission.face(x, z)
            if shown and not u32(psp, ORDER):
                continue
            for button in ("circle", "right", "cross"):
                mission.tap(**{button: True})
                psp.run_for(700_000)
            if play.wait(20, lambda: play.variable(task) == DONE):
                return True
    return False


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
        claims.check(mission.level_there() and [play.value(i) for i in (VALLEY, RADAR, *AFTER_RADAR, TARGET)] == [0] * 7, "the level is there and nothing is done")
        claims.check([play.active(i) for i in (VALLEY, RADAR, TARGET)] == [1] * 3 and [(play.can(i), play.active(i)) for i in AFTER_RADAR] == [(0, 0)] * 4,
                     "three are objectives; four that name the radar's are not and cannot be done")
        intel = [t for t in play.all_tasks(INTEL) if play.variable(t) == LOCKED]
        claims.check(len(intel) == 1 and len(play.all_tasks(INTEL)) == 15, "one of fifteen places of intel has 3, the others 2")

        for n, index in enumerate(mission.members(play.all_tasks(VALLEY)[0])):
            claims.check(play.value(VALLEY) == 0, f"with {n} of the first people dead their objective is not done")
            mission.kill(index)
            play.wait(1)
        claims.check(play.wait(5, lambda: play.value(VALLEY) == 1), "with the last it is")
        people, thing = play.all_tasks(RADAR)
        for index in mission.members(people):
            mission.kill(index)
            play.wait(1)
        claims.check(not play.wait(4, lambda: play.value(RADAR) == 1), "the people at the radar dead are not enough")
        claims.check([play.can(i) for i in AFTER_RADAR] == [0] * 4 and not beside(mission, play.node(thing), (14, 20), 6, most=8, low=-12), "using its object is not offered")
        claims.check(told(play, thing), "the teammate, told to, puts it out of use")
        claims.check(play.wait(6, lambda: play.value(RADAR) == 1), "which does the radar's objective")
        claims.check(play.wait(5, lambda: [(play.can(i), play.active(i)) for i in AFTER_RADAR] == [(1, 1)] * 4) and play.variable(intel[0]) == READY,
                     "then those four are objectives and can be done, and the intel's variable is 0")
        host = [i for i in range(2, 23) if i in [play.index(f"gr_Host_A0{k}_Dyn_0") for k in (1, 2, 3)]]
        for index in range(3, max(mission.indices.values()) + 1):
            if not any(index in mission.members(t) for t in play.all_tasks(BASE)):
                mission.kill(index)
                psp.run_for(30_000)
        mission.restrain(host[0])
        claims.check(play.wait(8, lambda: play.value(HOSTAGES) == 1), f"the {len(host)} hostage of this run restrained does the third")
        for t in play.all_tasks(BASE):
            some = mission.members(t)
            claims.check(some and play.value(BASE) == 0, f"the base's is not done before the {len(some)} people of its task {t}")
            for index in some:
                mission.kill(index)
                play.wait(1)
        claims.check(play.wait(6, lambda: play.value(BASE) == 1), "with those of all three it is")
        claims.check(play.value(ENTRY) == 0 and play.enter(regions["OBJEnterBase"], lambda: play.value(ENTRY) == 1, 10), "being in a region does the entry")
        if beside(mission, play.node(intel[0]), (10, 14, 18), 8, most=30):
            mission.tap(square=True)
        claims.check(play.wait(8, lambda: play.value(INTEL) == 1), "intel taken with Square")
        away = regions["OBJEnterBase"]
        for task in play.all_tasks(POWER):
            claims.check(play.value(POWER) == 0 and play.blow_up(task, away), "a charge (bonus)")
        claims.check(play.wait(5, lambda: play.value(POWER) == 1), "with both of them that is done")
        task = play.all_tasks(TARGET)[0]
        claims.check(play.value(TARGET) == 0 and beside(mission, play.node(task), (14, 20, 28, 36, 46), 8, low=-45, most=40), "what the last is about can be used")
        mission.tap(square=True)
        play.wait(2.5)
        play.enter(away)
        claims.check(play.wait(25, lambda: play.variable(task) == DONE) and play.value(TARGET) == 1, "a satchel does it")
        claims.check(play.ended(90), "then the level leaves memory")
        if next_state:
            psp.run_for(20_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission12.py ISO DIRECTORY STATE [STATE to save at the start of the next mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
