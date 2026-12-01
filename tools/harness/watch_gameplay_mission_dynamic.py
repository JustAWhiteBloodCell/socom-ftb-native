#!/usr/bin/env python3
"""Check what docs/re/gameplay-missions.md says of dynamic missions at starts of them, and play their primary objectives to the end.

Takes an FTB2 ISO, its extracted files, and pairs of a folder with a DYNAMIC.ZDB and a state of the start of such a mission.
"""
import pathlib
import struct
import sys

from psp import HarnessError, launch
from watch_gameplay_common import Claims, stick, u32
from watch_gameplay_mission import Mission, objectives, tasks
from watch_gameplay_mission5 import Objects, beside
from watch_gameplay_mission8 import Play
from watch_gameplay_mission12 import told
from watch_gameplay_script import memory

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_missions import OBJECTIVES, STRIDES, records  # noqa: E402

KILL, CAPTURE, RESCUE, INTEL, PHOTOS, BOMBS, SABOTAGE, AREA, DEMOLISH, FOUND, SMALL, WAY_OUT = range(12)  # objectives, in every such file but two
CHOSEN, SECONDARY, BONUS = 0x100000, 1, 0x10  # bits of the word at 44, as loaded
FLAGS, HASHES = 0x44, 0x30
SIDE = 0xD8
MATE = 0x200000  # of those who can use a thing


class Dynamic(Play):
    def __init__(self, psp, directory, folder):
        self.psp, self.mission = psp, Mission(psp, directory, folder, "DYNAMIC.ZDB")
        self.listed, self.tasks = list(objectives(self.mission.data)), list(tasks(self.mission.data))
        objects = Objects(directory, folder)
        self.objects, self.sides = objects.records, objects.sides
        data, rows = self.mission.data, list(records(self.mission.data, OBJECTIVES, STRIDES[OBJECTIVES]))
        ram = memory(psp)
        # The last twelve are never chosen, so their hashes are as in the file. Where the entry is, by two of them.
        base = ram.find(data[rows[13] + HASHES:rows[13] + HASHES + 12]) - HASHES - rows[13]
        second = ram.find(data[rows[14] + HASHES:rows[14] + HASHES + 12]) - HASHES - rows[14]
        self.flags = [struct.unpack_from("<I", ram, base + at + FLAGS)[0] for at in rows] if base == second > 0 else None

        mission = self.mission

        def found(hashed):
            """A variable by the hash of its name, of whatever sort."""
            ram, out = memory(psp), []
            at = ram.find(struct.pack("<I", hashed), 0x1000000)
            while at >= 0:
                if at % 4 == 0 and ram[at + 5] == ram[at + 6] == 0 and 0 < ram[at + 7] < 0x40:
                    out.append(ram[at + 4])
                at = ram.find(struct.pack("<I", hashed), at + 1)
            return out[0] if len(out) == 1 else None

        mission.campaign_value = found

    def role(self, i):
        word = self.flags[i]
        return None if not word & CHOSEN else "secondary" if word & SECONDARY else "bonus" if word & BONUS else "primary"

    def present(self, i):
        """Tasks of an objective that are in this run, by set."""
        variables = [[t for t in one if self.task_value(t) is not None] for one in self.listed[i][5]]
        return variables

    def task_value(self, task):
        return self.mission.campaign_value(struct.unpack_from("<I", self.mission.data, self.tasks[task][0] + 0xA4)[0])

    def people(self, prefix):
        return [i for k in "ABCDE" for n in (1, 2, 3) if (i := self.index(f"{prefix}_{k}0{n}_Dyn_0")) is not None]


