#!/usr/bin/env python3
"""Play the eighth mission that the menus of FTB2 offer, OLYMPIC_CAMP_SP, to its end, from its files
(docs/re/gameplay-missions.md). Takes an FTB2 ISO, its extracted files, and the start of that mission.
"""
import math
import pathlib
import struct
import sys
import zlib

from psp import HarnessError, launch
from watch_gameplay_common import Claims, position, stick, u32
from watch_gameplay_gates import ask
from watch_gameplay_mission import BY_INDEX, Mission, command, deploy_next, objectives, tasks
from watch_gameplay_mission2 import named_node
from watch_gameplay_mission5 import ACTION, DONE, LOCKED, NODE, READY, SHOWN, Objects, beside, unhurt
from watch_gameplay_sight import HEALTH_AT

FOLDER = "OLYMPIC_CAMP_SP"
PLANT, HEAL, RESTRAIN = 0x40000, 0x200, 0x80  # values of ACTION
POWER, GUNS, PHOTOS, HOSTAGES, PRISONER, HARMED = 0, 1, 2, 3, 4, 7  # objectives
IN_REGION = 0x92
WOUNDED = 11  # a stance
FARM, NEAR_1, NEAR_2 = 0x2681D80, 0x1902680, 0x2E813C0  # regions that scripts wait for the player in
HOST = {"gr_Host_A01": 0xB4FA99A9, "gr_Host_B01": 0x2DF3C813, "gr_Host_B02": 0x5AF4F885, "gr_Host_C01": 0xC4906D26,
        "gr_Host_C03": 0xB3975DB0, "gr_Host_D01": 0x2A9E0C0A, "gr_Host_D02": 0x5D993C9C, "gr_Host_E03": 0xCD26210D}


