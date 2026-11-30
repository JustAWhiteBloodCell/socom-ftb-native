#!/usr/bin/env python3
"""Measure what the player's rifle does (docs/re/weapons.md). Takes an FTB2 ISO, its extracted files, and the start of the second
mission, POPPY_FIELD_SP, where the player crouches with the rifle.

usage: watch_combat.py ISO DIRECTORY STATE
"""
import math
import pathlib
import struct
import sys
import tempfile

import numpy as np

import watch_gameplay_common as game
from psp import USER_RAM, launch
from watch_gameplay_common import Claims, buttons, f32, stick, u32
from watch_gameplay_gates import sees
from watch_gameplay_mission import Mission

RIFLE, AMMUNITION, ARMS = 0x2F8542C7, 0xF76C07B9, 0x2800149C
DIRECTORY, TEAMMATE, ASLEEP = "POPPY_FIELD_SP", 1, 5
POOLS, ARMOUR, HEALTH, TYPE = 0xA00, 0xA30, 0xA48, 0x650
TORSO, LEGS = 3, (4, 5)
HOSTAGES, ENEMIES = (0x8AAE1C01, 0x1D7CC589), (0x123FB206, 0x55277AC0)
RIGHT = 3.99


def model(pools, armour, part, points):
    """What docs/re/weapons.md says a hit does. Changes both lists."""
    stopped = min(points, 0.99 * armour[part])
    armour[part] -= stopped
    points -= stopped
    if part != TORSO:
        taken = min(points, pools[part])
        pools[part] -= taken
        points -= taken
    pools[TORSO] -= points


