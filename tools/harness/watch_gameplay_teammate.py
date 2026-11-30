#!/usr/bin/env python3
"""Check how the teammate follows, when it shoots, and some of its orders (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its
extracted files, and the start of the fifth mission. The enemies near the start are dead; for shooting one is left.
"""
import itertools
import math
import pathlib
import random
import statistics
import struct
import sys
import tempfile

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, buttons, position, stick
from watch_gameplay_gates import blocked, sees
from watch_gameplay_mission import Mission
from watch_gameplay_sight import HEALTH_AT, facing, floor_at, health, place, settled
from watch_gameplay_sleep import Memory

HEAP = 0x09B00000, 0x00400000
FOLLOW, WAIT_HERE, GOING = 8, 2, 7  # kinds of task
BEGINS, GOES, REST = 0, 3, 7  # states of following
AI, TASKS, HOLDS_FIRE = 0xD0, 0x4AC, 1 << 17
WILL, HOLD, COME, STAY = range(4)  # rows of the left list
RUNS_BEYOND, SLOW, FAST = 67.5, 16.3, 65.0
CROSSHAIRS = 0x46C  # of the player: the point under them
WATCHED, DEAD_WITHIN = 11, 710.0


def following(memory, teammate):
    """(kind, state, distance to its place, seconds in the state) of its task, and where its place is."""
    head = memory.word(memory.word(teammate + AI) + TASKS)
    task = memory.word(memory.word(head) + 8)
    _, kind, state, since = memory.at(task + 0x20, "<3If")
    return kind, state, memory.at(task + 0x104, "<f")[0], memory.at(task + 0xE8, "<3f"), memory.at(task + 0x54, "<2i")


class Squad:
    def __init__(self, psp, mission):
        self.psp, self.mission = psp, mission
        self.player, self.mate = mission.object_at(0), mission.object_at(1)

    def sample(self):
        memory = Memory(self.psp, *HEAP)
        return (self.psp.status()["us"] / 1e6, memory.at(self.player + 0x18, "<3f"), memory.at(self.mate + 0x18, "<3f"), memory.word(self.player + 0x618),
                memory.word(self.mate + 0x618), following(memory, self.mate), math.hypot(*memory.at(self.player + 0x3C, "<3f")[::2]))

    def record(self, seconds):
        out = []
        for _ in range(int(seconds * 15)):
            self.psp.run_for(66_667)
            out.append(self.sample())
        return out

    def tap(self, **button):
        buttons(self.psp, **button)
        self.psp.run_for(120_000)
        buttons(self.psp, **{k: False for k in button})
        self.psp.run_for(350_000)

    def order(self, row):
        self.tap(circle=True)
        self.tap(left=True)
        self.tap(left=True)
        for _ in range(row):
            self.tap(down=True)
        self.tap(cross=True)

    def holds_fire(self):
        memory = Memory(self.psp, *HEAP)
        return bool(memory.word(memory.word(self.mate + AI) + 0x2D4) & HOLDS_FIRE)


def flat(a, b):
    return math.dist(a[::2], b[::2])


