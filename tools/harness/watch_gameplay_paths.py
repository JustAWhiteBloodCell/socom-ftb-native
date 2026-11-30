#!/usr/bin/env python3
"""Check how an enemy finds its way, by the GOTO order, on the grid of docs/re/gameplay-ai.md. Takes an FTB2 ISO, its
extracted files, and the start of the fifth mission. The routines of GOTO (start, each frame) are run on operands made here, the
way the game does: the start answers whether there is a path.
"""
import heapq
import math
import pathlib
import random
import statistics
import struct
import sys
import tempfile

from psp import launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_enemies import grid
from watch_gameplay_gates import asleep, in_state, sees
from watch_gameplay_mission import SAVED, SCRATCH, command
from watch_gameplay_operands import HANDLER, TABLE, bits
from watch_gameplay_sight import PARKED, facing, floor_at, place, settled
from check_ai_grid import BLOCKED, cell  # noqa: E402  (the path is set by the imports above)

GOTO, IDLE, ALERT = 0x84, 5, 0x18
AT = SCRATCH + 0x100  # the command, which keeps its state between frames
CLEARANCE = 27  # the bits above


def passable(value):
    return value is not None and value & 0xFF != BLOCKED and value >> CLEARANCE >= 1


def not_blocked(value):
    return value is not None and value & 0xFF != BLOCKED


class Paths:
    def __init__(self, entry, box, table, width, depth):
        self.entry, self.box, self.table, self.width, self.depth = entry, box, table, width, depth

    def value(self, x, z):
        return cell(self.entry, self.table[0], self.table[1], x, z) if 0 <= x < self.width and 0 <= z < self.depth else None

    def cell_of(self, place_):
        return int((place_[0] - self.box[0]) / 10), int((place_[2] - self.box[2]) / 10)

    def middle(self, at):
        return self.box[0] + 10 * at[0] + 5, self.box[2] + 10 * at[1] + 5

    def component(self, start, allowed):
        seen, left = {start}, [start]
        while left:
            x, z = left.pop()
            for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                at = x + dx, z + dz
                if at not in seen and allowed(self.value(*at)):
                    seen.add(at)
                    left.append(at)
        return seen

    def shortest(self, start, goal, allowed):
        """Length over the eight neighbours, without cutting corners, or None."""
        best, queue = {start: 0.0}, [(0.0, start)]
        while queue:
            length, at = heapq.heappop(queue)
            if at == goal:
                return length * 10
            if length > best[at]:
                continue
            for dx in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    to = at[0] + dx, at[1] + dz
                    if (dx or dz) and allowed(self.value(*to)) and not (dx and dz and not (allowed(self.value(at[0] + dx, at[1])) and allowed(self.value(at[0], at[1] + dz)))):
                        far = length + math.hypot(dx, dz)
                        if far < best.get(to, math.inf):
                            best[to] = far
                            heapq.heappush(queue, (far, to))
        return None


def routine(mission, which):
    """Runs one of GOTO's routines on the command at AT, in a script's frame: 2 the start, 3 each frame."""
    psp = mission.psp
    address = struct.unpack("<5I", psp.read(TABLE + HANDLER * GOTO, HANDLER))[which]
    psp.run_to(mission.waiter)
    saved = {r: psp.register(r) for r in SAVED}
    psp.set_register("a0", AT)
    psp.set_register("pc", address)
    psp.run_to(saved["ra"])
    answer = psp.register("v0")
    for register, value in saved.items():
        psp.set_register(register, value)
    psp.set_register("pc", mission.waiter)
    return answer


def begin_goto(mission, index, goal):
    mission.psp.write(AT, command(GOTO, 0, 0, 2, index, bits(1.0), 5, goal[0] << 13 | goal[1]) + b"\0" * 64)
    return routine(mission, 2)


def hidden(psp, mission, guard, path, out):
    """Puts the player where the guard is awake and does not see it, and saves that."""
    there, turned = mission.where(guard), facing(mission, guard)
    for away in (120, 160, 200, 240, 90):
        for k in range(16):
            x, z = there[0] + away * math.sin(k * math.pi / 8), there[2] + away * math.cos(k * math.pi / 8)
            y = floor_at(mission, x, z, there[1])
            if y is None:
                continue
            psp.load(path)
            stick(psp)
            psp.run_for(50_000)
            place(mission, x, y + 0.5, z)
            psp.run_for(1_500_000)
            if not asleep(mission, guard) and not sees(mission, guard, 0) and in_state(mission, guard, IDLE) \
                    and abs(math.degrees(math.remainder(facing(mission, guard) - turned, 2 * math.pi))) < 3:
                mission.heal()
                psp.save(out)
                print(f"      the player is {away} away")
                return True
    return False


