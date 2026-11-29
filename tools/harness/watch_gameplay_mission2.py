#!/usr/bin/env python3
"""Play the second mission to its end, as watch_gameplay_mission.py does the first, and check what is new in it.

Takes an FTB2 ISO, its extracted files, and the state that watch_gameplay_mission.py saves at the start of that mission.
"""
import pathlib
import struct
import sys
import zlib

from psp import launch
from watch_gameplay_common import Claims, buttons, position, stick, u32
from watch_gameplay_mission import Mission, memory, named_node

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_missions import areas, objectives, tasks  # noqa: E402

VILLAGE, PLANTATION, FACILITY, VENT, LOCATE, RESCUE, INTEL, STASH, HOSTILE = 0, 1, 2, 3, 4, 5, 6, 7, 8
SECONDARY, BONUS = 1, 0x10
ASLEEP, LEADER = 5, 13
TAG = (0x09, 0x29, 0x0A)
DEAD = 12


def hostile_groups(mission):
    """Indices of the characters called gr_Pop_, whose group is in an area."""
    found = {}
    for area in "ABCDEFGHIJKLMNOPQR":
        for group in range(1, 12):
            for k in range(12):
                hashed = zlib.crc32(b"gr_Pop_%s%02d_Dyn_%d" % (area.encode(), group, k))
                if hashed in mission.indices:
                    found[mission.indices[hashed]] = area
    return found


def hostages(mission):
    """Indices of the characters that are hostages of one of the rescue objective's sets."""
    return sorted(mission.indices[h] for c in "ABCDEF" for n in range(1, 5) if (h := zlib.crc32(b"gr_Host_%s%02d_Dyn_0" % (c.encode(), n))) in mission.indices)


def deploy_next(psp, next_state):
    for _ in range(4):
        psp.press("cross", 6, 4_000_000)
    for _ in range(3):
        psp.press("right", 6, 1_500_000)
    psp.press("cross", 6, 45_000_000)
    psp.save(next_state)
    print(f"  reported: the next mission's start is in {next_state}")


