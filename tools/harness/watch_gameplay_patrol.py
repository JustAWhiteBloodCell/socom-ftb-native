#!/usr/bin/env python3
"""Check which route a guard walks and how (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its extracted files, and the starts of
the second, third and fifth mission.
"""
import collections
import itertools
import math
import pathlib
import statistics
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, stick, u32
from watch_gameplay_enemies import grid
from watch_gameplay_gates import asleep
from watch_gameplay_mission import Mission, command, entries
from watch_gameplay_operands import bits
from watch_gameplay_paths import AT, GOTO, routine
from watch_gameplay_sight import HEALTH_AT, PARKED, place
from watch_gameplay_sleep import Memory

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_ai_routes import ROUTE, routes  # noqa: E402

PATROL, BY_ORDER = 5, 7  # kinds of task
CLOSED = (0, 10, 11, 13, 14)  # kinds of cell that a straight way may not touch
ON_ROUTE, BACKWARDS = 2, 0x4000
PLACES = ((-338.0, 401.0), (-32.0, 380.0), (444.0, -247.0))  # where guards of the fifth mission are awake and do not see the player


def tasks(memory, ai):
    """(kind, sub-kind and flags, index, route, the memory of the task) of what a character is at, the innermost first."""
    head, out = memory.word(ai + 0x4AC), []
    node = memory.word(head)
    while node not in (0, head) and len(out) < 10:
        task = memory.word(node + 8)
        out.append((memory.word(task + 0x24), memory.word(task + 0x20), memory.at(task + 0x5C, "<i")[0], memory.word(task + 0x60), task))
        node = memory.word(node)
    return out


class Routes:
    """The routes of a mission, and the grid as it is now: doors change it."""

    def __init__(self, psp, directory, folder):
        self.memory = Memory(psp)
        name = folder + "/SP.ZDB"
        path = next(p for p in sorted(directory.rglob("*")) if str(p).upper().replace("\\", "/").endswith(name))
        entry = next(e for _, e in entries(path.read_bytes(), b"AIMm"))
        boxes = [m[0] for m in grid(directory, folder)[1]]
        self.boxes, self.routes, self.names, self.at = boxes, {}, {}, {}
        self.loaded = memory_maps(self.memory)
        for number, k, name_, points in routes(entry):
            box = boxes[number]
            self.routes[number, k] = [((int(x), int(z)), (box[0] + 10 * x, box[2] + 10 * z)) for x, z in points]
            self.names[name_] = number, k
            begin = self.memory.word(self.memory.word(self.loaded[number] + 0x128) + 0x84)
            self.at[begin + ROUTE * k] = number, k

    def closed(self, number, at):
        memory, level = self.memory, self.loaded[number]
        if not 0 <= at[1] < memory.word(level + 0x1C):
            return True
        first, last, index = memory.at(memory.word(level + 0x150) + 12 * at[1], "<HHI")
        if not first <= at[0] < last:
            return True
        cells = memory.word(memory.word(memory.word(level + 0x110)) + 0x64)
        return memory.word(cells + 4 * (index + at[0] - first)) >> 10 & 15 in CLOSED

    def straight(self, number, a, b):
        steps = 40 * max(abs(a[0] - b[0]), abs(a[1] - b[1]), 1)
        return not any(self.closed(number, at) for at in {(math.floor(a[0] + 0.5 + (b[0] - a[0]) * t / steps), math.floor(a[1] + 0.5 + (b[1] - a[1]) * t / steps)) for t in range(steps + 1)})

    def nearest(self, place_, where, free=True):
        """The route of the nearest point that one can walk straight to."""
        number, at = where & 63, (where >> 6 & 0x1FFF, where >> 19)
        found = [(math.dist(place_[::2], p), key) for key, points in self.routes.items() if key[0] == number for _, p in points]
        points = {key: points for key, points in self.routes.items()}
        for distance, key in sorted(found):
            near = [c for c, p in points[key] if abs(math.dist(place_[::2], p) - distance) < 1e-6]
            if not free or any(self.straight(number, at, c) for c in near):
                return key
        return None


def memory_maps(memory):
    table = memory.word(memory.word(0x08D605F0) + 0x28)
    return [level for level in (memory.word(table + 32 * k) for k in range(8)) if level]


def unharmed(mission):
    """Health of the player and the teammate, in memory: a script's frame is slow to wait for."""
    for index in (0, 1):
        mission.psp.write(mission.object_at(index) + HEALTH_AT, struct.pack("<f", 1.0))