def existing(psp, mission, guard, state, paths, claims):
    """Whether a path is said to exist, against where clearances say one can go."""
    start = paths.cell_of(mission.where(guard))
    rng, seen = random.Random(6), []
    by_clearance, by_free = paths.component(start, passable), paths.component(start, not_blocked)
    while len(seen) < 400:
        reach = rng.choice((6, 12, 25, 60))
        goal = start[0] + rng.randint(-reach, reach), start[1] + rng.randint(-reach, reach)
        if not not_blocked(paths.value(*goal)):
            continue
        psp.load(state)
        stick(psp)
        psp.run_for(30_000)
        seen.append((goal, begin_goto(mission, guard, goal) != 0))
    good = sum((g in by_clearance) == found for g, found in seen)
    plain = sum((g in by_free) == found for g, found in seen)
    claims.check(good >= 0.82 * len(seen) and good > plain + 0.08 * len(seen),
                 f"whether there is a path: cells with a clearance, {good} of {len(seen)}; control, all that are not blocked, {plain}")


def lengths(psp, mission, guard, state, paths, claims):
    """At each moment, what was walked and the shortest way that is left add up to the shortest way, if it goes the shortest.
    So a run that something interrupts counts as well: the bodies of the others alarm the enemy, and it sleeps far from the player."""
    start = paths.cell_of(mission.where(guard))
    rng, found = random.Random(16), []
    for _ in range(400):
        if len(found) >= 12:
            break
        goal = start[0] + rng.randint(-32, 32), start[1] + rng.randint(-32, 32)
        value = paths.value(*goal)
        if not passable(value) or value >> CLEARANCE < 2:
            continue
        psp.load(state)
        stick(psp)
        psp.run_for(50_000)
        if not begin_goto(mission, guard, goal):
            continue
        track = [mission.where(guard)]
        for step in range(420):
            over = routine(mission, 3)
            psp.run_for(33_000)
            track.append(mission.where(guard))
            if over or step % 12 == 11 and (sees(mission, guard, 0) or asleep(mission, guard) or in_state(mission, guard, ALERT)):
                break
        walked = sum(math.dist(a[::2], b[::2]) for a, b in zip(track, track[1:]))
        here = paths.cell_of(track[-1])
        whole = [paths.shortest(start, goal, allowed) for allowed in (passable, not_blocked)]
        rest = [paths.shortest(here, goal, allowed) for allowed in (passable, not_blocked)]
        if walked > 120 and None not in whole + rest and whole[0] > 150:
            found.append((goal, round(walked), [round(walked + r) for r in rest], [round(w) for w in whole]))
    print(f"      (goal, walked, walked and left, shortest; each on clearances, on cells not blocked): {found}")
    off = [abs(total[0] - whole[0]) / whole[0] for _, _, total, whole in found]
    other = [abs(total[1] - whole[1]) / whole[1] for _, _, total, whole in found]
    claims.check(len(found) >= 8 and statistics.median(off) < 0.05, f"it goes the shortest way over cells with a clearance: off by {statistics.median(off) * 100:.1f} percent (median of {len(found)})")
    claims.check(statistics.median(other) > 2 * statistics.median(off), f"control, over all cells not blocked: off by {statistics.median(other) * 100:.1f} percent")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        first, out = pathlib.Path(where) / "paths.ppst", pathlib.Path(where) / "hidden.ppst"
        mission, guard = settled(psp, directory, state, first, Claims())
        if mission is None or not hidden(psp, mission, guard, first, out):
            print("no enemy of the wanted kind, or no hidden place")
            return 1
        mission.parked = PARKED
        entry, all_maps = grid(directory, "AIRPORT_SP")
        box, table = all_maps[0]
        paths = Paths(entry, box, table, round((box[3] - box[0]) / 10), round((box[5] - box[2]) / 10))
        existing(psp, mission, guard, out, paths, claims)
        psp.load(out)
        stick(psp)
        psp.run_for(50_000)
        lengths(psp, mission, guard, out, paths, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_paths.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
