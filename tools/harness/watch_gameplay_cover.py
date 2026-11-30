#!/usr/bin/env python3
"""Check how an enemy that fights moves about (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its extracted files, and the start of
the fifth mission. The player, who cannot die, is put beside groups of enemies, which are watched for 16 seconds at a time.
"""
import collections
import itertools
import math
import pathlib
import random
import statistics
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, position, stick
from watch_gameplay_enemies import grid
from watch_gameplay_mission import Mission
from watch_gameplay_sight import HEALTH_AT, place
from watch_gameplay_sleep import Memory

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_ai_grid import cell  # noqa: E402

FIGHT, CHOOSE, GO, STAND = 0xB, 1, 2, 3  # a kind of task, and its states
ATTACK, HIDE, TWICE_ATTACK = 2, 4, 8  # flags of the task
OPEN, IN_THE_WAY = (1, 11, 12), (0, 8, 10)  # kinds of cells
HEAP = 0x09B00000, 0x00400000  # where characters and their tasks are
GUARDS, AWAY, WANTED = (18, 11, 22, 7, 19, 36, 35, 9), (45.0, 70.0, 95.0), 24


def task(memory, ai):
    """(flags, kind, state) of what a character is at, or None."""
    head = memory.word(ai + 0x4AC)
    node = memory.word(head)
    return None if node in (0, head) else memory.at(memory.word(node + 8) + 0x20, "<3I")


class Cells:
    def __init__(self, entry, maps):
        self.entry, self.maps = entry, maps

    def kind(self, number, at):
        table = self.maps[number][1]
        value = cell(self.entry, table[0], table[1], *at) if table and 0 <= at[1] < len(table[0]) else None
        return 10 if value is None else value >> 10 & 15

    def clear(self, number, a, b):
        steps = 20 * max(abs(a[0] - b[0]), abs(a[1] - b[1]), 1)
        line = {(math.floor(a[0] + 0.5 + (b[0] - a[0]) * t / steps), math.floor(a[1] + 0.5 + (b[1] - a[1]) * t / steps)) for t in range(steps + 1)}
        return not any(self.kind(number, at) in IN_THE_WAY for at in line)


def fights(psp, mission, state, rng, guard, away):
    psp.load(state)
    stick(psp)
    psp.run_for(20_000)
    there = mission.where(guard)
    for _ in range(30):
        angle = rng.uniform(0, 2 * math.pi)
        x, z = there[0] + away * math.sin(angle), there[2] + away * math.cos(angle)
        y = mission.ground(x, z, there[1])
        if y is not None and abs(y - there[1]) < 15 and mission.room(x, z, y) > 5:
            break
    else:
        return {}
    seen, people = collections.defaultdict(list), [mission.object_at(i) for i in range(max(mission.indices.values()) + 1)]
    for tick in range(160):
        if tick % 3 == 0:
            for who in (0, 1):
                psp.write(mission.object_at(who) + HEALTH_AT, struct.pack("<f", 1000.0))
        if tick == 0:
            place(mission, x, y + 0.5, z)
        psp.run_for(100_000)
        memory = Memory(psp, *HEAP)
        for index, at in enumerate(people):
            ai = memory.word(at + 0xD0)
            now = task(memory, ai)
            if now and now[1] == FIGHT and not memory.word(ai + 0x2D4) & 0x200:
                seen[index].append((psp.status()["us"] / 1e6, memory.at(at + 0x18, "<3f"), memory.word(at + 0xF8), now, position(psp)))
    return seen


def main(disc, directory, state):
    claims, rng = Claims(), random.Random(11)
    entry, maps = grid(directory, "AIRPORT_SP")
    cells = Cells(entry, maps)
    runs, stands, speeds, flags, people = [], [], [], collections.Counter(), set()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(50_000)
        mission = Mission(psp, directory, "AIRPORT_SP")
        for guard, away in itertools.product(GUARDS, AWAY):
            if len(runs) >= WANTED:
                break
            for index, samples in fights(psp, mission, state, rng, guard, away).items():
                people.add(index)
                flags.update(s[3][0] & 0xF for s in samples)
                groups = [(k, list(g)) for k, g in itertools.groupby(samples, key=lambda s: s[3][2])]
                for (kind, first), (after, then) in itertools.pairwise(groups):
                    if (kind, after) == (GO, STAND) and first[0][2] & 63 == then[0][2] & 63:
                        a, b = ((w >> 6 & 0x1FFF, w >> 19) for w in (first[0][2], then[0][2]))
                        number, box, target = then[0][2] & 63, maps[then[0][2] & 63][0], then[0][4]
                        goal = int((target[0] - box[0]) // 10), int((target[2] - box[2]) // 10)
                        near = [(a[0] + dx, a[1] + dz) for dx in range(-7, 8) for dz in range(-7, 8) if max(abs(dx), abs(dz)) >= 5 and cells.kind(number, (a[0] + dx, a[1] + dz)) in OPEN]
                        wall = min(max(abs(dx), abs(dz)) for dx in range(-9, 10) for dz in range(-9, 10) if cells.kind(number, (b[0] + dx, b[1] + dz)) in IN_THE_WAY or max(abs(dx), abs(dz)) == 9)
                        runs.append((max(abs(a[0] - b[0]), abs(a[1] - b[1])), cells.clear(number, b, goal), sum(cells.clear(number, at, goal) for at in near) / max(1, len(near)), wall))
                        speeds += [math.dist(p[1][::2], q[1][::2]) / (q[0] - p[0]) for p, q in itertools.pairwise(first) if math.dist(p[1][::2], q[1][::2]) > 3]
                    if kind == STAND and after in (CHOOSE, GO):
                        stands.append(then[0][0] - first[0][0])
            print(f"      beside {guard}, {away:.0f} away: {len(runs)} runs so far", flush=True)
    steps = collections.Counter(r[0] for r in runs)
    claims.check(len(runs) >= 15 and len(people) >= 5 and all(4 <= s <= 10 for s in steps) and sum(steps[s] for s in (5, 6, 7)) >= 0.9 * len(runs),
                 f"who fights runs to a cell 5 cells away or a little more, time and again: {len(runs)} runs of {len(people)} enemies, (cells, runs): {sorted(steps.items())}")
    claims.check(statistics.median(stands) < 0.9 and max(stands) < 1.6, f"and stands there for {statistics.median(stands):.2f} s (median, {min(stands):.2f} to {max(stands):.2f}, sampled every 0.1)")
    claims.check(statistics.median(speeds) > 25, f"it runs {statistics.median(speeds):.0f} a second (median)")
    chance = sum(r[2] for r in runs) / len(runs)
    print(f"      from there the line to the player is clear over the grid in {sum(r[1] for r in runs)} of {len(runs)}; for a cell at that distance {chance:.2f} at random")
    claims.check(sum(r[1] for r in runs) >= 0.97 * len(runs), "with a clear line to the player (hardly more than chance where it was tried)")
    print(f"      cells to the nearest wall from there: {sorted(r[3] for r in runs)}")
    claims.check(set(flags) == {ATTACK | TWICE_ATTACK}, f"the task's flags are always 2 and 8, never 4, the one that looks for a place beside a wall: {dict(flags)}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_cover.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
