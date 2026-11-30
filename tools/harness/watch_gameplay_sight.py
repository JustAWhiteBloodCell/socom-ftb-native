#!/usr/bin/env python3
"""Measure what an enemy sees and how it shoots (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its extracted files, and the
start of the fifth mission that watch_gameplay_mission4.py saves. One enemy that stands still is watched; the others are killed.
"""
import collections
import math
import pathlib
import random
import statistics
import struct
import sys
import tempfile

from psp import launch
from watch_gameplay_common import Claims, position, stick
from watch_gameplay_gates import EQUAL, PARAM, ask, asleep, blocked, in_state, sees, who
from watch_gameplay_mission import Mission, command

IDLE = 5
HEALTH_AT = 0xA48  # of a character's object
SLEEPS = 650.0
HALF_ANGLE, NEAR = 62.0, 120.0
PARKED = (-1325.0, 8.0, 435.0)


def facing(mission, index):
    back = struct.unpack("<3f", mission.psp.read(mission.object_at(index) + 0xB0, 12))
    return math.atan2(-back[0], -back[2])


def place(mission, x, y, z):
    for _ in range(2):
        mission.psp.write(mission.player + 0x18, struct.pack("<3f", x, y, z))
        mission.psp.run_for(40_000)


def health(psp, mission, index):
    return struct.unpack("<f", psp.read(mission.object_at(index) + HEALTH_AT, 4))[0]


def floor_at(mission, x, z, like):
    y = mission.ground(x, z, like)
    return y if y is not None and abs(y - like) < 6 and mission.room(x, z, y) > 4 else None


def quiet(psp, mission, index, path):
    """Whether it idles and does not turn from that state, over and over, with nothing done. Some turn after a while."""
    for wait in (100_000, 700_000, 1_300_000):
        psp.load(path)
        stick(psp)
        mission.parked = PARKED
        mission.heal()
        psp.run_for(wait)
        before = facing(mission, index)
        for _ in range(8):
            psp.run_for(700_000)
            mission.heal()
            if abs(math.degrees(math.remainder(facing(mission, index) - before, 2 * math.pi))) > 1 or sees(mission, index, 0) or not in_state(mission, index, IDLE):
                return False
    return True


def settled(psp, directory, state, path, claims, keep=0):
    """A mission in which one enemy is left (and as many others as asked, the nearest), stands still and has not seen the player, who is behind it."""
    psp.load(state)
    stick(psp)
    psp.run_for(300_000)
    mission = Mission(psp, directory, "AIRPORT_SP")
    far = [(math.dist(position(psp), mission.where(i)), i) for i in range(7, max(mission.indices.values()) + 1)]
    out = [asleep(mission, i) for d, i in far if d > SLEEPS]
    claims.check(len(out) > 20 and all(out), f"all {len(out)} characters farther than {SLEEPS:.0f} from the player sleep")
    # What the others do while they are killed differs with the time, and may alarm it. So each is tried after several waits.
    last = max(mission.indices.values())
    for index, delay in ((i, d) for i in sorted(range(7, last + 1), key=lambda i: (i < 20, i)) for d in (0, 170_000, 430_000)):
        psp.load(state)
        stick(psp)
        psp.run_for(1 + delay)
        mission.parked = PARKED
        mission.heal()
        there, turn = mission.where(index), facing(mission, index) + math.pi
        spot = next(((there[0] + d * math.sin(turn + a), there[2] + d * math.cos(turn + a)) for d in (45, 60, 80) for a in (0, 0.5, -0.5)
                     if floor_at(mission, there[0] + d * math.sin(turn + a), there[2] + d * math.cos(turn + a), there[1]) is not None), None)
        if spot is None:
            continue
        near = sorted((i for i in range(7, last + 1) if i != index), key=lambda i: math.dist(mission.where(i), there))
        mission.companions = near[:keep]
        # In this order: with the nearest first the enemy was alarmed under Vulkan, and not with nothing drawn.
        for other in range(7, last + 1):
            if other != index and other not in mission.companions and math.dist(mission.where(other), there) < SLEEPS + 60:  # the others sleep
                mission.kill(other)
                psp.run_for(20_000)
        place(mission, spot[0], there[1] + 0.5, spot[1])
        psp.run_for(2_500_000)
        mission.heal()
        first, turned = facing(mission, index), []
        for _ in range(4):
            psp.run_for(600_000)
            mission.heal()
            turned.append(abs(math.degrees(math.remainder(facing(mission, index) - first, 2 * math.pi))))
        if max(turned) < 1 and math.dist(there, mission.where(index)) < 3 and not asleep(mission, index) and not sees(mission, index, 0):
            psp.save(path)
            if quiet(psp, mission, index, path):
                return mission, index
    return None, None