def which(psp, directory, folder, mission, claims, results):
    found = Routes(psp, directory, folder)
    memory = found.memory
    for index in range(2, max(mission.indices.values()) + 1):
        at = mission.object_at(index)
        ai = memory.word(at + 0xD0)
        mode, *names = memory.at(ai + 0x118, "<4I")
        for kind, _, step, route, _ in tasks(memory, ai)[-1:]:
            if kind != PATROL:
                results["others"][mode & 3] += 1
                continue
            place_, where, real = memory.at(at + 0x18, "<3f"), memory.word(at + 0xF8), found.at.get(route)
            named = [found.names[n] for n in names if n in found.names]
            if named:
                results["named"].append(real in named)
            else:
                results["nearest"].append(real == found.nearest(place_, where))
                results["nearest, walls or not"].append(real == found.nearest(place_, where, False))
                results["without"] += real is None
            results["modes"][mode & 3] += 1


def walking(psp, directory, state, claims):
    steps, waits, speeds, ends, turned, arrived, on_route = collections.Counter(), [], [], [], 0, [], 0
    for x, z in PLACES:
        psp.load(state)
        stick(psp)
        psp.run_for(50_000)
        mission = Mission(psp, directory, "AIRPORT_SP")
        mission.parked = PARKED
        unharmed(mission)
        place(mission, x, (mission.ground(x, z, 0.5) or 0) + 0.5, z)
        psp.run_for(1_200_000)
        found = Routes(psp, directory, "AIRPORT_SP")
        mine = {}
        for index in range(7, max(mission.indices.values()) + 1):
            task = tasks(found.memory, u32(psp, mission.object_at(index) + 0xD0))
            if len(task) == 1 and task[0][0] == PATROL and task[0][3] in found.at and not asleep(mission, index):
                mine[index] = found.at[task[0][3]], task[0][4]
        seen = {i: [] for i in mine}
        begin = psp.status()["us"]
        for tick in range(260):
            psp.run_for(250_000)
            if tick % 12 == 0:
                unharmed(mission)
            for i, (_, task) in mine.items():
                data = psp.read(task + 0x20, 0x44)
                flags, kind, state_ = struct.unpack_from("<3I", data)
                step, route = struct.unpack_from("<iI", data, 0x3C)
                seen[i].append(((psp.status()["us"] - begin) / 1e6, mission.where(i), flags, kind, state_, step, found.at.get(route)))
        for i, samples in seen.items():
            # Sub-kind 2. One that has noticed something gets sub-kind 1, and goes elsewhere.
            samples = list(itertools.takewhile(lambda s: s[3] == PATROL and s[2] & 0xFF == ON_ROUTE, samples))
            on_route += len(samples) > 100
            number, points = mine[i][0], found.routes[mine[i][0]]
            for a, b in itertools.pairwise(samples):
                if a[4] == 1 and b[4] == 1:
                    speeds.append(math.dist(a[1][::2], b[1][::2]) / (b[0] - a[0]))
                if a[5] != b[5] and a[5] >= 0 and b[5] >= 0:
                    steps[abs(b[5] - a[5])] += 1
                    back = bool(b[2] & BACKWARDS)
                    ends.append((b[5] - a[5] == (-1 if back else 1), a[5], len(points)))
                    arrived.append(math.dist(b[1][::2], points[a[5]][1]))
                if bool(a[2] & BACKWARDS) != bool(b[2] & BACKWARDS):
                    turned += 1
                    steps["turned at an end"] += a[5] in (0, len(points) - 1)
            for resting, run in itertools.groupby(samples, key=lambda s: s[4] in (2, 3)):
                run = list(run)
                if resting and run[0] is not samples[0] and run[-1] is not samples[-1]:
                    waits.append(run[-1][0] - run[0][0] + 0.25)
        print(f"      {len(mine)} guards on routes are awake at {x:.0f}, {z:.0f}", flush=True)
    claims.check(steps[1] >= 12 and not any(steps[k] for k in steps if isinstance(k, int) and k > 1), f"they go from point to point in order, one at a time: {steps[1]} times, none otherwise")
    claims.check(all(e[0] for e in ends), f"up or down by bit 4000 of the task's flags: {sum(e[0] for e in ends)} of {len(ends)}")
    claims.check(turned >= 3 and steps["turned at an end"] == turned, f"the bit changes at the ends only, so to and fro: {steps['turned at an end']} of {turned}")
    claims.check(sum(a < 13 for a in arrived) >= 0.9 * len(arrived), f"each time within 13 of the point: {sum(a < 13 for a in arrived)} of {len(arrived)}")
    claims.check(len(waits) >= 20 and 1.7 < min(waits) and max(waits) < 3.6, f"they stand for {min(waits):.1f} to {max(waits):.1f} s at a point, {len(waits)} times (samples of 0.25 s), of {on_route} guards")
    claims.check(abs(statistics.median(speeds) - 9.7) < 0.5, f"and walk {statistics.median(speeds):.1f} a second")