def follows(squad, path, claims):
    psp, mission, rng = squad.psp, squad.mission, random.Random(8)
    psp.load(path)
    stick(psp)
    still = squad.record(2)
    claims.check(all(s[5][:2] == (FOLLOW, BEGINS) for s in still) and max(flat(still[0][2], s[2]) for s in still) < 1, "at first it stays where it starts")
    starts, rests, speeds, slow, kept, offsets, first = [], [], [], [], [], set(), None
    for k in range(12):
        collision.face(psp, facing(mission, 0) + rng.uniform(-2.2, 2.2))
        way = (1, 0.4, 0.7)[k % 3]
        turned = squad.record(1.5)
        stick(psp, 0, way)
        went = squad.record(rng.uniform(1.5, 3.5))
        stick(psp)
        stopped = squad.record(7)
        samples = turned + went + stopped
        samples = [s for s in samples if s[5][0] == FOLLOW]
        offsets |= {s[5][4] for s in samples}
        for a, b in itertools.pairwise(samples):
            if a[5][1] == REST and b[5][1] not in (REST, 5):
                starts.append((round(flat(b[1], b[2])), round(b[6])))
            if a[5][1] == BEGINS and b[5][1] != BEGINS:
                first = round(flat(b[1], b[2]))
            if a[5][1] == b[5][1] == GOES:
                speed = flat(a[2], b[2]) / (b[0] - a[0])
                if b[5][2] < RUNS_BEYOND - 5 and b[6] < 5 and a[6] < 5:
                    slow.append(speed)
                elif b[5][2] > RUNS_BEYOND + 5:
                    speeds.append(speed)
        kept += [flat(s[1], s[2]) for s in stopped if s[5][1] == REST]
        rests.append(round(flat(stopped[-1][1], stopped[-1][2])))
        if stopped[-1][5][1] != REST:
            print(f"      after walk {k} its state is {stopped[-1][5][1]}, {rests[-1]} away")
    claims.check(offsets == {(2, 2)}, f"its place is always given as 2 and 2 cells off: {offsets}")
    claims.check(first is not None and first > 50, f"it first moves when the player is {first} away")
    claims.check(sum(d >= 28 for d, _ in starts) >= 3 and all(d >= 28 or d < 20 for d, _ in starts) and all(v > 1 for _, v in starts),
                 f"resting, it starts again from 28 on, or when the player walks into it, and only while the player goes: (distance, the player's speed) {starts}")
    claims.check(len(rests) == 12 and sum(r < 50 for r in rests) >= 10, f"it comes to rest within 50 of the player: {rests}")
    claims.check(len(slow) > 20 and abs(statistics.median(slow) - SLOW) < 3, f"with the player standing and its place nearer than {RUNS_BEYOND}, it goes {statistics.median(slow):.1f} a second (median of {len(slow)})")
    claims.check(len(speeds) > 8 and max(speeds) > 55 and statistics.median(speeds) > 1.4 * SLOW,
                 f"beyond that it runs: {statistics.median(speeds):.0f} (median, among trees and fences), up to {max(speeds):.0f}")

    def stance_after(press):
        psp.load(path)
        stick(psp)
        for who, z in ((squad.player, 0), (squad.mate, 25)):
            there = position(psp)
            if z:
                psp.write(who + 0x18, struct.pack("<3f", there[0] + z, there[1] + 0.5, there[2]))
        stick(psp, 0, 1)
        squad.record(2.5)
        stick(psp)
        squad.record(7)
        done = []
        for _ in range(press):
            buttons(psp, triangle=True)
            psp.run_for(100_000)
            buttons(psp, triangle=False)
            samples = squad.record(5)
            wanted = samples[-1][3]
            at = next((s[0] - samples[0][0] for s in samples if s[4] == wanted), None)
            done.append((wanted, samples[-1][4], None if at is None else round(at, 1)))
        return done

    stances = stance_after(3)
    claims.check(all(a == b for a, b, _ in stances), f"near, it takes the player's stance (1 stands, 2 crouches, 3 lies): (player, teammate, seconds) {stances}")


def obeys(squad, path, claims):
    psp = squad.psp
    ends = {}
    for name, rows in (("no order", ()), ("hold position", (STAY,)), ("hold position, then follow", (STAY, COME))):
        psp.load(path)
        stick(psp)
        for row in rows:
            squad.order(row)
        before = squad.sample()
        stick(psp, 0, 1)
        squad.record(4)
        stick(psp)
        after = squad.record(8)[-1]
        ends[name] = round(flat(before[2], after[2])), round(flat(after[1], after[2])), after[5][0]
    print(f"      (how far it went, how far off the player it is, kind of its task): {ends}")
    claims.check(ends["no order"][0] > 60 and ends["hold position, then follow"][0] > 60 and ends["hold position"][0] < 12, "held in position it stays, told to follow it comes")
    claims.check(ends["hold position"][2] == WAIT_HERE and ends["no order"][2] == FOLLOW, "its task is of kind 2 then, and of kind 8 when it follows")