def sight(psp, mission, guard, path, triangles, claims):
    rng, seen = random.Random(27), []
    while len(seen) < 220:
        psp.load(path)
        stick(psp)
        there, turn = mission.where(guard), facing(mission, guard)
        away, angle = rng.uniform(12, 300), rng.uniform(-math.pi, math.pi)
        x, z = there[0] + away * math.sin(turn + angle), there[2] + away * math.cos(turn + angle)
        y = floor_at(mission, x, z, there[1])
        if y is None:
            continue
        place(mission, x, y + 0.5, z)
        mission.heal()
        noticed = False
        for _ in range(4):
            if sees(mission, guard, 0):
                noticed = True
                break
            psp.run_for(150_000)
        here, now = position(psp), mission.where(guard)
        off = abs(math.degrees(math.remainder(math.atan2(here[0] - now[0], here[2] - now[2]) - facing(mission, guard), 2 * math.pi)))
        if not noticed or off < 90:  # it turns to what it has noticed
            seen.append((math.dist(here[::2], now[::2]), off, not blocked(triangles, (now[0], now[1] + 16, now[2]), (here[0], here[1] + 14, here[2])), noticed))
    hidden = [s for s in seen if not s[2]]
    claims.check(len(hidden) > 30 and not any(s[3] for s in hidden), f"never through walls: {sum(s[3] for s in hidden)} of {len(hidden)}")
    inside = [s for s in seen if s[2] and s[0] < NEAR and s[1] < HALF_ANGLE - 14]
    behind = [s for s in seen if s[2] and s[1] > 100]
    claims.check(len(inside) > 12 and sum(s[3] for s in inside) >= 0.6 * len(inside),
                 f"within {NEAR:.0f} and {HALF_ANGLE - 14:.0f} degrees of ahead most are seen within 0.5 s: {sum(s[3] for s in inside)} of {len(inside)}")
    claims.check(len(behind) > 8 and not any(s[3] for s in behind), f"more than 100 degrees off it is not: {sum(s[3] for s in behind)} of {len(behind)}")
    print(f"      free line of sight, seen by distance: {[(d, sum(s[3] for s in seen if s[2] and s[1] < 48 and d <= s[0] < d + 20), sum(1 for s in seen if s[2] and s[1] < 48 and d <= s[0] < d + 20)) for d in range(0, 240, 20)]}")
    return [(s[0], s[1]) for s in seen if s[3]]


def shooting(psp, mission, guard, path, claims):
    rng, per_hit, first = random.Random(5), collections.Counter(), collections.defaultdict(list)
    for low, high in ((15, 45), (45, 75), (90, 130)):
        done = 0
        for _ in range(60):
            psp.load(path)
            stick(psp)
            there, turn = mission.where(guard), facing(mission, guard)
            away, angle = rng.uniform(low, high), rng.uniform(-0.7, 0.7)
            x, z = there[0] + away * math.sin(turn + angle), there[2] + away * math.cos(turn + angle)
            y = floor_at(mission, x, z, there[1])
            if y is None or done >= 5:
                continue
            place(mission, x, y + 0.5, z)
            psp.run_for(rng.randrange(30) * 16_000)
            at = mission.object_at(0) + HEALTH_AT
            psp.write(at, struct.pack("<f", 1.0))
            last, begin, hits = 1.0, psp.status()["us"], []
            while psp.status()["us"] - begin < 7_000_000:
                psp.run_for(33_000)
                now = health(psp, mission, 0)
                if now < last - 1e-4:
                    hits.append(((psp.status()["us"] - begin) / 1e6, last - now))
                last = now
                if now < 0.5:
                    psp.write(at, struct.pack("<f", 1.0))
                    last = 1.0
            done += 1
            if hits:
                first[low].append(hits[0][0])
            per_hit.update(round(h[1], 3) for h in hits)
    print(f"      first hit, seconds after it begins, by distance: {({k: [round(v, 2) for v in vs] for k, vs in first.items()})}")
    print(f"      losses of health, most common first: {per_hit.most_common(5)} (they depend on the enemy's weapon)")
    claims.check(sum(per_hit.values()) >= 10, f"it hits the player: {sum(per_hit.values())} losses of health")
    claims.check(len(first) == 3 and statistics.median(first[15]) <= statistics.median(first[90]), "the first hit comes no later when near")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        path = pathlib.Path(where) / "sight.ppst"
        mission, guard = settled(psp, directory, state, path, claims)
        if mission is None:
            print("no enemy of the wanted kind")
            return 1
        mission.parked = PARKED
        print(f"      the enemy is index {guard} at {[round(v) for v in mission.where(guard)]}")
        claims.check(abs(health(psp, mission, guard) - 1.0) < 1e-6 and ask(mission, command(PARAM, 0, 0, EQUAL << 16 | 2, 0x3F800000, *who(guard))) == 1,
                     "word A48 of a character's object is its health")
        triangles = [(p[3][0], p[3][i], p[3][i + 1]) for p in mission.world.polygons for i in range(1, len(p[3]) - 1)]
        for part in (lambda: sight(psp, mission, guard, path, triangles, claims), lambda: shooting(psp, mission, guard, path, claims)):
            part()
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_sight.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
