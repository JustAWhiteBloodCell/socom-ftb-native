#!/usr/bin/env python3
"""Play the seventh mission that the menus of FTB2 offer, the first of the two in the village, to its end, from its files
(docs/re/gameplay-missions.md). Takes an FTB2 ISO, its extracted files, and the start of that mission.
"""
import pathlib
import struct
import sys
import zlib

from psp import HarnessError, launch
from watch_gameplay_common import Claims, position, stick, u32
from watch_gameplay_gates import ask
from watch_gameplay_mission import BY_INDEX, Mission, command, level_nodes, objectives, tasks
from watch_gameplay_mission5 import DONE, NODE, Objects, beside, unhurt

FOLDER = "VILLAGE_SP1"
HOUSES, WIFE, CONVOY, BRIDGE = 3, 5, 6, 7  # objectives
IN_REGION = 0x92
SPAN = 0xBB3C5285  # the node by which the bridge is blown up
REBEL, SIDE = 0x80000000, 0xD8  # a bit of that word of a character
# By house: the variable that says it is done, and the regions to enter if it is the rebels'. If not, its two people are dealt with.
HOUSE = {"SlumHouse1": (0xC8A3E4AE, (0x6C02B40, 0x6C82900, 0x7002E40)), "SlumHouse2": (0x38E26949, (0x6503D00,)), "SlumHouse3": (0x2F1DC054, (0x8182C00, 0x8182F40))}


