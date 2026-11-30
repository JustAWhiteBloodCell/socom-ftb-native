#!/usr/bin/env python3
"""Measure what an enemy hears and what a death does to it (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its extracted files,
and the start of the fifth mission. One enemy that stands still with the player behind it and out of its sight.
"""
import math
import pathlib
import struct
import sys
import tempfile

from psp import launch
from watch_gameplay_common import Claims, buttons, stick
from watch_gameplay_gates import asleep, in_state, sees
from watch_gameplay_sight import PARKED, facing, floor_at, place, settled

IDLE, ALERT = 5, 0x18


class Bench:
    def __init__(self, psp, mission, guard, path):
        self.psp, self.mission, self.guard, self.path = psp, mission, guard, path

    def again(self):
        self.psp.load(self.path)
        stick(self.psp)
        self.mission.heal()

    def behind(self, away, angle=0.0):
        """Puts the player that far behind the enemy. False where there is no room, or it sees the player."""
        self.again()
        there, turn = self.mission.where(self.guard), facing(self.mission, self.guard) + math.pi + angle
        x, z = there[0] + away * math.sin(turn), there[2] + away * math.cos(turn)
        y = floor_at(self.mission, x, z, there[1])
        if y is None:
            return False
        place(self.mission, x, y + 0.5, z)
        self.psp.run_for(400_000)
        return not sees(self.mission, self.guard, 0)

    def turned(self, act):
        """How far the enemy turns in what is done, in degrees."""
        before = facing(self.mission, self.guard)
        act()
        return abs(math.degrees(math.remainder(facing(self.mission, self.guard) - before, 2 * math.pi)))

    def spots(self, distances):
        """Places behind it, with how far it turns in 2.5 s when nothing is done there. Where it turns, it is of no use."""
        out = []
        for away in distances:
            for angle in (0.0, 0.5, -0.5, 0.9, -0.9):
                if self.behind(away, angle):
                    out.append((away, angle, round(self.turned(still(self)))))
        return out

    def all_turns(self, spots, distances, act, repeats=3):
        out = {}
        for away in distances:
            found = []
            for at, angle, turn in spots:
                if at == away and turn < 5 and len(found) < repeats and self.behind(away, angle):
                    found.append(round(self.turned(act)))
            out[away] = found
        return out


def still(bench):
    return lambda: bench.psp.run_for(2_500_000)


def shots(bench):
    def act():
        for _ in range(6):
            buttons(bench.psp, cross=True)
            bench.psp.run_for(70_000)
            buttons(bench.psp, cross=False)
            bench.psp.run_for(200_000)
        bench.psp.run_for(1_500_000)
    return act


def steps(bench):
    def act():
        for _ in range(3):
            for way in (1.0, -1.0):
                stick(bench.psp, 0, way)
                bench.psp.run_for(350_000)
        stick(bench.psp)
        bench.psp.run_for(400_000)
    return act


def noises(bench, claims):
    far = (20, 25, 35, 50, 70, 100, 110, 140, 160, 320)
    spots = bench.spots(far)
    quiet = [s for s in spots if s[2] < 5]
    claims.check(len(quiet) >= 0.8 * len(spots), f"control, the player stands still: it does not turn in {len(quiet)} of {len(spots)} places; the others are left out: {[s for s in spots if s[2] >= 5]}")
    near = bench.all_turns(spots, (25, 70, 110, 160), shots(bench))
    claims.check(all(ts for ts in near.values()) and all(t > 60 for ts in near.values() for t in ts), f"shots up to 160 away turn it round: {near}")
    apart = bench.all_turns(spots, (320,), shots(bench))
    claims.check(apart[320] and all(t < 5 for t in apart[320]), f"at 320 they do not: {apart}")
    walk = bench.all_turns(spots, (50, 70, 100, 140), steps(bench))
    claims.check(sum(len(t) for t in walk.values()) >= 4 and sum(t > 20 for ts in walk.values() for t in ts) <= max(1, sum(len(t) for t in walk.values()) // 6), f"running 50 and more away it seldom turns: {walk}")
    print(f"      running nearer: {bench.all_turns(spots, (20, 35), steps(bench))}")


def deaths(bench, claims, psp, mission, guard, path, companion):
    """The companion is put near the enemy and killed or left; the player is out of sight of both."""
    def trial(angle, away, kill):
        psp.load(path)
        stick(psp)
        psp.run_for(50_000)
        there, turn = mission.where(guard), facing(mission, guard)
        x, z = there[0] + away * math.sin(turn + angle), there[2] + away * math.cos(turn + angle)
        y = floor_at(mission, x, z, there[1])
        if y is None:
            return None
        for _ in range(3):
            psp.write(mission.object_at(companion) + 0x18, struct.pack("<3f", x, y + 0.5, z))
            psp.run_for(34_000)
        if kill:
            mission.kill(companion)
        psp.run_for(3_000_000)
        return in_state(mission, guard, ALERT), in_state(mission, guard, IDLE), round(abs(math.degrees(math.remainder(facing(mission, guard) - turn, 2 * math.pi))))
    for name, angle, away in (("in front", 0.1, 28), ("behind", math.pi * 0.8, 30)):
        alive, dead = trial(angle, away, False), trial(angle, away, True)
        if alive is None or dead is None:
            claims.check(False, f"{name}: there is no floor")
            continue
        claims.check(alive[0] == 0 and alive[1] == 1, f"{name}, the companion alive: the enemy idles on {alive}")
        if name == "in front":
            claims.check(dead[0] == 1, f"{name}, it is killed: state 18 {dead}")
        else:
            claims.check(dead[0] == 0 and dead[1] == 1, f"{name}, it is killed: the enemy idles on {dead}")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        path = pathlib.Path(where) / "alerts.ppst"
        mission, guard = settled(psp, directory, state, path, Claims())
        if mission is None:
            print("no enemy of the wanted kind")
            return 1
        mission.parked = PARKED
        print(f"noises, the enemy is index {guard}", flush=True)
        noises(Bench(psp, mission, guard, path), claims)
        print("deaths", flush=True)
        with_one = pathlib.Path(where) / "alerts2.ppst"
        mission, guard = settled(psp, directory, state, with_one, Claims(), keep=1)
        if mission is None:
            claims.check(False, "no enemy with a companion")
            return claims.done()
        mission.parked = PARKED
        # The player goes out of sight of both: behind walls, where the enemy is still awake.
        there, turned = mission.where(guard), facing(mission, guard)
        hidden = None
        for away in (120, 160, 200, 240):
            for k in range(16):
                x, z = there[0] + away * math.sin(k * math.pi / 8), there[2] + away * math.cos(k * math.pi / 8)
                y = floor_at(mission, x, z, there[1])
                if y is None or hidden:
                    continue
                psp.load(with_one)
                stick(psp)
                psp.run_for(50_000)
                place(mission, x, y + 0.5, z)
                psp.run_for(1_500_000)
                if not asleep(mission, guard) and not sees(mission, guard, 0) and not sees(mission, mission.companions[0], 0) \
                        and abs(math.degrees(math.remainder(facing(mission, guard) - turned, 2 * math.pi))) < 3 and in_state(mission, guard, IDLE):
                    mission.heal()
                    hidden = pathlib.Path(where) / "alerts3.ppst"
                    psp.save(hidden)
        if hidden is None:
            claims.check(False, "no hidden place")
        else:
            deaths(None, claims, psp, mission, guard, hidden, mission.companions[0])
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_alerts.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
