#!/usr/bin/env python3
"""Measure from where and for how long the player's actions work (docs/re/gameplay-missions.md).

Takes an FTB2 ISO, its extracted files, and the start of the third mission that watch_gameplay_mission2.py saves.
"""
import math
import pathlib
import random
import struct
import sys
import tempfile
import zlib

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, buttons, position, stick, u32
from watch_gameplay_gates import RESTRAINED, in_state
from watch_gameplay_mission import Mission

SHOWN, ACTION = 0x08D3D444, 0x08D3D44C  # whether the prompt of an action is on screen, and which action it is
PLANT, RESTRAIN = 0x40000, 0x80
REACH, HALF_TURN = 25.0, 70.0
BLAST = 9.62
TAKES = 2.76


class Bench:
    def __init__(self, psp, directory, state, path):
        self.psp, self.path = psp, path
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        self.mission = Mission(psp, directory, "HEROIN_COMPLEX_SP")
        self.worker = self.mission.indices[zlib.crc32(b"gr_Pop_I01_Dyn_0")]
        other = self.mission.indices[zlib.crc32(b"gr_Pop_I02_Dyn_0")]
        for index in range(5, max(self.mission.indices.values()) + 1):
            if index not in (self.worker, other):
                self.mission.kill(index)
                psp.run_for(50_000)
        self.mission.heal()
        psp.run_for(1_000_000)
        psp.save(path)

    def again(self):
        self.psp.load(self.path)
        stick(self.psp)

    def stand(self, place, away, angle, turn=0.0):
        """Puts the player at a spot around a place and turns it. False where there is no room."""
        mission, psp = self.mission, self.psp
        x, y, z = place
        px, pz = x + away * math.sin(angle), z + away * math.cos(angle)
        floor = mission.ground(px, pz, y)
        if floor is None or abs(floor - y) > 2.5 or mission.room(px, pz, y) < 4:
            return False
        for _ in range(6):
            psp.write(mission.player + 0x18, struct.pack("<3f", px, floor + 0.5, pz))
            psp.run_for(40_000)
        if position(psp)[1] - floor > 1.5:
            psp.write(mission.player + 0x18, struct.pack("<3f", px, floor + 8, pz))
            psp.run_for(600_000)
        here = position(psp)
        collision.face(psp, math.atan2(x - here[0], z - here[2]) + turn)
        psp.run_for(500_000)
        return True

    def prompt(self):
        return u32(self.psp, ACTION) if u32(self.psp, SHOWN) == 1 else 0

    def find(self, place, away, action):
        for k in range(16):
            self.again()
            if self.stand(place, away, k * math.pi / 8) and self.prompt() == action:
                return True
        return False


def restraining(bench, claims):
    rng, seen = random.Random(21), []
    while len(seen) < 120:
        bench.again()
        there = bench.mission.where(bench.worker)
        if bench.stand(there, rng.uniform(6, 40), rng.uniform(0, 2 * math.pi), rng.uniform(-math.pi, math.pi)):
            here, there = position(bench.psp), bench.mission.where(bench.worker)
            away = math.hypot(there[0] - here[0], there[2] - here[2])
            off = abs(math.degrees(math.remainder(math.atan2(there[0] - here[0], there[2] - here[2]) - collision.yaw(bench.psp), 2 * math.pi)))
            seen.append((away, off, bench.prompt() == RESTRAIN))
    inner = [s for s in seen if s[0] < REACH - 0.5 and s[1] < HALF_TURN]
    outer = [s for s in seen if s[0] > REACH + 0.5 or s[1] > 95]
    claims.check(len(inner) >= 20 and all(s[2] for s in inner), f"within {REACH} and {HALF_TURN} degrees of ahead the prompt is there: {sum(s[2] for s in inner)} of {len(inner)}")
    claims.check(len(outer) >= 40 and not any(s[2] for s in outer), f"farther, or more than 95 degrees off, it is not: {sum(s[2] for s in outer)} of {len(outer)}")
    claims.check(bench.find(bench.mission.where(bench.worker), 14, RESTRAIN), "at 14 it is")
    bench.mission.tap(square=True)
    begin, done = bench.psp.status()["us"], None
    for _ in range(80):
        bench.psp.run_for(50_000)
        if bench.mission.stance(bench.worker) == 3:
            done = (bench.psp.status()["us"] - begin) / 1e6
            break
    claims.check(done is not None and abs(done - TAKES) < 0.2, f"it is restrained {done} s after the press")
    claims.check(in_state(bench.mission, bench.worker, RESTRAINED) == 1, "and in state 16 (hexadecimal)")


