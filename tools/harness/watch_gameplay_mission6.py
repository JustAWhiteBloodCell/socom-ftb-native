#!/usr/bin/env python3
"""Play the sixth mission of FTB2 that the menus offer, the dam, to its end, from its files (docs/re/gameplay-missions.md).

Takes an FTB2 ISO, its extracted files, and the start of that mission.
"""
import pathlib
import struct
import sys
import zlib

from psp import HarnessError, launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_mission import Mission, groups, objectives, tasks
from watch_gameplay_mission2 import named_node
from watch_gameplay_mission5 import DONE, NODE, READY, Objects, beside, unhurt

PLANT = 0x40000
ELIMINATE, GUN, COMPLEX, PHOTO, CHARGES, INTEL, DEMOLISH, EXTRACTION = range(8)


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        mission = Mission(psp, directory, "DAM_SP")
        listed, task_list, found = list(objectives(mission.data)), list(tasks(mission.data)), Objects(directory, "DAM_SP").records

        def sets(i):
            return [t for one in listed[i][5] for t in one]

        def node_of(task):
            return struct.unpack_from("<I", mission.data, task_list[task][0] + NODE)[0]

        def variable(task):
            return mission.campaign_value(found[node_of(task)][0])

        def value(i):
            return mission.value(listed[i][0])

        def all_values():
            return [value(i) for i in range(EXTRACTION + 1)]

        def wait(seconds, until=lambda: False):
            for _ in range(int(seconds * 2)):
                psp.run_for(500_000)
                unhurt(mission)
                if until():
                    return True
            return False

        claims.check(mission.level_there() and all_values() == [0] * 8, "the level is there and nothing is done")
        claims.check([mission.campaign_value(o[1]) for o in listed[:8]] == [1] * 7 + [0], "all but the extraction can be done")
        unhurt(mission)
        wanted = {i for t in sets(GUN) + sets(ELIMINATE) for i in (mission.members(t) if task_list[t][1] == 11 else [])}
        people = [i for g in groups(mission.data) if g.startswith(b"gr_Pop") for k in range(12) if (i := mission.indices.get(zlib.crc32(g + b"_Dyn_%d" % k))) is not None]
        for index in sorted(set(people) - wanted):
            mission.kill(index)
            psp.run_for(30_000)
        unhurt(mission)
        claims.check(all_values() == [0] * 8, f"the {len(set(people) - wanted)} others are dead, and nothing is done")

        crew = mission.members(next(t for t in sets(GUN) if task_list[t][1] == 11))
        region = next(t for t in sets(GUN) if task_list[t][1] == 12)
        mission.go(*mission.region_middle(task_list[region][2][0]))
        claims.check(wait(5, lambda: value(GUN) == 1), f"the gun: being in the region behind it does it, with its crew of {len(crew)} alive")
        for index in crew:
            mission.kill(index)
            psp.run_for(100_000)

        first, second = sets(COMPLEX)
        mission.go(*mission.region_middle(task_list[first][2][0]))
        claims.check(wait(5, lambda: value(COMPLEX) == 1), "the complex: one of its two regions does it")

        def away():
            """What goes off kills the player beside it, however healthy."""
            mission.go(*mission.region_middle(task_list[second][2][0]))
            unhurt(mission)

        photos = [value(PHOTO)]
        for n, task in enumerate(sets(CHARGES)):
            claims.check(value(CHARGES) == 0, f"the charges are not done after {n}")
            claims.check(beside(mission, node_of(task), (20, 17, 23), 1, PLANT), "a charge is offered")
            mission.tap(square=True)
            wait(2.5)
            away()
            claims.check(wait(14, lambda: variable(task) == DONE), "and goes off")
            photos.append(value(PHOTO))
        claims.check(wait(6, lambda: value(CHARGES) == 1), "they are after the third")

        claims.check(photos[0] == 0 and photos[-1] == 2, f"the secondary photos, of what the charges blow up, fail (2): {photos} after each")
        there = [t for t in sets(INTEL) if variable(t) == READY]
        for task in there:
            claims.check(value(INTEL) == 0 and beside(mission, node_of(task), (18, 14, 24, 10), 1), "the intel is offered")
            mission.tap(square=True)
            wait(5, lambda: variable(task) == DONE)
        claims.check(wait(5, lambda: value(INTEL) == 1), f"taking it does it, {len(there)} of {len(sets(INTEL))} places were in use")

        task, = sets(DEMOLISH)
        claims.check(value(DEMOLISH) == 0 and beside(mission, node_of(task), (30, 24, 40, 50), 8), "the thing to demolish can be used")
        mission.tap(square=True)
        wait(2.5)
        away()
        claims.check(wait(20, lambda: variable(task) == DONE) and wait(10, lambda: value(DEMOLISH) == 1), "Square does it")

        # Read before the end: the mission may be over at once.
        before = all_values()
        claims.check(mission.campaign_value(listed[EXTRACTION][1]) == 1 or wait(90, lambda: mission.campaign_value(listed[EXTRACTION][1]) == 1), f"then the extraction can be done: {before}")
        claims.check(value(ELIMINATE) == 0 and value(PHOTO) == 2 and value(EXTRACTION) == 0, "the two secondary objectives are not done and failed, and the extraction is not done")
        psp.save(state.with_name("mission6-extraction.ppst"))
        mission.go(*mission.region_middle(task_list[sets(EXTRACTION)[0]][2][0]))
        claims.check(wait(5, lambda: value(EXTRACTION) == 1), "in its region it is done")
        gone = False
        for _ in range(120):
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
        sys.exit("usage: watch_gameplay_mission6.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
