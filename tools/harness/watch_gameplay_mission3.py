#!/usr/bin/env python3
"""Play the third mission to its end, as watch_gameplay_mission.py does the first, and check what is new in it.

Takes an FTB2 ISO, its extracted files, and the state that watch_gameplay_mission2.py saves at the start of that mission.
"""
import pathlib
import struct
import sys
import zlib

from psp import launch
from watch_gameplay_common import Claims, stick, u32
from watch_gameplay_mission import Mission, deploy_next, memory

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_missions import areas, groups, objectives, tasks  # noqa: E402

CHARGES, WAREHOUSE, HOSTAGES, EQUIPMENT, CIVILIANS, EXTRACTION = range(6)
HOSTAGE_REGION = 0x03081180  # a script waits for the player in it, and decides the rescue
DEAD = 12
TAG = (0x09, 0x29, 0x0A)


def named(mission, name):
    return mission.indices.get(zlib.crc32(name.encode()))


def main(disc, directory, state, next_state=None):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        mission = Mission(psp, directory, "HEROIN_COMPLEX_SP")
        listed, task_list, area_list = list(objectives(mission.data)), list(tasks(mission.data)), list(areas(mission.data))
        ram = memory(psp)
        places = {}
        for i, o in enumerate(listed):
            places[i] = [x for x in range(0x1000000, len(ram) - 8, 4) if ram[x:x + 4] == struct.pack("<I", o[2]) and ram[x + 7] in TAG and ram[x + 6] == 0]

        def active(i):
            return u32(psp, 0x08800000 + places[i][0] + 4) & 0xFFFFFF

        def value(i):
            return mission.value(listed[i][0])

        def kill(index):
            mission.kill(index)
            psp.run_for(400_000)

        claims.check(mission.level_there(), "the level is in memory")
        claims.check([i for i in range(6) if active(i) == 1] == [CHARGES, WAREHOUSE, EQUIPMENT, CIVILIANS], "four objectives are active at the start")
        guards = mission.members(0)
        numbers, listed_groups = [area_list[a][0] for a in task_list[0][3]], [sum(len(one) for one in area_list[a][1]) for a in task_list[0][3]]
        names = list(groups(mission.data))
        used = {names[g] for a in task_list[0][3] for one in area_list[a][1] for g in one if any(zlib.crc32(names[g] + b"_Dyn_%d" % k) in mission.indices for k in range(12))}
        claims.check(len(used) == sum(numbers) < sum(listed_groups), f"areas with numbers {numbers} list {sum(listed_groups)} groups, of which {len(used)} are here, with {len(guards)} characters")

        for index in guards[:-1]:
            kill(index)
        psp.run_for(2_500_000)
        claims.check(value(WAREHOUSE) == 0, "with one guard left the warehouse is not done")
        kill(guards[-1])
        psp.run_for(3_000_000)
        claims.check(value(WAREHOUSE) == 1, "with the last it is")

        # Workers of group I are unarmed: killing the first set the secondary objective to 2 (one-off).
        civilians = [i for i in (named(mission, "gr_Pop_I01_Dyn_0"), named(mission, "gr_Pop_I02_Dyn_0")) if i is not None]
        hostages = [i for i in (named(mission, f"gr_Host_A0{n}_Dyn_0") for n in (1, 2, 3)) if i is not None]
        last = max(mission.indices.values())
        for index in range(2, last + 1):
            if index not in civilians + hostages and u32(psp, mission.object_at(index) + 0x368) & 31 != DEAD:
                mission.kill(index)
                psp.run_for(150_000)
        mission.heal()
        psp.run_for(2_000_000)
        claims.check(value(CIVILIANS) == 0, "with everyone else dead the civilians' objective is still 0")
        before = []
        for index in civilians:
            before.append(value(CIVILIANS))
            mission.heal()
            mission.restrain(index)
            psp.run_for(1_500_000)
        claims.check(before == [0] * len(civilians) and value(CIVILIANS) == 1, f"restraining them does it, with the last of {len(civilians)}")

        photo = "n_PhotoEquip01"
        mission.heal()
        taken = mission.photograph(mission.shown([photo])[photo][1], lambda: value(EQUIPMENT) == 1)
        claims.check(taken and value(CHARGES) == 0, "the equipment is photographed")

        charges = [f"gn_C4_{c}" for c in "ABCDE"]
        here = mission.shown(charges)
        away = mission.region_middle(task_list[18][2][0])
        done = []
        for name in charges:
            mission.heal()
            mission.stand_by(here[name][1], (14, 18, 20))
            mission.tap(square=True)
            psp.run_for(3_000_000)
            mission.go(*away)
            psp.run_for(12_000_000)
            done.append(value(CHARGES))
        claims.check(done == [0, 0, 0, 0, 1], f"the charges are done with the fifth: {done}")

        claims.check((active(HOSTAGES), value(HOSTAGES), active(EXTRACTION)) == (0, 0, 0), "the hostages' objective and the extraction are not active")
        mission.heal()
        for index in hostages:
            if mission.restrain(index):
                break
        psp.run_for(2_000_000)
        claims.check(active(HOSTAGES) == 1 and value(HOSTAGES) == 0, "with a hostage restrained it is active but not done")
        mission.heal()
        mission.go(*mission.region_middle(HOSTAGE_REGION, 0.0), 0.0)
        psp.run_for(6_000_000)
        claims.check(value(HOSTAGES) == 1 and active(EXTRACTION) == 1, "in the region that a script waits for the player in, it is done, and the extraction is active")
        claims.check(value(EXTRACTION) == 0 and mission.level_there(), "control, the extraction is not done and the level is there")
        mission.heal()
        for number in task_list[18][2]:
            mission.go(*mission.region_middle(number))
            psp.run_for(4_000_000)
            if value(EXTRACTION) == 1:
                break
        claims.check(value(EXTRACTION) == 1, "in an extraction region, it is done")
        psp.run_for(35_000_000)
        claims.check(not mission.level_there(), "35 s later the level is gone: the mission has ended")
        if next_state and not mission.level_there():
            psp.run_for(15_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission3.py ISO DIRECTORY STATE [STATE to save at the start of the fourth mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