def charging(bench, claims):
    mission, psp = bench.mission, bench.psp
    names = [f"gn_C4_{c}" for c in "ABCDE"]
    places = {n: p for n, (on, p) in mission.shown(names).items() if on}
    rng, far, behind, near = random.Random(3), [], [], []
    while len(far) < 25 or len(behind) < 15:
        name = rng.choice(list(places))
        bench.again()
        if len(far) < 25 and bench.stand(places[name], rng.uniform(44, 70), rng.uniform(0, 6.28)):
            far.append(bench.prompt())
        elif len(behind) < 15 and bench.stand(places[name], rng.uniform(14, 24), rng.uniform(0, 6.28), math.radians(rng.uniform(90, 180))):
            behind.append(bench.prompt())
    claims.check(not any(far), f"facing a charge's place from 44 to 70 there is no prompt: {sum(map(bool, far))} of {len(far)}")
    claims.check(not any(behind), f"facing away from it, near, there is none: {sum(map(bool, behind))} of {len(behind)}")
    for name in sorted(places):
        bench.again()
        if bench.stand(places[name], 20, 0.0):
            near.append(bench.prompt())
    claims.check(PLANT in near, f"facing some of them from 20, action {PLANT:x}: {[hex(n) for n in near]}")
    for name in ("gn_C4_E", "gn_C4_D"):
        if not bench.find(places[name], 20, PLANT):
            claims.check(False, f"{name}: no prompt was found")
            continue
        valve = [i for i in (mission.campaign_value(zlib.crc32(f"gv_{name[3:]}".encode())),) if i is not None]
        claims.check(valve == [0], f"{name}: its variable is 0")
        mission.tap(square=True)
        begin, at = psp.status()["us"], None
        moved = False
        while psp.status()["us"] - begin < 13_000_000:
            psp.run_for(50_000)
            now = (psp.status()["us"] - begin) / 1e6
            if now > 4 and not moved:
                mission.go(*mission.region_middle(0x02F82880))
                moved = True
            if moved and now > 9 and mission.campaign_value(zlib.crc32(f"gv_{name[3:]}".encode())) == 1:
                at = now
                break
        claims.check(at is not None and abs(at - BLAST) < 0.3, f"{name}: it is 1 after {at} s")


def presses(bench, claims):
    """How long Square is down for it to count."""
    place = bench.mission.shown(["gn_C4_E"])["gn_C4_E"][1]
    planted = {}
    for hold in (40_000, 80_000, 150_000, 200_000, 240_000, 400_000):
        if not bench.find(place, 20, PLANT):
            break
        buttons(bench.psp, square=True)
        bench.psp.run_for(hold)
        buttons(bench.psp, square=False)
        bench.psp.run_for(500_000)
        planted[hold // 1000] = bench.prompt() != PLANT
    claims.check(len(planted) == 6, f"planted by a press of so many ms: {planted}")
    claims.check(planted.get(150) is True and planted.get(400) is False, "150 ms plants and 400 ms does not")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        bench = Bench(psp, directory, state, pathlib.Path(where) / "ranges.ppst")
        for part in (restraining, charging, presses):
            print(part.__name__, flush=True)
            part(bench, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_ranges.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