def ordered(psp, directory, state, claims):
    """GOTO with flag 20000: a guard is given a route of another."""
    psp.load(state)
    stick(psp)
    psp.run_for(50_000)
    mission = Mission(psp, directory, "AIRPORT_SP")
    mission.parked = PARKED
    unharmed(mission)
    place(mission, -338.0, 0.5, 401.0)
    psp.run_for(1_200_000)
    found = Routes(psp, directory, "AIRPORT_SP")
    guards = [i for i in range(7, max(mission.indices.values()) + 1) if not asleep(mission, i) and [t[0] for t in tasks(found.memory, u32(psp, mission.object_at(i) + 0xD0))] == [PATROL]]
    good, reached = 0, 0
    path = state.with_name("patrol.ppst")
    psp.save(path)
    try:
        for guard in guards[:5]:
            for number in (6, 8, 3):
                psp.load(path)
                stick(psp)
                psp.run_for(20_000)
                psp.write(AT, command(GOTO, 0, 0, 2, guard, bits(0.5), number << 24 | 0x20001, 0) + b"\0" * 64)
                routine(mission, 2)
                memory = Memory(psp)
                kind, _, _, _, task = tasks(memory, u32(psp, mission.object_at(guard) + 0xD0))[0]
                good += kind == BY_ORDER and found.at.get(memory.word(task + 0x74)) == (0, number) and abs(memory.at(task + 0x64, "<f")[0] - 0.5) < 1e-6
                first = found.routes[0, number][0][1]
                close, fast = math.inf, 0
                last = mission.where(guard)
                for tick in range(60):
                    psp.run_for(250_000)
                    now = mission.where(guard)
                    fast = max(fast, math.dist(now[::2], last[::2]) / 0.25)
                    last = now
                    close = min(close, math.dist(now[::2], first))
                    if tick % 12 == 0:
                        unharmed(mission)
                print(f"      guard {guard}, route {number}: within {close:.0f} of its first point in 15 s from {math.dist(mission.where(guard)[::2], first):.0f}, {fast:.0f} a second at most")
                reached += close < 12
    finally:
        path.unlink(missing_ok=True)
    claims.check(len(guards) >= 3 and good == 3 * len(guards[:5]), f"GOTO with flag 20000 gives the route of that number at that speed: {good} of {3 * len(guards[:5])}")
    claims.check(reached >= 3, f"and they go to its first point: {reached} did in 15 s")


def main(disc, directory, states):
    claims = Claims()
    results = {"named": [], "nearest": [], "nearest, walls or not": [], "without": 0, "modes": collections.Counter(), "others": collections.Counter()}
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for folder, state in zip(("POPPY_FIELD_SP", "HEROIN_COMPLEX_SP", "AIRPORT_SP"), states):
            psp.load(state)
            stick(psp)
            psp.run_for(50_000)
            which(psp, directory, folder, Mission(psp, directory, folder), claims, results)
        print(f"      low two bits of the mode: of those with a patrol task {dict(results['modes'])}, of those with another {dict(results['others'])}")
        claims.check(set(results["modes"]) == {1}, f"whoever has a patrol task has mode 1: {results['modes'][1]}")
        claims.check(len(results["named"]) >= 4 and all(results["named"]), f"a group that names routes has one of them: {sum(results['named'])} of {len(results['named'])}")
        claims.check(len(results["nearest"]) > 30 and sum(results["nearest"]) == len(results["nearest"]),
                     f"else the route of the nearest point with a straight way there, or none: {sum(results['nearest'])} of {len(results['nearest'])}, {results['without']} have none")
        claims.check(sum(results["nearest, walls or not"]) < 0.6 * len(results["nearest"]), f"control, whatever is between: {sum(results['nearest, walls or not'])}")
        walking(psp, directory, states[2], claims)
        ordered(psp, directory, states[2], claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit("usage: watch_gameplay_patrol.py ISO DIRECTORY SECOND THIRD FIFTH")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), [pathlib.Path(a) for a in sys.argv[3:]]))
