#!/usr/bin/env python3
"""Check what the game has scripts count of people who are killed and alerted (docs/re/gameplay-script.md).

Takes an FTB2 ISO, its extracted files, and the start of the eighth mission. The variables that a script of the directory counts in are
read from the table of variables, where each has a record from its first use on.
"""
import math
import pathlib
import struct
import sys

from psp import USER_RAM, launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_mission5 import unhurt
from watch_gameplay_mission8 import FOLDER, Play
from watch_gameplay_script import memory

ENEMY_KILLED, KILLED, CIVILIAN_KILLED = 0xE8F1E554, 0xF5D05373, 0xBD0EB44E
ENEMY_ALERTED, ALERTED = 0xEDBE53B4, 0x1579EA49
NEAR = 0x4000  # of a table around a record that is there from the start
ENEMIES, HOSTAGES, GUARD = range(20, 26), (5, 6, 7), 25


class Counts:
    def __init__(self, psp, directory, state):
        self.psp, self.state = psp, state
        self.again()
        self.mission = Play(psp, directory, FOLDER).mission
        ram = memory(psp)
        found = [i for i in range(0, len(ram) - 8, 4) if struct.unpack_from("<I", ram, i)[0] == KILLED and ram[i + 5:i + 7] == b"\0\0" and ram[i + 4]]
        self.table = USER_RAM + found[0] - NEAR // 2 if len(found) == 1 else None

    def again(self):
        self.psp.load(self.state)
        stick(self.psp)
        self.psp.run_for(500_000)

    def all(self):
        data, out = self.psp.read(self.table, NEAR), {}
        for at in range(0, NEAR - 8, 4):
            name, value = struct.unpack_from("<2I", data, at)
            if name in (ENEMY_KILLED, KILLED, CIVILIAN_KILLED, ENEMY_ALERTED, ALERTED):
                out[name] = value & 0xFFFFFF
        return out

    def after(self, act, names=(ENEMY_KILLED, KILLED, CIVILIAN_KILLED, ENEMY_ALERTED, ALERTED)):
        self.again()
        before = self.all()
        act()
        self.psp.run_for(1_000_000)
        now = self.all()
        return tuple(now.get(n, 0) - before.get(n, 0) for n in names)

    def kill(self, people, gap=0):
        for i in people:
            self.mission.kill(i)
            if gap:
                self.psp.run_for(gap)

    def alert(self):
        m = self.mission
        x, y, z = m.where(GUARD)
        for k in range(8):
            px, pz = x + 11 * math.sin(k * math.pi / 4), z + 11 * math.cos(k * math.pi / 4)
            if m.room(px, pz, y, 6) >= 2:
                break
        m.go(px, pz, y, 60_000)
        for _ in range(20):
            self.psp.run_for(150_000)
            unhurt(m)


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        counts = Counts(psp, directory, state)
        if counts.table is None:
            print("the variables are not found")
            return 1
        claims.check(counts.after(lambda: None) == (0,) * 5, "control, nothing happens: nothing is counted")
        one = counts.after(lambda: counts.kill(ENEMIES[:1]))
        claims.check(one == (1, 1, 0, 0, 0), f"an enemy is killed: one enemy, one in all {one}")
        dead = counts.after(lambda: counts.kill(HOSTAGES[:1]))
        both = counts.after(lambda: counts.kill((7,)))
        claims.check(dead[0] == 0 and both[:3] in ((0, 1, 1), (0, 0, 0)), f"one who lies dead already is not counted again {dead[:3]}, one who stands for neither side as a civilian {both[:3]}")
        apart = {gap: counts.after(lambda g=gap: counts.kill(ENEMIES, g))[0] for gap in (34_000, 67_000, 134_000)}
        claims.check(all(v == len(ENEMIES) for v in apart.values()), f"killed one after the other: {apart} of {len(ENEMIES)}")
        together = counts.after(lambda: counts.kill(ENEMIES))[0]
        claims.check(together in (1, 2), f"six killed in one frame, as near as it goes, are counted as {together}")
        noticed = counts.after(counts.alert)
        claims.check(noticed[3] >= 1 and noticed[3] == noticed[4] and noticed[0] == 0, f"one who notices the player: {noticed[3:]}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_counts.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
