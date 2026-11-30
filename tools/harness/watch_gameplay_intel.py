#!/usr/bin/env python3
"""Measure from where intel is offered and when a photo counts (docs/re/gameplay-missions.md).

Takes an FTB2 ISO, its extracted files, and the start of the second mission that watch_gameplay_mission.py saves. Which places are
in use differs from start to start, so it takes what is shown.
"""
import math
import pathlib
import random
import sys
import tempfile

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, buttons, position, stick, u32
from watch_gameplay_mission import Mission
from watch_gameplay_mission2 import ASLEEP, DEAD, LEADER, hostile_groups
from watch_gameplay_ranges import ACTION, SHOWN, Bench
from check_gameplay_missions import tasks  # noqa: E402  (the path is set by the imports above)

OBTAIN = 0x1000
LIGHT = 0x08D3EB58  # 1 while the light of the binoculars is green
AHEAD, ASIDE, SIDE = 28.0, 3.0, 6.5  # of the crosshair's line, which is to the right


class Facility(Bench):
    def __init__(self, psp, directory, state, path):
        self.psp, self.path = psp, path
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        self.mission = mission = Mission(psp, directory, "POPPY_FIELD_SP")
        for task in (0, 1, 2):
            for index in mission.members(task):
                mission.kill(index)
                psp.run_for(200_000)
            psp.run_for(2_000_000)
        for index in hostile_groups(mission):
            if u32(psp, mission.object_at(index) + 0x368) & 31 != DEAD:
                mission.kill(index)
                psp.run_for(80_000)
        mission.set_param(LEADER, ASLEEP, 1)
        mission.heal()
        number = list(tasks(mission.data))[38][2][0]
        mission.go(*mission.region_middle(number, -150.0), -150.0, 1_500_000)
        psp.run_for(3_000_000)
        mission.heal()
        psp.save(path)


def maps(bench, claims):
    names = [f"gn_Intel_{c}0{i}" for c in "ABC" for i in (1, 2, 3)]
    places = [p for on, p in bench.mission.shown(names).values() if on]
    claims.check(bool(places), f"{len(places)} maps are shown")
    rng, seen, weapons = random.Random(8), [], 0
    for place in places:
        x, y, z = place
        for _ in range(400):
            if len(seen) >= 130:
                break
            away, angle = rng.uniform(6, 40), rng.uniform(0, 2 * math.pi)
            px, pz = x + away * math.sin(angle), z + away * math.cos(angle)
            floor = bench.mission.ground(px, pz, y - 9)
            if floor is None or abs(floor - (y - 9)) > 8:
                continue
            bench.again()
            if not bench.stand((x, floor, z), away, angle, math.radians(rng.uniform(-60, 60))):
                continue
            here, turn = position(bench.psp), collision.yaw(bench.psp)
            dx, dz = x - here[0], z - here[2]
            shown = u32(bench.psp, SHOWN), u32(bench.psp, ACTION)
            if shown[0] and shown[1] != OBTAIN:
                weapons += 1  # a weapon on the floor comes first
                continue
            seen.append((dx * math.sin(turn) + dz * math.cos(turn), dz * math.sin(turn) - dx * math.cos(turn), bool(shown[0])))
    inside = [s for s in seen if 6 < s[0] < AHEAD - 2 and abs(s[1] - ASIDE) < SIDE - 1.5]
    outside = [s for s in seen if s[0] > AHEAD + 4 or s[0] < 0 or abs(s[1] - ASIDE) > SIDE + 5]
    claims.check(len(inside) >= 10 and sum(s[2] for s in inside) >= 0.95 * len(inside), f"on the line of the crosshair and within {AHEAD} ahead it is offered: {sum(s[2] for s in inside)} of {len(inside)}")
    claims.check(len(outside) >= 20 and sum(s[2] for s in outside) <= 0.05 * len(outside), f"farther or to the side it is not: {sum(s[2] for s in outside)} of {len(outside)}")
    plain = sum((math.hypot(a, b) < AHEAD) == s for a, b, s in seen)
    fits = sum((0 < a < AHEAD and abs(b - ASIDE) < SIDE) == s for a, b, s in seen)
    claims.check(fits >= 0.9 * len(seen) and plain < fits, f"{fits} of {len(seen)} agree with the line; control, only its distance: {plain} ({weapons} others had a weapon in the way)")