class Bench:
    def __init__(self, psp, directory, state, where):
        self.psp, self.state, self.where_to = psp, state, pathlib.Path(where)
        game.start(psp, state, 400_000)
        game.use_player(u32(psp, u32(psp, 0x08D58910)))
        self.mission = Mission(psp, directory, DIRECTORY)
        ram = psp.read(USER_RAM, 0x1800000)
        at = lambda h: (i for i in range(0, len(ram) - 4, 4) if ram[i:i + 4] == struct.pack("<I", h))
        word = lambda i: struct.unpack_from("<I", ram, i)[0]
        self.weapon = next(USER_RAM + i - 0x190 for i in at(RIFLE) if word(i + 0x14) == ARMS)
        self.ammunition = next(USER_RAM + i - 0x190 for i in at(AMMUNITION) if word(i + 0x18) == 0xC80190)
        self.p = u32(psp, self.weapon + 0x19C)
        # What someone holds has a pointer to the parameters, and 10 magazines and 30 rounds a little after it. Others have the rifle too.
        self.holders = [USER_RAM + i + 20 for i in at(self.p) if i + 24 <= len(ram) and word(i + 20) >> 22 == 10 and word(i + 20) >> 9 & 0x3F == 30]
        # The cone is at its rest, 1.1 times 4, and the reticle's number 28 hexadecimal before it 1.1.
        rest = np.nan_to_num(np.frombuffer(ram, "<f4"), posinf=0, neginf=0)
        found = [i for i in np.nonzero(abs(rest - 4.4) < 1e-5)[0] if abs(rest[i - 10] - 1.1) < 1e-5 and rest[i + 1] == 0]
        self.cone = USER_RAM + 4 * int(found[0]) if len(found) == 1 else None
        self.types = [u32(psp, u32(psp, self.mission.object_at(i) + TYPE)) for i in range(len(self.mission.indices))]
        self.mission.set_param(TEAMMATE, ASLEEP, 1)
        self.ready_state = self.where_to / "ready.ppst"
        self.press(60, 900)
        psp.save(self.ready_state)
        self.press(60, 500)
        self.press(60, 300)
        fired = [a for a in self.holders if u32(psp, a) >> 9 & 0x3F in (28, 29)]
        self.held = fired[0] if len(fired) == 1 else sys.exit(f"the player's rounds were not found: {len(fired)} of {len(self.holders)}")

    def load(self, state):
        game.start(self.psp, state, 30_000)

    def press(self, down, after, **held):
        buttons(self.psp, cross=True, **held)
        self.psp.run_for(down * 1000)
        buttons(self.psp, cross=False, **held)
        self.psp.run_for(after * 1000)

    def rounds(self):
        return u32(self.psp, self.held) >> 9 & 0x3F

    def raised(self):
        """Fires once, so that the weapon is up."""
        for _ in range(3):
            n = self.rounds()
            self.press(60, 500)
            if self.rounds() < n:
                return True
        return False

    def object(self, i):
        return self.mission.object_at(i)

    def place_of(self, i):
        return struct.unpack("<3f", self.psp.read(self.object(i) + 0x18, 12))

    def relative(self, i):
        """Ahead, right and up from the player."""
        (x, y, z), a, p = game.position(self.psp), game.yaw(self.psp), self.place_of(i)
        dx, dz = p[0] - x, p[2] - z
        return dx * math.sin(a) + dz * math.cos(a), -dx * math.cos(a) + dz * math.sin(a), p[1] - y

    def line_up(self, i, right=2.5, up=0.0):
        (x, y, z), a = game.position(self.psp), game.yaw(self.psp)
        d = self.relative(i)[1] - right
        self.psp.write(self.mission.player + 0x18, struct.pack("<3f", x - d * math.cos(a), y + 0.3, z + d * math.sin(a)))
        self.psp.run_for(60_000)
        if up:
            x, y, z = game.position(self.psp)
            self.psp.write(self.mission.player + 0x18, struct.pack("<3f", x, y + up, z))
            self.psp.run_for(17_000)

    def facing_one(self, types, distances, behind, name, others_asleep):
        """The player so far from someone of these types, facing them, in a saved state. The index, or None."""
        m, psp = self.mission, self.psp
        for i in (i for i, t in enumerate(self.types) if t in types):
            for distance in distances:
                for k in range(0, 24, 2):
                    self.load(self.ready_state)
                    tx, ty, tz = self.place_of(i)
                    a = k * math.pi / 12
                    x, z = tx + distance * math.sin(a), tz + distance * math.cos(a)
                    y = m.ground(x, z, ty)
                    if y is None or abs(y - ty) > 3 or m.room(x, z, y) < 8:
                        continue
                    for j in range(1, len(self.types)):
                        if j != i and others_asleep:
                            m.set_param(j, ASLEEP, 1)
                        elif j not in (i, TEAMMATE):
                            m.kill(j)
                    m.set_param(TEAMMATE, ASLEEP, 1)
                    m.set_param(i, ASLEEP, 0)
                    m.go(x, z, y, 200_000)
                    tx, ty, tz = self.place_of(i)
                    m.face(tx, tz)
                    psp.run_for(100_000)
                    if not sees(m, 0, i) or (behind and sees(m, i, 0)):
                        continue
                    m.heal()
                    path = self.where_to / f"{name}.ppst"
                    psp.save(path)
                    self.load(path)
                    # Whether it can be hit, and whether it is still there then.
                    before = f32(psp, self.object(i) + HEALTH)
                    ok = self.raised()
                    self.line_up(i)
                    for _ in range(3):
                        self.press(40, 250)
                    if ok and f32(psp, self.object(i) + HEALTH) < before:
                        self.load(path)
                        return i, path
        return None

    def body(self, i):
        v = struct.unpack("<18f", self.psp.read(self.object(i) + POOLS, 72))
        return list(v[:6]), list(v[12:18]), f32(self.psp, self.object(i) + HEALTH)


