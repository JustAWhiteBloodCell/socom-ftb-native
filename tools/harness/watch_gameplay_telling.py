#!/usr/bin/env python3
"""Check whether an enemy that notices the player tells another (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its extracted files,
and the start of the fifth mission. One enemy stands still behind walls from the player; another is put where it sees the player, or where
it looks away (the control).
"""
import math
import pathlib
import statistics
import struct
import sys
import tempfile

from psp import launch
from watch_gameplay_common import Claims, position, stick
from watch_gameplay_gates import asleep, blocked, in_state, sees
from watch_gameplay_sight import HEALTH_AT, IDLE, PARKED, facing, floor_at, health, place, settled

AWAY = 40.0  # from the player to the one that is put


def turn(a, b):
    return abs(math.degrees(math.remainder(a - b, 2 * math.pi)))


def bearing(a, b):
    return math.atan2(b[0] - a[0], b[2] - a[2])


def places(psp, mission, guard, path, triangles):
    """Where the player is behind walls from the enemy, awake and idle, and not seen by either."""
    there = mission.where(guard)
    for away in (110, 150, 190, 240, 300):
        for k in range(16):
            x, z = there[0] + away * math.sin(k * math.pi / 8), there[2] + away * math.cos(k * math.pi / 8)
            y = floor_at(mission, x, z, there[1])
            if y is None or not blocked(triangles, (x, y + 16, z), (there[0], there[1] + 12, there[2])):
                continue
            psp.load(path)
            stick(psp)
            psp.run_for(50_000)
            place(mission, x, y + 0.5, z)
            psp.run_for(700_000)
            if not sees(mission, guard, 0) and not sees(mission, mission.companions[0], 0) and not asleep(mission, guard) and in_state(mission, guard, IDLE):
                yield x, y, z


def trial(psp, mission, guard, path, spot, sees_player):
    """(whether the other sees the player, how far the enemy turned in 0.6 s and 3 s, how far it is off the bearing to the other,
    how far it walked, whether the other is behind walls, distance to the other), or None where there is no floor."""
    other = mission.companions[0]
    psp.load(path)
    stick(psp)
    psp.run_for(50_000)
    place(mission, spot[0], spot[1] + 0.5, spot[2])
    psp.run_for(700_000)
    look = facing(mission, other)
    x, z = (spot[i] - (1 if sees_player else -1) * AWAY * f(look) for i, f in ((0, math.sin), (2, math.cos)))
    y = floor_at(mission, x, z, spot[1])
    if y is None:
        return None
    for _ in range(3):
        psp.write(mission.object_at(other) + 0x18, struct.pack("<3f", x, y + 0.5, z))
        psp.run_for(34_000)
    noticed = sees(mission, other, 0)
    there, before, loss = mission.where(guard), facing(mission, guard), health(psp, mission, 0)
    psp.run_for(600_000)
    early, late_loss = turn(facing(mission, guard), before), loss - health(psp, mission, 0)
    psp.write(mission.object_at(0) + HEALTH_AT, struct.pack("<f", 1.0))
    psp.run_for(2_400_000)
    placed = mission.where(other)
    return (noticed, early, turn(facing(mission, guard), before), turn(facing(mission, guard), bearing(there, placed)), math.dist(there, mission.where(guard)),
            turn(before, bearing(there, placed)), math.dist(there, placed), late_loss, in_state(mission, guard, IDLE))


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        path = pathlib.Path(where) / "telling.ppst"
        mission, guard = settled(psp, directory, state, path, Claims(), keep=1)
        if mission is None:
            print("no enemy of the wanted kind")
            return 1
        mission.parked = PARKED
        triangles = [(p[3][0], p[3][i], p[3][i + 1]) for p in mission.world.polygons for i in range(1, len(p[3]) - 1)]
        seen, unseen = [], []
        for spot in places(psp, mission, guard, path, triangles):
            for sees_player, out in ((True, seen), (False, unseen)):
                found = trial(psp, mission, guard, path, spot, sees_player)
                if found is not None and found[0] == sees_player:
                    out.append(found)
            if len(seen) >= 16:
                break
        told = [s for s in seen if s[5] > 25]  # it did not face the other already
        print(f"      the other notices: {len(seen)} runs, in {len(told)} the enemy did not face it before; control: {len(unseen)} runs")
        turned = [s for s in told if s[2] > 10]
        claims.check(len(told) >= 6 and len(turned) >= 0.9 * len(told), f"when another notices the player, it turns in {len(turned)} of {len(told)}, through walls")
        claims.check(len(unseen) >= 6 and all(u[2] < 5 for u in unseen), f"control, the other is put and does not notice: {[round(u[2]) for u in unseen]}")
        claims.check(turned and statistics.median(s[3] for s in turned) < 20, f"it faces the other's place, off by {statistics.median(s[3] for s in turned):.0f} degrees (median)")
        claims.check(turned and sum(s[1] > 10 for s in turned) >= 0.8 * len(turned), f"within 0.6 s in {sum(s[1] > 10 for s in turned)} of {len(turned)}")
        claims.check(turned and all(s[7] < 1e-4 for s in turned), "before the player has been hit")
        claims.check(turned and all(s[4] < 3 for s in turned) and all(s[8] for s in turned), f"it stays where it is and is still idle: {max(s[4] for s in turned):.1f} units")
        far = max(s[6] for s in turned) if turned else 0
        claims.check(far > 150, f"up to {far:.0f} away")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_telling.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