def binoculars(bench, place, angle, away, turn):
    """Looks at a place through the binoculars from one side. False where there is no room."""
    mission, psp = bench.mission, bench.psp
    x, y, z = place
    px, pz = x + away * math.sin(angle), z + away * math.cos(angle)
    floor = mission.ground(px, pz, y - 18)
    if floor is None or abs(floor - (y - 18)) > 14 or mission.room(px, pz, floor) < 4:
        return None
    bench.again()
    mission.heal()
    mission.go(px, pz, floor, 300_000)
    here = position(psp)
    if here[1] - floor > 1.5:
        return None
    collision.face(psp, math.atan2(x - here[0], z - here[2]) + turn)
    psp.run_for(200_000)
    buttons(psp, left=True)
    psp.run_for(500_000)
    mission.tap(triangle=True)
    psp.run_for(200_000)
    buttons(psp, left=False)
    psp.run_for(1_300_000)
    return math.degrees(math.atan2(y - here[1] - 14, math.hypot(x - here[0], z - here[2])))


def greens(bench, place, angle, away):
    """Relative pitches at which the light is green, looking straight at a place."""
    level = binoculars(bench, place, angle, away, 0.0)
    if level is None:
        return None
    bench.mission.pitch(level + 24)
    out, at = [], 24
    for _ in range(13):
        if u32(bench.psp, LIGHT):
            out.append(at)
        bench.mission.pitch(-3)
        at -= 3
    return out


def half_width(bench, place, angle, away, pitch):
    """Half of the sideways extent, in units, in which the light is green."""
    lit, offs = [], (-30, -24, -20, -16, -13, -10, -7, -4, 0, 4, 7, 10, 13, 16, 20, 24, 30)
    for off in offs:
        level = binoculars(bench, place, angle, away, math.radians(off))
        if level is None:
            return None
        bench.mission.pitch(level + pitch)
        if u32(bench.psp, LIGHT):
            lit.append(off)
    return lit, (away * math.sin(math.radians(max(map(abs, lit)))) if lit else 0)


def photos(bench, claims):
    names = [f"gn_Photo_{c}0{i}" for c in "ABC" for i in (1, 2, 3)]
    places = {n: p for n, (on, p) in bench.mission.shown(names).items() if on}
    claims.check(bool(places), f"{len(places)} photos are shown")
    found = 0
    for name, place in sorted(places.items()):
        for k in range(8):
            lit = {away: greens(bench, place, k * math.pi / 4, away) for away in (45, 60)}
            if all(lit.values()):
                break
        else:
            print(f"      {name}: no side with room and a green light at both distances")
            continue
        found += 1
        widths = {}
        for away, pitches in lit.items():
            middle = pitches[len(pitches) // 2]
            widths[away] = half_width(bench, place, k * math.pi / 4, away, middle)
        print(f"      {name} side {k}: green at pitches {lit}, sideways {widths}", flush=True)
        if any(w is None or not w[0] for w in widths.values()):
            claims.check(False, f"{name}: the sideways extent was not found")
            continue
        claims.check(all(len(w[0]) < 17 and -30 not in w[0] and 30 not in w[0] for w in widths.values()), f"{name}: 30 degrees to the side it is red")
        claims.check(all(max(map(abs, w[0])) < 25 for w in widths.values()), f"{name}: it is green at {[w[1] for w in widths.values()]} units to a side at most")
    claims.check(found > 0, f"{found} photos were measured")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        bench = Facility(psp, directory, state, pathlib.Path(where) / "intel.ppst")
        for part in (maps, photos):
            print(part.__name__, flush=True)
            part(bench, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_intel.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