def firing(b, claims):
    psp = b.psp
    b.load(b.state)
    psp.run_for(400_000)
    n = b.rounds()
    b.press(1500, 200)
    claims.check(b.rounds() == n, f"lowered, a press of 1.5 s does not fire: {n - b.rounds()} shots")
    b.press(40, 200)
    claims.check(b.rounds() == n - 1, f"the next press does, once for 40 ms: {n - b.rounds()}")
    times = []
    b.load(b.ready_state)
    b.raised()
    psp.run_for(300_000)
    n = last = b.rounds()
    buttons(psp, cross=True)
    for t in range(0, 1200, 4):
        psp.run_for(4_000)
        if b.rounds() != last:
            last = b.rounds()
            times.append(t)
    buttons(psp, cross=False)
    gaps = np.diff(times)
    claims.check(len(times) == 3 and all(70 <= g <= 90 for g in gaps), f"held it fires three, 74 ms apart in frames: after {times} ms")
    for idle, up in ((5, True), (6, False)):
        b.load(b.ready_state)
        b.raised()
        psp.run_for(idle * 1_000_000)
        n = b.rounds()
        b.press(40, 200)
        claims.check((b.rounds() < n) == up, f"{idle} s later it is {'still up' if up else 'lowered'}")
    for value, low, high in ((200, 190, 225), (400, 385, 430)):
        b.load(b.ready_state)
        psp.write(b.p + 0x18, struct.pack("<H", value))
        b.raised()
        psp.run_for(600_000)
        last, times = b.rounds(), []
        buttons(psp, cross=True)
        for t in range(0, 1200, 4):
            psp.run_for(4_000)
            if b.rounds() != last:
                last = b.rounds()
                times.append(t)
        buttons(psp, cross=False)
        claims.check(len(times) >= 2 and all(low <= g <= high for g in np.diff(times)), f"parameter 18 made {value}: {times} ms")


def modes(b, claims):
    psp = b.psp
    mode = lambda: u32(psp, b.held) & 0xF

    def hold(ms):
        before = mode()
        buttons(psp, left=True)
        psp.run_for(ms * 1000)
        during = mode()
        buttons(psp, left=False)
        psp.run_for(150_000)
        return before, during, mode()
    for ms, changes in ((20, True), (150, True), (300, True), (400, False), (600, False)):
        b.load(b.ready_state)
        b.raised()
        psp.run_for(300_000)
        got = hold(ms)
        claims.check(got == (4, 4, 1 if changes else 4), f"left for {ms} ms: mode before, while held and after {got}")
    b.load(b.ready_state)
    b.raised()
    psp.run_for(300_000)
    row = [hold(60)[2] for _ in range(4)]
    claims.check(row == [1, 4, 1, 4], f"four taps: {row}")
    b.load(b.ready_state)
    b.raised()
    psp.run_for(300_000)
    hold(60)
    n = b.rounds()
    b.press(600, 100)
    claims.check(n - b.rounds() == 1, f"with single a press of 0.6 s fires {n - b.rounds()}")