def sent(squad, path, claims):
    """Move to the crosshairs, and cover target: Up and Down of the menu."""
    psp, mission = squad.psp, squad.mission
    ends, after, covers, kinds = [], [], [], []
    for way in ("up", "down"):
        for turn in (0.0, 0.6, -0.7, 0.3, -0.35, 0.9):
            psp.load(path)
            stick(psp)
            psp.run_for(50_000)
            collision.face(psp, facing(mission, 0) + turn)
            psp.run_for(400_000)
            aimed, = [struct.unpack("<3f", psp.read(squad.player + CROSSHAIRS, 12))]
            begin = squad.sample()
            squad.tap(circle=True)
            squad.tap(**{way: True})
            squad.tap(cross=True)
            samples = squad.record(16)
            last = samples[-1]
            if way == "up":
                far = flat(begin[2], aimed)
                speed = max((flat(a[2], b[2]) / (b[0] - a[0]) for a, b in itertools.pairwise(samples)), default=0)
                ends.append((round(far), round(flat(last[2], aimed)), round(speed)))
                if turn == 0.0:
                    collision.face(psp, facing(mission, 0) + math.pi)
                    stick(psp, 0, 1)
                    squad.record(2.5)
                    stick(psp)
                    after.append(round(flat(last[2], squad.record(6)[-1][2])))
            else:
                off = math.degrees(math.remainder(math.atan2(aimed[0] - last[2][0], aimed[2] - last[2][2]) - facing(mission, 1), 2 * math.pi))
                covers.append((round(flat(begin[2], last[2])), round(off)))
            kinds.append(last[5][0])
    claims.check(sum(k == WAIT_HERE for k in kinds) >= 10 and set(kinds) <= {WAIT_HERE, GOING}, f"its tasks 16 s later (2 stays, 7 is on the way): {kinds}")
    claims.check(sum(e[1] < 30 for e in ends) >= 5, f"sent, it ends near the point under the crosshairs: (how far off, how near in 16 s, its top speed) {ends}")
    claims.check(after == [0], f"and stays there when the player goes: moved {after}")
    claims.check(all(m < 2 for m, _ in covers), f"told to cover, it stays and turns: (moved, degrees off the point) {covers}")


def shooting(squad, path, state, claims):
    """One enemy that does not see the player, and the teammate put where it does not look either."""
    psp, mission, rng = squad.psp, squad.mission, random.Random(3)
    psp.load(state)
    stick(psp)
    psp.run_for(1)
    mission.heal()
    there, turn = mission.where(WATCHED), facing(mission, WATCHED)
    for other in range(7, max(mission.indices.values()) + 1):
        if other != WATCHED and math.dist(mission.where(other), there) < DEAD_WITHIN:
            mission.kill(other)
            psp.run_for(20_000)
    spots = [(there[0] + d * math.sin(turn + math.pi + a), there[2] + d * math.cos(turn + math.pi + a)) for d in (45, 60, 80) for a in (0, 0.5, -0.5, 0.9, -0.9)]
    x, z = next((x, z) for x, z in spots if floor_at(mission, x, z, there[1]) is not None)
    place(mission, x, floor_at(mission, x, z, there[1]) + 0.5, z)
    psp.run_for(2_500_000)
    mission.heal()
    claims.check(not sees(mission, WATCHED, 0) and squad.holds_fire(), "the enemy does not see the player; the teammate holds fire without having been told")
    psp.save(path)
    there, turn = mission.where(WATCHED), facing(mission, WATCHED)
    triangles = [(p[3][0], p[3][i], p[3][i + 1]) for p in mission.world.polygons for i in range(1, len(p[3]) - 1) if min(math.dist(c[::2], there[::2]) for c in p[3]) < 260]

    def behind(number):
        while True:
            angle, away = rng.uniform(-0.9, 0.9) + math.pi, rng.uniform(40, 120)
            x, z = there[0] + away * math.sin(turn + angle), there[2] + away * math.cos(turn + angle)
            y = floor_at(mission, x, z, there[1])
            if y is None or any(blocked(triangles, (there[0], there[1] + h, there[2]), (x, y + h - 2, z)) for h in (16, 12)):
                continue
            psp.load(path)
            stick(psp)
            psp.run_for(20_000 + number * 31_000)
            for who in (0, 1):
                psp.write(mission.object_at(who) + HEALTH_AT, struct.pack("<f", 1.0))
            for _ in range(3):
                psp.write(squad.mate + 0x18, struct.pack("<3f", x, y + 0.5, z))
                psp.run_for(34_000)
            if math.dist(mission.where(1), (x, y, z)) < 6:
                return round(away)

    results = {}
    for name, rows in (("nothing said", ()), ("hold fire", (HOLD,)), ("fire at will", (WILL,)), ("hold fire, then fire at will", (HOLD, WILL))):
        for number in range(6):
            behind(number)
            for row in rows:
                squad.order(row)
            last, first, dead = 1.0, None, None
            for tick in range(60):
                psp.run_for(100_000)
                now = health(psp, mission, WATCHED)
                if now < last - 1e-3 and first is None:
                    first = round(tick * 0.1, 1)
                last = now
                if now <= 0:
                    dead = round(tick * 0.1, 1)
                    break
            results.setdefault(name, []).append((first, dead))
            if number == 0:
                claims.check(squad.holds_fire() == (WILL not in rows), f"{name}: bit 17 of word 2D4 of its AI record is {int(squad.holds_fire())}")
    for name in ("nothing said", "hold fire"):
        claims.check(all(f is None for f, _ in results[name]), f"{name}: it does not shoot at an enemy that has not noticed anyone, in 6 s: {results[name]}")
    for name in ("fire at will", "hold fire, then fire at will"):
        claims.check(sum(d is not None for _, d in results[name]) >= 5, f"{name}: it kills, (first hit, death, seconds after the order): {results[name]}")