class Play:
    """A mission being played: what all the missions from here on need."""

    def __init__(self, psp, directory, folder):
        self.psp, self.mission = psp, Mission(psp, directory, folder)
        self.listed, self.tasks = list(objectives(self.mission.data)), list(tasks(self.mission.data))
        self.objects = Objects(directory, folder).records

    def node(self, task):
        return struct.unpack_from("<I", self.mission.data, self.tasks[task][0] + NODE)[0]

    def variable(self, task):
        """The value of the variable of the object that a task is about."""
        return self.mission.campaign_value(self.objects[self.node(task)][0])

    def value(self, i):
        return self.mission.campaign_value(self.listed[i][0])

    def can(self, i):
        return self.mission.campaign_value(self.listed[i][1])

    def active(self, i):
        return self.mission.campaign_value(self.listed[i][2])

    def all_tasks(self, i):
        return [t for one in self.listed[i][5] for t in one]

    def wait(self, seconds, until=lambda: False):
        for _ in range(int(seconds * 2)):
            self.psp.run_for(500_000)
            unhurt(self.mission)
            if until():
                return True
        return False

    def index(self, name):
        return self.mission.indices.get(zlib.crc32(name.encode()))

    def health(self, i):
        return struct.unpack("<f", self.psp.read(self.mission.object_at(i) + HEALTH_AT, 4))[0]

    def heal(self, i):
        """Stands around someone wounded until healing is offered, and presses Square."""
        x, y, z = self.mission.where(i)
        for away in (8, 12, 15):
            for k in range(8):
                px, pz = x + away * math.sin(k * math.pi / 4), z + away * math.cos(k * math.pi / 4)
                if self.mission.room(px, pz, y, 6) < 1.5:
                    continue
                self.mission.go(px, pz, y, 300_000)
                unhurt(self.mission)
                self.mission.face(x, z)
                if u32(self.psp, SHOWN) == 1 and u32(self.psp, ACTION) == HEAL:
                    self.mission.tap(square=True)
                    self.wait(5)
                    return self.health(i)
        return None

    def blow_up(self, task, away, distances=(20, 28, 36)):
        """Plants a charge where a task says, and goes away from it to a region, until the object is done."""
        if not beside(self.mission, self.node(task), distances, 12, action=PLANT):
            return False
        self.mission.tap(square=True)
        self.wait(2.5)
        self.mission.go(*self.mission.region_middle(away))
        return self.wait(25, lambda: self.variable(task) == DONE)

    def inside(self, number):
        return ask(self.mission, command(IN_REGION, 2, 0, 0, 0, number, 0, BY_INDEX, 0, 0x100)) & 1

    def enter(self, number, until=None, seconds=3):
        """Tries the floors of a region until the game says that the player is in it, or what is waited for is so, and then waits there."""
        wide, deep = self.mission.regions[number]
        left, _, top = self.mission.maps[number & 63]
        x0, z0 = (number & 0x7FFFF) >> 6, number >> 19
        for fx, fz in ((0.5, 0.5), (0.3, 0.3), (0.7, 0.3), (0.3, 0.7), (0.7, 0.7), (0.5, 0.2), (0.5, 0.8), (0.2, 0.5), (0.8, 0.5)):
            x, z = left + 10 * (x0 + wide * fx), top + 10 * (z0 + deep * fz)
            for floor in sorted({round(f[0], 1) for f in self.mission.world.under(x, z) if f[1] > 0.85}):
                self.mission.go(x, z, floor, 500_000)
                unhurt(self.mission)
                if until and until() or self.inside(number):
                    return self.wait(seconds, until) if until else True
        return False

    def ended(self, seconds):
        for _ in range(seconds * 2):
            self.psp.run_for(500_000)
            try:
                if not self.mission.level_there():
                    return True
            except HarnessError:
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
        claims.check(mission.level_there() and [play.value(i) for i in (POWER, GUNS, PHOTOS, HOSTAGES, PRISONER)] == [0] * 5, "the level is there and nothing is done")
        claims.check([play.active(i) for i in (POWER, GUNS, PHOTOS, HOSTAGES, PRISONER)] == [0, 1, 0, 0, 0], "the guns are the only objective")
        who = {name: play.index(name + "_Dyn_0") for name in HOST}
        wounded = [n for n, i in who.items() if i is not None and mission.stance(i) == WOUNDED and play.health(i) == 0]
        claims.check(all(i is not None for i in who.values()) and len(wounded) == 4, f"four of eight hostages are wounded, with stance {WOUNDED} and no health: {wounded}")
        claims.check(play.value(HARMED) == 2, "an objective over all of them as people to restrain has 2 at the start")
        for index in range(15, max(mission.indices.values()) + 1):
            mission.kill(index)
            psp.run_for(30_000)
        unhurt(mission)

        photos = play.all_tasks(PHOTOS)
        claims.check([play.variable(t) for t in photos] == [LOCKED] * 3, "the photos cannot be taken yet: their variables are 3")
        mission.go(*mission.region_middle(FARM))
        claims.check(play.wait(20, lambda: play.active(PHOTOS) == 1) and play.active(HOSTAGES) == 1 and [play.variable(t) for t in photos] == [READY] * 3,
                     "in a region the photos and the hostages become objectives, and the photos' variables 0")
        for task in photos:
            claims.check(play.value(PHOTOS) == 0, "the photos are not done")
            mission.photograph(named_node(mission, play.node(task)), lambda: play.variable(task) == DONE)
            play.wait(3)
        claims.check(play.value(PHOTOS) == 1, "with a photo of each of three they are")

        claims.check(play.active(PRISONER) == 0, "the prisoner is not yet an objective")
        mission.go(*mission.region_middle(NEAR_1))
        claims.check(play.wait(20, lambda: play.active(PRISONER) == 1), "in a region he becomes one")
        mission.go(*mission.region_middle(NEAR_2))
        play.wait(39)
        prisoner = play.index("POW")
        claims.check(mission.stance(prisoner) == WOUNDED and play.health(prisoner) == 0 and play.value(PRISONER) == 0, "he lies there wounded")
        healed = play.heal(prisoner)
        claims.check(healed == 1.0 and play.wait(10, lambda: play.value(PRISONER) == 1), f"healing is offered beside him; Square gives him {healed}, and the objective is done")

        for n, (name, variable) in enumerate(HOST.items()):
            i = who[name]
            claims.check(play.value(HOSTAGES) == 0, f"with {n} of the hostages done the objective is not")
            if name in wounded:
                healed = play.heal(i)
                claims.check(healed == 0.75 and mission.stance(i) != WOUNDED and mission.campaign_value(variable) == 0 and u32(psp, ACTION) == RESTRAIN,
                             f"{name} is healed to {healed}, and then restraining is offered")
            mission.restrain(i)
            claims.check(play.wait(6, lambda: mission.campaign_value(variable) == 1), f"{name} is done by restraining")
        claims.check(play.wait(5, lambda: play.value(HOSTAGES) == 1), "with all eight the objective is done")

        first, second = play.all_tasks(POWER)
        claims.check(play.blow_up(first, FARM) and play.active(POWER) == 1 and play.value(POWER) == 0, "a charge at the first of two things that were no objective makes them one")
        claims.check(play.blow_up(second, FARM) and play.wait(4, lambda: play.value(POWER) == 1), "one at the second does it")
        for task in play.all_tasks(GUNS):
            claims.check(play.value(GUNS) == 0 and play.blow_up(task, FARM), f"a charge blows up gun {task}")
        claims.check(play.wait(4, lambda: play.value(GUNS) == 1), "with three the guns are done: five charges were there to plant")
        claims.check(play.ended(50), "then the level leaves memory")
        if next_state:
            psp.run_for(20_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission8.py ISO DIRECTORY STATE [STATE to save at the start of the next mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