def main(disc, directory, state, next_state=None):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(200_000)
        mission = Mission(psp, directory, "POPPY_FIELD_SP")
        listed, task_list, area_list = list(objectives(mission.data)), list(tasks(mission.data)), list(areas(mission.data))
        names = [o[0] for o in listed]
        ram = memory(psp)

        def activating(i):
            at = [x for x in range(0x1000000, len(ram) - 8, 4) if ram[x:x + 4] == struct.pack("<I", listed[i][2]) and ram[x + 7] in TAG and ram[x + 6] == 0]
            return u32(psp, 0x08800000 + at[0] + 4) & 0xFFFFFF if at else None

        def value(i):
            return mission.value(names[i])

        claims.check(mission.level_there(), "the level is in memory")
        claims.check([i for i in range(len(listed)) if activating(i) == 1] == [VILLAGE, PLANTATION, INTEL, STASH],
                     "four objectives have an activating variable of 1")
        present = hostile_groups(mission)
        for task in (0, 1, 2):
            members = mission.members(task)
            wanted = sum(area_list[a][0] for a in task_list[task][3])
            claims.check(len(members) == wanted, f"task {task}: {len(members)} characters, the sum of its areas' numbers is {wanted}")

        # The village, whose areas are of one task.
        village = mission.members(0)
        for index in village[:-1]:
            mission.kill(index)
            psp.run_for(400_000)
        psp.run_for(1_500_000)
        before = value(VILLAGE)
        mission.kill(village[-1])
        psp.run_for(3_000_000)
        claims.check((before, value(VILLAGE)) == (0, 1), "the village is done with the last of its enemies")
        # The plantation's objective has two sets of tasks: one is not enough.
        for task, want in ((1, 0), (2, 1)):
            for index in mission.members(task):
                mission.kill(index)
                psp.run_for(400_000)
            psp.run_for(3_000_000)
            claims.check(value(PLANTATION) == want, f"two sets, after task {task} the objective is {value(PLANTATION)}")
        for index in present:
            if u32(psp, mission.object_at(index) + 0x368) & 31 != DEAD:
                mission.kill(index)
                psp.run_for(150_000)
        # The others do not belong to a group and are put to sleep, where killing one failed an objective.
        mission.set_param(LEADER, ASLEEP, 1)
        mission.heal()

        claims.check(activating(FACILITY) == 1, "the fifth, the facility, became active on the way")
        # The facility is on the second map.
        number = task_list[38][2][0]
        claims.check(number & 63 == 1, f"the facility's region {number:08x} is on map 1")
        mission.go(*mission.region_middle(number, -150.0), -150.0, 2_000_000)
        psp.run_for(3_000_000)
        mission.heal()
        claims.check(value(FACILITY) == 1, "being in it completes it")

        # Intel: of three places for a map and of three for each of two photos, the ones in this run are shown.
        all_names = [f"gn_{kind}_{c}0{i}" for kind in ("Intel", "Photo") for c in "ABC" for i in (1, 2, 3)]
        here = mission.shown(all_names)
        shown = sorted(n for n, (on, _) in here.items() if on)
        claims.check(len(shown) == 3, f"three intel nodes are shown: {shown}")
        maps = [n for n in shown if "Intel" in n]
        photos = [n for n in shown if "Photo" in n]
        mission.stand_by(here[maps[0]][1], (8, 12, 14))
        mission.turn_free_look()
        mission.pitch(-35)
        for _ in range(5):
            mission.tap(square=True)
            psp.run_for(2_500_000)
            if not mission.shown(maps)[maps[0]][0]:
                break
        claims.check(not mission.shown(maps)[maps[0]][0] and value(INTEL) == 0, "the map is taken with a tap of Square; the objective is not done yet")
        mission.heal()
        mission.turn_free_look()
        done = []
        for name in photos:
            score = mission.score()
            taken = mission.photograph(here[name][1], lambda before=score: mission.score() != before)
            gained = mission.score() - score
            print(f"      {name}: score +{gained}", flush=True)
            claims.check(taken and (gained == 5 if name != photos[-1] else gained >= 5), f"{name}: a photo adds 5 to the score, or more with the objective")
            psp.run_for(2_500_000)
            done.append(value(INTEL))
        claims.check(done == [0] * (len(done) - 1) + [1], f"the objective is done with the last of {len(photos)} photos: {done}")

        # The stash, as in the first mission.
        place = named_node(mission, zlib.crc32(b"gn_C4_A"))
        mission.heal()
        mission.stand_by(place, (14, 18, 20))
        mission.tap(square=True)
        psp.run_for(3_000_000)
        mission.go(*mission.region_middle(number, -150.0), -150.0, 1_500_000)
        psp.run_for(12_000_000)
        claims.check(value(STASH) == 1, "the stash is destroyed with the charge")

        # The villagers: the first one activates the rescue, which counts all that are there.
        free = hostages(mission)
        claims.check(activating(RESCUE) == 0 and value(LOCATE) == 0, "the rescue is not active before a villager is restrained")
        order = sorted(free, key=lambda i: sum((a - b) ** 2 for a, b in zip(mission.where(i), position(psp))))
        restrained, rescue = [], []
        for index in order + order:
            if index in restrained:
                continue
            mission.heal()
            if mission.restrain(index):
                restrained.append(index)
                psp.run_for(1_000_000)
                rescue.append(value(RESCUE))
                if len(restrained) == 1:
                    claims.check(value(LOCATE) == 1 and activating(RESCUE) == 1, "with the first restrained, locating is done and the rescue is active")
        claims.check(len(restrained) == len(free), f"{len(restrained)} of {len(free)} villagers restrained")
        claims.check(rescue == [0] * (len(rescue) - 1) + [1], f"the rescue is done with the last of them: {rescue}")
        claims.check(all(not listed[i][4] & (SECONDARY | BONUS) for i in (VILLAGE, PLANTATION, FACILITY, LOCATE, RESCUE, INTEL, STASH)) and listed[HOSTILE][4] & SECONDARY,
                     "the flags: those done are neither secondary nor bonus, the one for a hostile is secondary")
        claims.check(value(HOSTILE) == 0 and value(VENT) == 0, "two objectives are not done: a secondary one and one never made active")
        claims.check(mission.level_there(), "control, the level is still in memory")
        buttons(psp)
        psp.run_for(25_000_000)
        claims.check(not mission.level_there(), "25 s later the level is gone: the mission has ended")
        if next_state:
            psp.run_for(15_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission2.py ISO DIRECTORY STATE [STATE to save at the start of the third mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