def fulfil(play, i):
    """Does a primary objective. Whether that was known how to."""
    mission = play.mission
    if i == KILL:
        mission.kill(play.people("gr_VIP")[0])
    elif i == CAPTURE:
        mission.restrain(play.people("gr_VIP")[0])
    elif i == RESCUE:
        for index in sorted(play.people("gr_Host")):
            mission.restrain(index)
            play.wait(4)
    elif i in (BOMBS, SABOTAGE):
        for task in (t for one in play.present(i) for t in one):
            if play.variable(task) == 1:
                continue
            if play.sides[play.node(task)] & MATE:
                told(play, task, (12, 16, 20), 14, False)
            elif beside(mission, play.node(task), (12, 16, 20, 26), 8, most=24, low=-14):
                mission.tap(square=True)
                play.wait(8, lambda: play.variable(task) == 1)
    elif i == DEMOLISH:
        for task in (t for one in play.present(i) for t in one):
            play.blow_up(task, play.tasks[0][2][0])
    else:
        return False
    return True


def main(disc, directory, pairs):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for folder, state in pairs:
            psp.load(state)
            stick(psp)
            psp.run_for(1_000_000)
            play = Dynamic(psp, directory, folder)
            mission = play.mission
            print(f"  {folder}, {state.name}")
            if play.flags is None:
                claims.check(False, "the loaded entry is found")
                continue
            chosen = {i: play.role(i) for i in range(len(play.listed)) if play.role(i)}
            primary = [i for i, role in chosen.items() if role == "primary" and i not in (FOUND, WAY_OUT)]
            print(f"      chosen: {', '.join(f'{i} {role}' for i, role in chosen.items())}")
            claims.check(max(chosen) <= WAY_OUT and {FOUND, WAY_OUT} <= set(chosen) and 1 <= len(primary) <= 2, f"of the first twelve objectives {len(primary)} are primary, besides the two that every one has; none of the others is chosen")
            claims.check(all((play.can(i), play.active(i)) == (1, int(role != "bonus")) for i, role in chosen.items() if i not in (FOUND, WAY_OUT)) and (play.can(WAY_OUT), play.active(WAY_OUT)) == (0, 0),
                         "what is chosen can be done, and is active but for a bonus; the way out is neither")
            claims.check(all(len(one) <= 2 for i in chosen if i in (KILL, CAPTURE, RESCUE, PHOTOS, BOMBS, SABOTAGE) for one in play.present(i)), "of each of their sets at most two are in the run")
            alone = [i for i in (KILL, CAPTURE) if i in chosen]
            claims.check(len(alone) <= 1 and all(sum(len(one) for one in play.present(i)) == 1 for i in alone), "there is one to kill or to capture at most")
            for index in range(2, max(mission.indices.values()) + 1):
                if u32(psp, mission.object_at(index) + SIDE) >> 28 == 4 and index not in play.people("gr_VIP"):
                    mission.kill(index)
                    psp.run_for(20_000)
            psp.run_for(1_000_000)
            try:
                for n, i in enumerate(primary):
                    claims.check(play.value(i) == 0 and play.active(WAY_OUT) == 0, f"objective {i} is not done, and the way out is shut")
                    if not fulfil(play, i):
                        print(f"      objective {i}: nothing here does it")
                        break
                    claims.check(play.wait(10, lambda: play.value(i) == 1), f"objective {i} is done")
                else:
                    claims.check(play.wait(20, lambda: play.active(WAY_OUT) == 1 and play.can(WAY_OUT) == 1), "with the last of them the way out opens")
                    others = {i: play.value(i) for i, role in chosen.items() if role == "secondary"}
                    # With everyone dead the area is secured too.
                    claims.check(others and all(value == 0 for i, value in others.items() if i != AREA), f"the secondary ones are not needed: {others}")
                    out = any(play.enter(number, lambda: play.value(WAY_OUT) == 1, 10) for number in play.tasks[0][2])
                    claims.check(out, "being in one of its regions does it")
                    claims.check(play.ended(90), "then the level leaves memory")
            except HarnessError as error:
                claims.check(False, f"the mission goes on: {error}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) < 5 or len(sys.argv) % 2 != 1:
        sys.exit("usage: watch_gameplay_mission_dynamic.py ISO DIRECTORY FOLDER STATE [FOLDER STATE...]")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), [(f, pathlib.Path(s).resolve()) for f, s in zip(sys.argv[3::2], sys.argv[4::2])]))
