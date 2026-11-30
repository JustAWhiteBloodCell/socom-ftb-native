#!/usr/bin/env python3
"""Check what enemies hear and see through walls (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its extracted files, and the start of
the fifth mission. One enemy at a time, the others are dead.
"""
import collections
import math
import pathlib
import random
import sys
import tempfile

from psp import launch
from watch_gameplay_alerts import Bench, shots, still
from watch_gameplay_common import Claims, stick
from watch_gameplay_gates import asleep, blocked, sees
from watch_gameplay_mission import Mission
from watch_gameplay_sight import PARKED, facing, floor_at, place, settled

SHOT_THROUGH = (2, 3, 5, 6, 7)  # materials, docs/re/effects.md
WATCHER, DEAD_WITHIN = 11, 710.0  # an enemy with a wall of material 5 before it


def triangles_near(mission, place_, reach):
    """(shot through or not, triangle) of those near a place."""
    out = []
    for polygon in mission.world.polygons:
        if min(math.dist(corner[::2], place_[::2]) for corner in polygon[3]) < reach:
            out += [((polygon[1] >> 10 & 63) in SHOT_THROUGH, (polygon[3][0], polygon[3][i], polygon[3][i + 1])) for i in range(1, len(polygon[3]) - 1)]
    return out


def between(triangles, there, here):
    """(something solid, something that is shot through) between a head and a body, or None where that depends on the height."""
    soft, hard = [t for s, t in triangles if s], [t for s, t in triangles if not s]
    found = {tuple(blocked(group, (there[0], there[1] + a, there[2]), (here[0], here[1] + b, here[2])) for group in (hard, soft)) for a, b in ((16, 14), (16, 8), (13, 14))}
    return found.pop() if len(found) == 1 else None


def hearing(psp, directory, state, path, claims):
    mission, guard = settled(psp, directory, state, path, Claims())
    if mission is None:
        claims.check(False, "no enemy of the wanted kind")
        return
    mission.parked = PARKED
    bench, rng = Bench(psp, mission, guard, path), random.Random(12)
    bench.again()
    there, triangles = mission.where(guard), triangles_near(mission, mission.where(guard), 260)
    turns, quiet, tried = collections.defaultdict(list), 0, 0
    for _ in range(400):
        away, angle = rng.uniform(50, 150), rng.uniform(-1.3, 1.3)
        turn = facing(mission, guard) + math.pi + angle
        here = (there[0] + away * math.sin(turn), there[1], there[2] + away * math.cos(turn))
        y = floor_at(mission, here[0], here[2], there[1])
        wall = None if y is None else between(triangles, there, (here[0], y, here[2]))
        if wall is None or wall[1] or len(turns[wall[0]]) >= 12:
            continue
        if all(len(turns[w]) >= 12 for w in (True, False)):
            break
        if not bench.behind(away, angle) or bench.turned(still(bench)) > 5:
            tried += 1
            continue
        quiet += 1
        if bench.behind(away, angle):
            turns[wall[0]].append((round(away), round(bench.turned(shots(bench)))))
    print(f"      (distance, degrees) with a free line {turns[False]}, through a wall {turns[True]}; {tried} places where it turned or saw the player anyway are left out")
    heard = {wall: sum(turn > 20 for _, turn in found) for wall, found in turns.items()}
    claims.check(len(turns[False]) >= 8 and heard[False] >= 0.9 * len(turns[False]), f"shots in a free line 50 to 150 away turn it: {heard.get(False)} of {len(turns[False])}")
    claims.check(len(turns[True]) >= 8 and heard[True] >= 0.8 * len(turns[True]), f"and so do shots behind a wall: {heard.get(True)} of {len(turns[True])}")


def sight(psp, directory, state, path, claims):
    psp.load(state)
    stick(psp)
    psp.run_for(1)
    mission = Mission(psp, directory, "AIRPORT_SP")
    mission.parked = PARKED
    mission.heal()
    there, turn = mission.where(WATCHER), facing(mission, WATCHER)
    for other in range(7, max(mission.indices.values()) + 1):
        if other != WATCHER and math.dist(mission.where(other), there) < DEAD_WITHIN:
            mission.kill(other)
            psp.run_for(20_000)
    spots = [(there[0] + d * math.sin(turn + math.pi + a), there[2] + d * math.cos(turn + math.pi + a)) for d in (45, 60, 80) for a in (0, 0.5, -0.5, 0.9, -0.9)]
    x, z = next((x, z) for x, z in spots if floor_at(mission, x, z, there[1]) is not None)
    place(mission, x, floor_at(mission, x, z, there[1]) + 0.5, z)
    psp.run_for(2_500_000)
    mission.heal()
    claims.check(not asleep(mission, WATCHER) and not sees(mission, WATCHER, 0) and math.dist(there, mission.where(WATCHER)) < 4, "the watcher is awake, stands still and does not see the player behind it")
    psp.save(path)
    there, turn, rng = mission.where(WATCHER), facing(mission, WATCHER), random.Random(4)
    triangles, seen = triangles_near(mission, there, 260), collections.defaultdict(list)
    for _ in range(600):
        away, angle = rng.uniform(25, 130), rng.uniform(-math.pi, math.pi)
        x, z = there[0] + away * math.sin(turn + angle), there[2] + away * math.cos(turn + angle)
        y = floor_at(mission, x, z, there[1])
        wall = None if y is None else between(triangles, there, (x, y, z))
        where = "before" if abs(angle) < 0.75 else "behind" if abs(angle) > 1.8 else "aside"
        if wall is None or len(seen[where, wall]) >= 12:
            continue
        psp.load(path)
        stick(psp)
        mission.heal()
        place(mission, x, y + 0.5, z)
        noticed = False
        for _ in range(4):
            psp.run_for(125_000)
            noticed = noticed or bool(sees(mission, WATCHER, 0))
        seen[where, wall].append(noticed)
    counts = {k: (sum(v), len(v)) for k, v in seen.items()}
    print(f"      (where, (something solid between, something that is shot through)): (seen, places): {counts}")
    free, soft = counts.get(("before", (False, False)), (0, 0)), counts.get(("before", (False, True)), (0, 0))
    behind = [counts[k] for k in counts if k[0] == "behind"]
    claims.check(free[1] >= 8 and free[0] >= 0.8 * free[1], f"it sees the player before it in a free line within half a second: {free[0]} of {free[1]}")
    claims.check(soft[1] >= 8 and soft[0] >= 0.8 * soft[1], f"and through a wall of a material that shots go through: {soft[0]} of {soft[1]}")
    claims.check(sum(b for _, b in behind) >= 8 and not any(a for a, _ in behind), f"control, behind it: {sum(a for a, _ in behind)} of {sum(b for _, b in behind)}")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        sight(psp, directory, state, pathlib.Path(where) / "sight.ppst", claims)
        hearing(psp, directory, state, pathlib.Path(where) / "hearing.ppst", claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_walls.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
