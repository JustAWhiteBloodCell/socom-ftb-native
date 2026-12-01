#!/usr/bin/env python3
"""Play the fifth mission of FTB2 to its end, from its files (docs/re/gameplay-missions.md).

Takes an FTB2 ISO, its extracted files, and the start of the fifth mission that watch_gameplay_mission4.py saves.
"""
import math
import pathlib
import struct
import sys
import zlib

import watch_gameplay_collision as collision
from psp import HarnessError, launch
from watch_gameplay_common import Claims, position, stick, u32
from watch_gameplay_mission import Mission, deploy_next, entries, objectives, tasks
from watch_gameplay_mission2 import named_node
from watch_gameplay_sight import HEALTH_AT, PARKED

PHOTOS, PLANE, TRANSPORT = 1, 2, 5  # objectives
USE = 0x1000
LOCKED, READY, DONE = 3, 0, 1  # values of an object's variable
NODE = 0x7C  # of a task: the node it is about
SHOWN, ACTION = 0x08D3D444, 0x08D3D44C
HANGAR = 0x04883EC0  # the region that a script waits for the player in
EXAMINED = 0xBEE943C9  # the node whose variable that script tests too
CREW = (0xF08D495F, 0x90917861, 0xE79648F7, 0x7E9F194D, 0x099829DB)  # the characters that the last task's script tests


class Objects:
    """The records of ACTN, by node: the variable, how it is used, and the radius."""

    def __init__(self, directory, folder):
        self.records, self.sides = {}, {}
        for path in sorted(p for p in directory.rglob("*.ZDB") if folder == p.parent.name):
            for _, entry in entries(path.read_bytes(), b"ACTN"):
                begin = struct.unpack_from("<I", entry, 0x14)[0]
                for at in range(begin, len(entry) - 99, 100):
                    word = struct.unpack_from("<25I", entry, at)
                    self.records[word[2]] = word[5], word[15] & 15, struct.unpack_from("<f", entry, at + 0x44)[0]
                    self.sides[word[2]] = word[19]  # who can use it: docs/re/actions.md


def unhurt(mission):
    for who in (0, 1):
        mission.psp.write(mission.object_at(who) + HEALTH_AT, struct.pack("<f", 1000.0))


def beside(mission, node, distances, turns=12, action=USE, most=99, low=-24, place=None):
    """Stands around a node, at the roomiest spots first, and faces it or turns, until using it, or the other action, is offered."""
    x, y, z = place or named_node(mission, node)
    spots = []
    for away in distances:
        for k in range(16):
            px, pz = x + away * math.sin(k * math.pi / 8), z + away * math.cos(k * math.pi / 8)
            for floor in {mission.ground(px, pz, y), mission.ground(px, pz, y - 10)}:
                if floor is not None and low < floor - y < 6:
                    spots.append((min(mission.room(px, pz, floor), 9), px, pz, floor))
    for room, px, pz, floor in sorted(spots, key=lambda s: -s[0])[:most]:
        if room < 1:
            break
        mission.go(px, pz, floor, 400_000)
        unhurt(mission)
        here = position(mission.psp)
        for turn in (0, 0.3, -0.3, 0.6, -0.6) + tuple(k * 2 * math.pi / turns for k in range(1, turns)):
            collision.face(mission.psp, math.atan2(x - here[0], z - here[2]) + turn)
            mission.psp.run_for(350_000)
            if u32(mission.psp, SHOWN) == 1 and u32(mission.psp, ACTION) == action:
                return True
    return False