def named_regions(mission_data):
    """{name: number} of the regions of an AIMm entry."""
    out = {}
    for at in range(0, len(mission_data) - 32, 4):
        number, size, flags = struct.unpack_from("<3I", mission_data, at)
        name = mission_data[at + 16:at + 28].split(b"\0")[0]
        if flags >> 28 == 0xF and 0 < size & 0xFFFF < 400 and 0 < size >> 16 < 400 and len(name) > 2 and name.isascii():
            out.setdefault(name.decode(), number)
    return out


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        mission = Mission(psp, directory, FOLDER)
        listed, task_list, found = list(objectives(mission.data)), list(tasks(mission.data)), Objects(directory, FOLDER).records
        regions = named_regions(next(p for p in directory.rglob("SP1.ZDB") if p.parent.name == FOLDER).read_bytes())

        def index(name):
            return mission.indices.get(zlib.crc32(name.encode()))

        def value(i):
            return mission.value(listed[i][0])

        def active(i):
            return mission.campaign_value(listed[i][2])

        def wait(seconds, until=lambda: False):
            for _ in range(int(seconds * 2)):
                psp.run_for(500_000)
                unhurt(mission)
                if until():
                    return True
            return False

        def inside(number):
            return ask(mission, command(IN_REGION, 2, 0, 0, 0, number, 0, BY_INDEX, 0, 0x100)) & 1

        def enter(number, until=lambda: False, seconds=3):
            """Tries the floors of a region until the game says that the player is in it."""
            wide, deep = mission.regions[number]
            left, _, top = mission.maps[number & 63]
            x0, z0 = (number & 0x7FFFF) >> 6, number >> 19
            for fx, fz in ((0.5, 0.5), (0.3, 0.3), (0.7, 0.3), (0.3, 0.7), (0.7, 0.7), (0.5, 0.2), (0.5, 0.8), (0.2, 0.5), (0.8, 0.5)):
                x, z = left + 10 * (x0 + wide * fx), top + 10 * (z0 + deep * fz)
                for floor in sorted({round(f[0], 1) for f in mission.world.under(x, z) if f[1] > 0.85}):
                    mission.go(x, z, floor, 500_000)
                    unhurt(mission)
                    if inside(number) and wait(seconds, until):
                        return True
            return False

        claims.check(mission.level_there() and [value(i) for i in (HOUSES, WIFE, CONVOY, BRIDGE)] == [0] * 4, "the level is there and nothing is done")
        claims.check([active(i) for i in (HOUSES, WIFE, CONVOY, BRIDGE)] == [1, 0, 1, 1], "the wife is the one that is not yet an objective")
        unhurt(mission)
        entered = enter(regions["rebel_intro1"], lambda: True)
        wait(8)
        people = {name: [i for k in (0, 1) if (i := index(f"{name}_Dyn_{k}")) is not None] for name in HOUSE}
        sides = {name: [f"{u32(psp, mission.object_at(i) + SIDE):08x}" for i in who] for name, who in people.items()}
        rebels = [name for name, who in people.items() if u32(psp, mission.object_at(who[0]) + SIDE) & REBEL]
        claims.check(entered and len(rebels) == 1, f"one house of three is the rebels', by word D8 of those in it: {sides}")
        for name, (done, numbers) in HOUSE.items():
            claims.check(value(HOUSES) == 0 and mission.campaign_value(done) == 0, f"before {name} neither it nor the objective is done")
            if name in rebels:
                for number in numbers:
                    if enter(number, lambda: mission.campaign_value(done) == 1, 12):
                        break
            else:
                for i in people[name]:
                    mission.kill(i)
                    psp.run_for(200_000)
            claims.check(wait(15, lambda: mission.campaign_value(done) == 1), f"{name} is done by {'going in' if name in rebels else 'the death of its two'}")
        claims.check(wait(20, lambda: value(HOUSES) == 1), "with the three of them the houses are done")
        claims.check(not wait(5, lambda: active(WIFE) == 1), "the wife is still no objective")
        claims.check(enter(regions["NIGHTOWLobj"], lambda: active(WIFE) == 1, 25), "she becomes one in a region of her own")
        guards = mission.members(8)
        for k, i in enumerate(guards):
            claims.check(value(WIFE) == 0, f"the wife's is not done with {k} of her guards dead")
            mission.kill(i)
            wait(1)
        wait(4)
        claims.check(value(WIFE) == 0, "nor with all of them")
        mission.restrain(index("wife_Dyn_0"))
        claims.check(wait(10, lambda: value(WIFE) == 1), "with her restrained too it is")

        psp.save(state.with_name("mission7-wife.ppst"))
        convoy = mission.members(9)
        task = next(t for t in listed[CONVOY][5][0] if task_list[t][1] == 8)
        node = struct.unpack_from("<I", mission.data, task_list[task][0] + NODE)[0]
        shown = {struct.unpack_from("<I", mission.level[1], n + 4)[0]: n for root in level_nodes.worlds(mission.level[1]) for n, _ in level_nodes.nodes(mission.level[1], root)}

        def there():
            return u32(psp, mission.level[2] + shown[node] + 0x98) & 1

        claims.check(not there() and enter(regions["convoyout"], lambda: True) and not wait(8, there), "the convoy is not there, and does not come when the player goes to where it comes out")
        claims.check(enter(regions["rushtrig1"], lambda: True) and not wait(12, lambda: False) and enter(regions["NIGHTOWLobj"], lambda: True), "two other regions first")
        wait(8)
        claims.check(enter(regions["convoyout"], lambda: True) and wait(40, there), "then it comes")
        wait(25)
        for k, i in enumerate(convoy):
            mission.kill(i)
            wait(1)
        wait(4)
        claims.check(value(CONVOY) == 0, f"the convoy's is not done with its {len(convoy)} dead")
        psp.save(state.with_name("mission7-convoy.ppst"))
        claims.check(beside(mission, node, (20, 30, 40, 55), 8, place=(*listed[CONVOY][3][:1], 163.0, listed[CONVOY][3][1])), "what is to be demolished can be used")
        mission.tap(square=True)
        wait(2.5)
        enter(regions["rebel_intro1"], lambda: True)
        claims.check(wait(20, lambda: mission.campaign_value(found[node][0]) == DONE) and wait(10, lambda: value(CONVOY) == 1), "with the charge gone off it is")
        psp.save(state.with_name("mission7-bridge.ppst"))
        claims.check(not wait(15, lambda: value(BRIDGE) == 1) and beside(mission, SPAN, (14, 20, 28, 36), 8, low=-40), "an object at the bridge can be used")
        mission.tap(square=True)
        claims.check(not wait(16, lambda: value(BRIDGE) == 1), "Square does nothing there: the one charge went to the convoy (the screen says that the teammate has to place this one)")
        here = position(psp)
        psp.write(mission.object_at(1) + 0x18, struct.pack("<3f", here[0] - 26, here[1] + 0.5, here[2] - 4))
        wait(1)
        for button in ("circle", "right", "cross"):
            mission.tap(**{button: True})
            psp.run_for(700_000)
        wait(5)
        # A script kills whoever is on the bridge or under it when it goes; the teammate walks away by itself.
        claims.check(enter(regions["rebel_intro1"], lambda: True) and wait(40, lambda: value(BRIDGE) == 1), "an order to the teammate does it")
        gone = False
        for _ in range(160):
            psp.run_for(500_000)
            try:
                gone = not mission.level_there()
            except HarnessError:
                gone = True
            if gone:
                break
        claims.check(gone, "then the level leaves memory")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_mission7.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