def shot_at(squad, directory, path, state, claims):
    """An enemy that idles, the teammate where it does not look, and the player before it."""
    psp = squad.psp
    mission, guard = settled(psp, directory, state, path, Claims())
    if mission is None:
        claims.check(False, "no enemy of the wanted kind")
        return
    mission.parked = None
    squad.mission, squad.player, squad.mate = mission, mission.object_at(0), mission.object_at(1)
    there, turn = mission.where(guard), facing(mission, guard)
    triangles = [(p[3][0], p[3][i], p[3][i + 1]) for p in mission.world.polygons for i in range(1, len(p[3]) - 1) if min(math.dist(c[::2], there[::2]) for c in p[3]) < 260]

    def spot(angles, distances):
        for away, angle in itertools.product(distances, angles):
            x, z = there[0] + away * math.sin(turn + angle), there[2] + away * math.cos(turn + angle)
            y = floor_at(mission, x, z, there[1])
            if y is not None and not blocked(triangles, (there[0], there[1] + 16, there[2]), (x, y + 14, z)):
                return x, y, z
        return None

    beside = spot([math.pi + a for a in (0, 0.25, -0.25, 0.5, -0.5, 0.8, -0.8)], (50, 60, 70))
    fronts = [at for at in (spot((a,), (d,)) for a in (0.3, -0.3, 0, 0.6, -0.6) for d in (45, 60, 75, 90)) if at]
    results = {}
    for name in ("with the teammate", "without"):
        for number in range(16):
            psp.load(path)
            stick(psp)
            psp.run_for(20_000 + number * 41_000)
            before = fronts[number % len(fronts)]
            for who, at in ((squad.mate, beside if name == "with the teammate" else None), (squad.player, before)):
                for _ in range(2):
                    if at:
                        psp.write(who + 0x18, struct.pack("<3f", at[0], at[1] + 0.5, at[2]))
                        psp.run_for(34_000)
            wounded = hit = None
            for tick in range(90):
                psp.run_for(67_000)
                if wounded is None and min(health(psp, mission, 0), health(psp, mission, 1)) < 0.999:
                    wounded = round(tick * 0.067, 1)
                if hit is None and health(psp, mission, guard) < 0.999:
                    hit = round(tick * 0.067, 1)
                for who in (0, 1):
                    psp.write(mission.object_at(who) + HEALTH_AT, struct.pack("<f", 1.0))
            results.setdefault(name, []).append((wounded, hit))
    print(f"      (the squad is hit first, the enemy is hit first): {results}")
    pairs = [(w, h) for w, h in results["with the teammate"] if w is not None]
    answered = sum(h is not None for _, h in pairs)
    claims.check(len(pairs) >= 10 and answered >= 5 and all(h is None or h >= w - 0.1 for w, h in pairs),
                 f"holding fire, it shoots in {answered} of {len(pairs)} runs in which the enemy hit someone of the two, and never before that")
    claims.check(all(h is None for _, h in results["without"]), "control, with the teammate far away nobody shoots the enemy")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        mission = Mission(psp, directory, "AIRPORT_SP")
        here = position(psp)
        for index in range(7, max(mission.indices.values()) + 1):
            if math.dist(mission.where(index), here) < 1300:
                mission.kill(index)
                psp.run_for(20_000)
        path = pathlib.Path(where) / "start.ppst"
        psp.save(path)
        squad = Squad(psp, mission)
        follows(squad, path, claims)
        obeys(squad, path, claims)
        sent(squad, path, claims)
        shooting(squad, pathlib.Path(where) / "one.ppst", state, claims)
        shot_at(squad, directory, pathlib.Path(where) / "idle.ppst", state, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_teammate.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