def main(disc, directory, state, next_state=None):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        mission = Mission(psp, directory, "AIRPORT_SP")
        mission.parked = PARKED
        listed, task_list, found = list(objectives(mission.data)), list(tasks(mission.data)), Objects(directory, "AIRPORT_SP").records

        def node_of(task):
            return struct.unpack_from("<I", mission.data, task_list[task][0] + NODE)[0]

        def value(i):
            return mission.value(listed[i][0])

        def active(i):
            return mission.campaign_value(listed[i][2])

        def wait(seconds, until):
            for _ in range(int(seconds * 2)):
                psp.run_for(500_000)
                unhurt(mission)
                if until():
                    return True
            return False

        plane = node_of(listed[PLANE][5][0][0])
        variable, kind, radius = found[plane]
        print(f"      the plane's record: use {kind}, radius {radius}; the examined node's: use {found[EXAMINED][1]}, radius {found[EXAMINED][2]}")
        claims.check(mission.level_there() and active(PHOTOS) == 1 and value(PHOTOS) == 0, "the level is there, the photos are an objective and not done")
        claims.check(active(PLANE) == 0 and mission.campaign_value(variable) == LOCKED, "the plane is not yet an objective, and its variable is 3")
        kinds = [(mission.campaign_value(o[1]), {mission.campaign_value(found[node_of(t)][0]) for t in one if 5 <= task_list[t][1] <= 8}) for o in listed for one in [[t for s in o[5] for t in s]]]
        kinds = [(allowed, values) for allowed, values in kinds if values]
        print(f"      objectives with objects, (the variable at 34, the values of its objects' variables): {kinds}")
        claims.check(len(kinds) >= 3 and {a for a, _ in kinds} == {0, 1} and all(v <= {READY, 2} if a else v == {LOCKED} for a, v in kinds), "objects are at 3 where the variable at 34 of their objective is 0, else at 0 or 2")
        for index in range(7, max(mission.indices.values()) + 1):
            if index not in [mission.indices.get(h) for h in CREW]:
                mission.kill(index)
                psp.run_for(30_000)
        unhurt(mission)
        pictures, taken = [node_of(t) for s in listed[PHOTOS][5] for t in s], []
        for node in pictures:
            one = found[node][0]
            if mission.campaign_value(one) == READY:
                taken.append(mission.photograph(named_node(mission, node), lambda: mission.campaign_value(one) == DONE))
                unhurt(mission)
        psp.run_for(2_000_000)
        claims.check(taken and all(taken) and value(PHOTOS) == 1 and active(PLANE) == 1, f"{len(taken)} photos do it, and the plane becomes an objective")
        x, _, z = named_node(mission, plane)
        claims.check(mission.campaign_value(variable) == LOCKED and not beside(mission, plane, (46,), 6, most=3, low=-3), "its variable is still 3, and using it is not offered")
        mission.go(*mission.region_middle(HANGAR, 0.0), 0.0)
        claims.check(not wait(8, lambda: mission.campaign_value(variable) != LOCKED), "being in the hangar's region alone does not change that")

        first = found[EXAMINED][0]
        claims.check(mission.level_there(), "the mission goes on")
        offered = beside(mission, EXAMINED, (14, 20, 26), 1, low=-3)
        claims.check(offered and mission.campaign_value(first) == READY, "an object in the hangar can be used")
        mission.tap(square=True)
        claims.check(wait(6, lambda: mission.campaign_value(first) == DONE), "Square does, and sets its variable")
        mission.go(*mission.region_middle(HANGAR, 0.0), 0.0)
        claims.check(wait(20, lambda: mission.campaign_value(variable) == READY) and active(TRANSPORT) == 1,
                     "then, in the region, the plane's variable becomes 0 and the last objective active")
        # They come to the plane and kill the player there.
        crew = [mission.indices[h] for h in CREW if h in mission.indices]
        for k, index in enumerate(crew):
            claims.check(value(TRANSPORT) == 0, f"the last objective is not done with {k} of the crew dead")
            mission.kill(index)
            wait(3, lambda: False)
        claims.check(wait(10, lambda: value(TRANSPORT) == 1), f"it is with all {len(crew)}")
        claims.check(value(PLANE) == 0 and beside(mission, plane, (46, 56, 36), 12, low=-3), "using the plane is offered, with no satchel carried")
        before = psp.status()["us"]
        mission.tap(square=True)
        blown = wait(20, lambda: mission.campaign_value(variable) == DONE)
        claims.check(blown, f"Square blows it up: after {(psp.status()['us'] - before) / 1e6:.1f} s its variable is 1")
        done = wait(10, lambda: value(PLANE) == 1)
        claims.check(done, f"and the objective is done at {(psp.status()['us'] - before) / 1e6:.1f} s")

        gone = False
        for _ in range(120):
            psp.run_for(500_000)
            try:
                gone = not mission.level_there()
            except HarnessError:
                gone = True
            if gone:
                break
        claims.check(gone, f"then the level leaves memory, {(psp.status()['us'] - before) / 1e6:.0f} s after the press at the plane")
        if next_state and gone:
            psp.run_for(15_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission5.py ISO DIRECTORY STATE [STATE to save at the start of the next mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