def reloading(b, claims):
    psp = b.psp
    b.load(b.ready_state)
    b.raised()
    for _ in range(3):
        b.press(40, 250)
    n = b.rounds()
    buttons(psp, square=True)
    psp.run_for(250_000)
    buttons(psp, square=False)
    psp.run_for(1_000_000)
    claims.check(b.rounds() == n < 30, f"square for 0.25 s does not reload: {n}, {b.rounds()}")
    b.load(b.ready_state)
    b.raised()
    for _ in range(3):
        b.press(40, 250)
    n, full, again, t = b.rounds(), None, None, 0
    buttons(psp, square=True)
    while t < 3_500_000 and again is None:
        psp.run_for(16_683)
        t += 16_683
        if t > 400_000:
            buttons(psp, square=False)
        if full is None and b.rounds() > n:
            full = t
        if full and t > 1_000_000 and (t // 16_683) % 6 == 0:
            buttons(psp, cross=True)
            psp.run_for(34_000)
            buttons(psp, cross=False)
            t += 34_000
            again = t if b.rounds() < 30 else None
    claims.check(full and 250_000 < full < 400_000, f"held, the magazine is full after {(full or 0) / 1e6:.2f} s")
    claims.check(again and 1_950_000 < again < 2_400_000, f"and can be fired after {(again or 0) / 1e6:.2f} s")
    b.load(b.ready_state)
    b.raised()
    while b.rounds() > 1:
        b.press(40, 100)
    b.press(40, 60)
    claims.check(b.rounds() == 30, f"after the last round the magazine is full at once: {b.rounds()}")


def damage(b, claims, who, path):
    psp = b.psp

    def shot(part, up, patch=(), armour=None, pools=None, shots=1):
        b.load(path)
        b.raised_at = None
        # Up, without hitting anyone.
        b.line_up(who, 60.0)
        b.raised()
        for at, data in patch:
            psp.write(at, data)
        at = b.object(who)
        if armour:
            psp.write(at + ARMOUR + 4 * TORSO, struct.pack("<f", armour))
        if pools:
            psp.write(at + POOLS + 4 * TORSO, struct.pack("<f", pools))
        wanted, left = b.body(who)[:2]
        whole = f32(psp, at + POOLS + 0x18 + 4 * TORSO)
        for _ in range(shots):
            b.line_up(who, 2.5, up)
            b.press(40, 60)
        return wanted, left, whole, b.body(who)

    def case(name, points, shots=1, **how):
        wanted, left, whole, got = shot(TORSO, 0.0, shots=shots, **how)
        for _ in range(shots):
            model(wanted, left, TORSO, points)
        health = max(wanted[TORSO], 0) / whole
        limbs_ok = all(abs(got[0][k] - min(7.0, 7.0 * health)) < 0.02 for k in (1, 2, 4, 5))
        claims.check(abs(got[0][TORSO] - max(wanted[TORSO], 0)) < 0.02 and abs(got[1][TORSO] - left[TORSO]) < 0.02 and abs(got[2] - health) < 1e-3 and limbs_ok,
                     f"{name}: torso {got[0][TORSO]:.2f}, {wanted[TORSO]:.2f} as computed; armour {got[1][TORSO]:.3f}, {left[TORSO]:.3f}; health {got[2]:.3f}")
    case("one hit on the torso", 35)
    case("two", 35, shots=2)
    case("three", 35, shots=3)
    case("with armour 100", 35, armour=100.0)
    case("with armour 100, three", 35, shots=3, armour=100.0)
    case("with 70 points", 35, pools=70.0)
    case("ammunition 200", 17.5, patch=[(b.ammunition + 0x1A8, struct.pack("<H", 200))])
    case("ammunition 800", 70, patch=[(b.ammunition + 0x1A8, struct.pack("<H", 800))])
    case("weapon 1250", 17.5, patch=[(b.p + 8, struct.pack("<H", 1250))])
    case("weapon 5000", 70, patch=[(b.p + 8, struct.pack("<H", 5000))])
    away = None
    for near, far in ((10.0, 800.0), (20.0, 200.0), (40.0, 100.0), (30.0, 80.0)):
        wanted, left, whole, got = shot(TORSO, 0.0, patch=[(b.p + 0x2C, struct.pack("<f", near)), (b.p + 0x28, struct.pack("<f", far))], armour=1e-6)
        lost = wanted[TORSO] - got[0][TORSO]
        distance = math.sqrt(max(near * near + (1 - lost / 35) * (far * far - near * near), 0)) if 0 < lost < 35 else None
        print(f"      effective {near:g}, farthest {far:g}: {lost:.3f} points, so {distance and round(distance, 2)} away; the place is {b.relative(who)[0]:.2f} away")
        away = (away or []) + [distance]
    claims.check(all(away) and max(away[1:]) - min(away[1:]) < 2.5 and abs(np.mean(away) - b.relative(who)[0]) < 6, "one distance explains the loss between the two ranges")
    wanted, left, whole, got = shot(TORSO, 0.0, patch=[(b.p + 0x28, struct.pack("<f", 40.0))])
    claims.check(got[0][TORSO] == wanted[TORSO], "farther than the farthest nothing is hit")
    b.load(path)
    for up in (-3.0, -4.0, -5.0, -6.0, -7.0, -8.0):
        wanted, left, whole, got = shot(4, up)
        part = next((k for k in LEGS if got[0][k] < wanted[k] and got[1][TORSO] == left[TORSO]), None)
        if part:
            break
    if part:
        model(wanted, left, part, 35)
    claims.check(part is not None and abs(got[0][TORSO] - wanted[TORSO]) < 0.02 and got[0][part] == 0 and got[1][TORSO] == left[TORSO], f"a leg, part {part}: torso {got[0][TORSO]:.2f}, {wanted[TORSO]:.2f} as computed")
    kills = 0
    for x in (1.0, 1.75, 2.5, 3.25, 4.0):
        for up in (4.0, 6.0):
            b.load(path)
            b.line_up(who, 60.0)
            b.raised()
            b.line_up(who, x, up)
            b.press(40, 60)
            pools, _, health = b.body(who)
            kills += pools[0] == 0 and health == 0 and pools[TORSO] > 0
    claims.check(kills >= 2, f"hits on the head kill though the torso has points left: {kills} of 10 tries")


def cones(b, claims):
    psp = b.psp
    claims.check(b.cone is not None, "the cone is one place in memory")
    if b.cone is None:
        return

    def rest(patch=(), prone=False):
        b.load(b.ready_state)
        b.raised()
        for at, data in patch:
            psp.write(at, data)
        if prone:
            buttons(psp, triangle=True)
            psp.run_for(80_000)
            buttons(psp, triangle=False)
        psp.run_for(3_000_000)
        before = f32(psp, b.cone)
        b.press(40, 20)
        return round(before, 3), round(f32(psp, b.cone) - before, 4)
    word = u32(psp, b.p + 0xA0)
    claims.check(rest() == (4.4, 0.36), "crouching: 4.4 at rest and 0.36 for a shot: 1.1 x 4 and 0.6 squared")
    claims.check(rest(prone=True)[0] == 2.2, "prone: 2.2, 1.1 x 2")
    claims.check(rest([(b.p + 0xA0, struct.pack("<I", word & ~0xFF00 | 8 << 8))])[0] == 8.8, "second byte made 8: 8.8")
    kick = {v: rest([(b.p + 0xA6, struct.pack("<H", v))])[1] for v in (300, 1000, 3000)}
    claims.check(kick[300] == 0.09 and kick[1000] == 1.0 and abs(kick[3000] - 5.6) < 1e-3, f"the kick is squared, and stops at the third byte, 10: {kick}")
    for name, value in (("10", word), ("20", word & 0xFFFFFF | 20 << 24), ("5", word & 0xFFFFFF | 5 << 24)):
        b.load(b.ready_state)
        psp.write(b.p + 0xA0, struct.pack("<I", value))
        psp.write(b.cone, struct.pack("<2f", 9.0, 0.0))
        psp.run_for(34_000)
        first = f32(psp, b.cone)
        psp.run_for(200_000)
        rate = (first - f32(psp, b.cone)) / 0.2
        claims.check(abs(rate - value / 2 ** 24 // 1) < 1.2, f"fourth byte {name}: it closes by {rate:.1f} a second")
    b.load(b.ready_state)
    b.raised()
    psp.run_for(1_000_000)
    b.press(40, 0)
    t = 40
    while f32(psp, b.cone) > 4.7 and t < 600:
        psp.run_for(8_000)
        t += 8
    claims.check(190 <= t <= 260, f"it begins to close {t} ms after a shot")
    for name, x, y, most in (("going ahead", 0, 1, 15.4), ("turning", 1, 0, 11.0)):
        b.load(b.ready_state)
        psp.run_for(1_500_000)
        stick(psp, x, y)
        row = []
        for _ in range(16):
            psp.run_for(100_000)
            row.append(f32(psp, b.cone))
        stick(psp)
        rate = (row[4] - row[0]) / 0.4
        claims.check(9 < rate < 11 and abs(row[-1] - most) < 0.02, f"{name}: {rate:.2f} a second, at most {row[-1]:.2f}")


def scatter(b, claims):
    """On the ground ahead, whose hits are places in memory."""
    psp = b.psp
    b.load(b.ready_state)
    psp.run_for(200_000)
    buttons(psp, right=True)
    psp.run_for(60_000)
    buttons(psp, right=False)
    psp.run_for(200_000)
    stick(psp, 0, -1)
    psp.run_for(140_000)
    stick(psp)
    psp.run_for(1_000_000)
    b.raised()
    psp.run_for(400_000)
    path = b.where_to / "look.ppst"
    psp.save(path)
    (x0, y0, z0), yaw = game.position(psp), game.yaw(psp)

    def ahead_of(v):
        d = v - np.array([x0, y0, z0])
        return np.stack([d[:, 0] * math.sin(yaw) + d[:, 2] * math.cos(yaw), -d[:, 0] * math.cos(yaw) + d[:, 2] * math.sin(yaw), d[:, 1]], 1)

    def ram():
        return np.frombuffer(psp.read(USER_RAM, 0x1800000), "<f4")

    def setup(base, skip):
        b.load(path)
        psp.run_for(1000 + 16_683 * (skip * 7 % 60))
        psp.write(b.p + 0xA0, struct.pack("<I", 0x0A000000 | 14 << 16 | base << 8))
        psp.write(b.p + 0xA4, struct.pack("<I", 0))
        psp.write(b.cone, struct.pack("<f", base * 1.1))
        psp.run_for(400_000)
    # Where a hit is written: a place ahead of the player that two shots without a cone leave the same.
    setup(0, 0)
    places = []
    for _ in range(2):
        before = ram()
        b.press(40, 30)
        after = ram()
        with np.errstate(all="ignore"):
            v = np.stack([after[:-2], after[1:-1], after[2:]], 1)
            local = ahead_of(v)
            ok = np.any(v != np.stack([before[:-2], before[1:-1], before[2:]], 1), 1) & (local[:, 0] > 25) & (local[:, 0] < 300) & (abs(local[:, 1] - RIGHT) < 1.5) & (abs(local[:, 2]) < 30)
        places.append({int(i): local[i] for i in np.nonzero(ok)[0]})
        psp.run_for(200_000)
    # It keeps them one after the other: one shot's place is soon followed by the next one's, and neither is written by the other shot.
    first, second = places
    pool = next((i for i, at in first.items() if i not in second for k in second if i < k <= i + 0x40 and k not in first and np.allclose(at, second[k], atol=0.1)), None)
    if pool is None:
        claims.check(False, f"the places of hits were not found: {[hex(USER_RAM + 4 * i) for i in first]}")
        return
    start = USER_RAM + 4 * pool - 0x800

    def shots(base, loads):
        out = []
        for k in range(loads):
            setup(base, k)
            for n in range(14):
                before, rounds = np.frombuffer(psp.read(start, 0x2000), "<f4"), b.rounds()
                b.press(40, 50)
                after = np.frombuffer(psp.read(start, 0x2000), "<f4")
                if b.rounds() == rounds:
                    continue
                with np.errstate(all="ignore"):
                    v = np.stack([after[:-2], after[1:-1], after[2:]], 1)
                    local = ahead_of(v)
                    ok = np.any(v != np.stack([before[:-2], before[1:-1], before[2:]], 1), 1) & (local[:, 0] > 25) & (local[:, 0] < 900) & (abs(local[:, 1]) < 60) & (abs(local[:, 2]) < 60)
                if ok.any():
                    out.append(local[np.nonzero(ok)[0][0]])
                psp.run_for(30_000 + 16_683 * (n % 3))
        return np.array(out)
    none = shots(0, 1)
    claims.check(len(none) > 8 and none.std(0).max() < 0.05, f"a cone of 0: {len(none)} shots go to one place, within {none.std(0).max():.3f}")
    middle = none.mean(0)
    for base, loads in ((4, 12), (8, 12)):
        hits = shots(base, loads)
        # From the player, not from the eye.
        off = np.degrees(np.arctan2(hits[:, 1] - middle[1], hits[:, 0])) / (1.1 * base)
        claims.check(len(hits) > 120 and 0.40 < abs(off).max() < 0.56 and 0.16 < off.std() < 0.26,
                     f"a cone of {1.1 * base:.1f}: {len(hits)} shots, to the side at most {abs(off).max():.3f} of it, deviation {off.std():.3f} (evenly by distance from the middle: 0.5 and 0.204)")


def lock(b, claims, enemy, path, hostage, hostage_path):
    psp, m = b.psp, b.mission
    yaw = lambda: math.degrees(game.yaw(psp))

    def face(who, where, degrees, after=None):
        b.load(where)
        b.raised()
        b.line_up(who, RIGHT)
        if after:
            after()
        tx, _, tz = b.place_of(who)
        x, _, z = game.position(psp)
        a = math.atan2(tx - x, tz - z) + math.radians(degrees)
        m.face(x + 100 * math.sin(a), z + 100 * math.cos(a))
        psp.run_for(100_000)

    def turned(who, where, degrees, after=None):
        face(who, where, degrees, after)
        before = yaw()
        buttons(psp, rtrigger=True)
        psp.run_for(450_000)
        out = math.remainder(yaw() - before, 360)
        right = b.relative(who)[1]
        buttons(psp, rtrigger=False)
        return round(out, 1), round(right, 2)
    near = {d: turned(enemy, path, d) for d in (-40, -25, -10, 10, 25, 40)}
    claims.check(all(abs(t + d) < 3 for d, (t, _) in near.items()), f"turns to who is so many degrees aside: {near}")
    claims.check(all(abs(r - RIGHT) < 1 for _, r in near.values()), "and has them to the right by as much as the reticle is")
    far = {d: turned(enemy, path, d) for d in (-48, 48)}
    claims.check(all(t == 0 for t, _ in far.values()), f"but not to 48: {far}")
    face(enemy, path, 25)
    before = yaw()
    buttons(psp, rtrigger=True)
    psp.run_for(140_000)
    half = abs(math.remainder(yaw() - before, 360))
    buttons(psp, rtrigger=False)
    claims.check(5 < half < 22, f"it takes about 0.2 s: {half:.1f} of 25 degrees after 0.14 s")
    claims.check(turned(hostage, hostage_path, 10)[0] == 0, "not to a hostage")

    def killed():
        m.kill(enemy)
        psp.run_for(1_500_000)
    claims.check(turned(enemy, path, 8, killed)[0] == 0, "not to the dead")
    claims.check(turned(enemy, path, 8, lambda: m.set_param(enemy, ASLEEP, 1))[0] == 0, "not to who sleeps")
    distance = b.relative(enemy)[0]
    for limit, locks in ((0.8 * distance, False), (1.4 * distance, True)):
        got = turned(enemy, path, 8, lambda: psp.write(b.p + 0x30, struct.pack("<f", limit)))[0]
        claims.check((got != 0) == locks, f"parameter 30 made {limit:.0f}, with them {distance:.0f} away: {got}")
    for up in (0, 15, 30):
        face(enemy, path, 0)
        buttons(psp, rtrigger=True)
        psp.run_for(400_000)
        x, y, z = game.position(psp)
        psp.write(m.player + 0x18, struct.pack("<3f", x, y + up, z))
        psp.run_for(34_000)
        health = f32(psp, b.object(enemy) + HEALTH)
        b.press(40, 34, rtrigger=True)
        lost = health - f32(psp, b.object(enemy) + HEALTH)
        buttons(psp, rtrigger=False)
        claims.check(lost > 0, f"locked on, a shot from {up} higher hits: {lost:.3f}")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        b = Bench(psp, directory, state, where)
        print("firing", flush=True)
        firing(b, claims)
        print("modes", flush=True)
        modes(b, claims)
        print("reloading", flush=True)
        reloading(b, claims)
        print("the cone", flush=True)
        cones(b, claims)
        print("scatter", flush=True)
        scatter(b, claims)
        hostage = b.facing_one(HOSTAGES, (60,), False, "hostage", False)
        print(f"hits, on index {hostage and hostage[0]}", flush=True)
        if hostage:
            damage(b, claims, *hostage)
        enemy = b.facing_one(ENEMIES, (130, 60), True, "enemy", True)
        print(f"target lock, on index {enemy and enemy[0]}", flush=True)
        if enemy and hostage:
            lock(b, claims, *enemy, *hostage)
        claims.check(hostage is not None and enemy is not None, "there was someone to shoot at")
    return claims.done()


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:2], *(pathlib.Path(a).resolve() for a in sys.argv[2:4])))
