#!/usr/bin/env python3
"""Measure what is on the player's wheel: the second weapon, grenades and medkits (docs/re/weapons.md). Takes an FTB2 ISO, its
extracted files, and the start of the second mission, POPPY_FIELD_SP.
"""
import math
import pathlib
import struct
import sys
import tempfile

import numpy as np

import watch_gameplay_common as game
from psp import USER_RAM, launch
from watch_combat import ARMOUR, HEALTH, HOSTAGES, POOLS, TORSO, Bench
from watch_gameplay_common import Claims, buttons, f32, u32

# Parameters' offsets in the WEAP entry: of the rifle, the second weapon, the medkit and the grenade.
RIFLE, SECOND, MEDKIT, GRENADE = 0x538C, 0xD368, 0x10E04, 0xF490
FRAGMENT = 98.0
STRONG = 5000.0
THROWS = ((60, 115, 2.5), (500, 143, 3), (900, 169.5, 3), (1300, 200, 4), (2500, 238.7, 3))


class Wheel(Bench):
    def __init__(self, psp, directory, state, where):
        super().__init__(psp, directory, state, where)
        self.load(self.ready_state)
        base = self.p - RIFLE
        ram = np.frombuffer(psp.read(USER_RAM, 0x1800000), "<u4")
        at = lambda offset: [USER_RAM + 4 * int(i) for i in np.nonzero(ram == base + offset)[0]]
        self.seconds = [a + 20 for a in at(SECOND) if u32(psp, a + 20) >> 9 & 0x3F == 8]
        self.calm = self.where_to / "calm.ppst"
        self.raised()
        psp.run_for(400_000)
        psp.save(self.calm)

    def pick(self, button, opened=500, pressed=80):
        psp = self.psp
        buttons(psp, left=True)
        psp.run_for(opened * 1000)
        buttons(psp, left=True, **{button: True})
        psp.run_for(pressed * 1000)
        buttons(psp, left=False, **{button: False})

    def second_rounds(self):
        return u32(self.psp, self.seconds[0]) >> 9 & 0x3F

    def set_body(self, at, torso, armour=0.0):
        self.psp.write(at + POOLS + 4 * TORSO, struct.pack("<f", torso))
        self.psp.write(at + POOLS + 0x18 + 4 * TORSO, struct.pack("<f", torso))
        self.psp.write(at + ARMOUR + 4 * TORSO, struct.pack("<f", armour))
        self.psp.write(at + HEALTH, struct.pack("<f", 1.0))


def second(b, claims):
    psp = b.psp
    claims.check(len(b.seconds) == 1, f"the second weapon is one place in memory, with 8 rounds: {len(b.seconds)}")
    for opened, pressed, works in ((250, 60, False), (350, 20, True), (450, 60, True)):
        b.load(b.calm)
        b.pick("rtrigger", opened, pressed)
        psp.run_for(1_800_000)
        n = b.second_rounds()
        for _ in range(2):
            b.press(60, 1000)
        claims.check((b.second_rounds() < n) == works, f"left for {opened} ms, then R for {pressed}: the second weapon {'fires' if works else 'does not'}")
    for wait, works in ((700, False), (1200, True)):
        b.load(b.calm)
        b.pick("rtrigger")
        psp.run_for(wait * 1000)
        n = b.second_rounds()
        b.press(60, 300)
        claims.check((b.second_rounds() < n) == works, f"{wait} ms after the choice a first press {'fires' if works else 'does not'}")
    b.load(b.calm)
    b.pick("rtrigger")
    psp.run_for(1_500_000)
    path = b.where_to / "second.ppst"
    psp.save(path)
    for wait, works in ((1400, False), (1700, False), (2100, True)):
        b.load(path)
        n = b.second_rounds()
        b.press(60, wait)
        one = n - b.second_rounds()
        b.press(60, 300)
        claims.check(one == 1 and (n - b.second_rounds() == 2) == works, f"{wait} ms after a shot of it the next press {'fires' if works else 'does not'}: {one}, {n - b.second_rounds()}")
    b.load(path)
    n = b.rounds()
    b.pick("ltrigger")
    psp.run_for(1_300_000)
    b.press(60, 300)
    claims.check(b.rounds() < n, "L is the rifle again")


def harmless(b, claims, who, path):
    psp = b.psp
    for distance in (20, 60, 100):
        b.load(path)
        b.pick("rtrigger")
        psp.run_for(1_500_000)
        ahead = b.relative(who)[0] - distance
        (x, y, z), a = game.position(psp), game.yaw(psp)
        psp.write(b.mission.player + 0x18, struct.pack("<3f", x + ahead * math.sin(a), y + 0.3, z + ahead * math.cos(a)))
        psp.run_for(100_000)
        b.line_up(who, 3.0)
        before, n = b.body(who), b.second_rounds()
        for _ in range(2):
            b.press(60, 700)
        fired, after = n - b.second_rounds(), b.body(who)
        claims.check(fired >= 1 and after == before, f"{fired} shots of it from {distance} take nothing: {before[0][TORSO]}, {after[0][TORSO]}")


def medkit(b, claims):
    psp, player = b.psp, b.mission.player
    for chosen in (False, True):
        b.load(b.calm)
        psp.write(player + POOLS, struct.pack("<6f", 20, 5, 5, 70, 5, 5))
        psp.write(player + ARMOUR, struct.pack("<6f", *[3.0] * 6))
        psp.write(player + HEALTH, struct.pack("<f", 70 / 210))
        psp.run_for(300_000)
        if chosen:
            b.pick("square")
        psp.run_for(400_000)
        pools, armour, health = b.body(0)
        if chosen:
            claims.check(health == 1 and abs(pools[TORSO] - 210) < 0.1 and all(abs(a - 3) < 0.01 for a in armour), f"a medkit makes whole at once, but not the armour: {health}, {armour[0]}")
        else:
            claims.check(abs(health - 1 / 3) < 0.01, f"without it nothing heals in 0.7 s: {health:.3f}")


def follow(b, path, hold, seconds):
    """Rows of time after the release, ahead, right and up of the grenade, from where it was thrown."""
    psp = b.psp
    b.load(path)
    (x, y, z), a = game.position(psp), game.yaw(psp)
    local = lambda v: (np.dot(v - [x, y, z], [math.sin(a), 0, math.cos(a)]), np.dot(v - [x, y, z], [-math.cos(a), 0, math.sin(a)]), v[1] - y)
    if b.grenade is None:
        buttons(psp, cross=True)
        psp.run_for(60_000)
        buttons(psp, cross=False)
        found = None
        for ms in (200, 300, 400):
            psp.run_for(100_000 if ms != 200 else 200_000)
            v = np.frombuffer(psp.read(USER_RAM, 0x1800000), "<f4")
            with np.errstate(all="ignore"):
                d = np.stack([v[:-2] - x, v[1:-1] - y, v[2:] - z], 1)
                ahead, right = d[:, 0] * math.sin(a) + d[:, 2] * math.cos(a), -d[:, 0] * math.cos(a) + d[:, 2] * math.sin(a)
                want = 113 * (ms / 1000 - 0.03)
                ok = {int(i) for i in np.nonzero((abs(ahead - want) < 9) & (abs(right - 4.5) < 2.5) & (abs(d[:, 1] - 17.5) < 2))[0]}
            found = ok if found is None else found & ok
        b.grenade = USER_RAM + 4 * min(found) if found else None
        b.load(path)
    if b.grenade is None:
        return np.zeros((0, 4))
    buttons(psp, cross=True)
    psp.run_for(hold * 1000)
    buttons(psp, cross=False)
    rows = []
    for n in range(int(seconds * 60)):
        psp.run_for(16_683)
        rows.append(((n + 1) * 0.016683, *local(np.array(struct.unpack("<3f", psp.read(b.grenade, 12))))))
    return np.array(rows)


def grenades(b, claims):
    psp = b.psp
    b.load(b.calm)
    b.pick("cross")
    psp.run_for(1_500_000)
    path = b.where_to / "grenade.ppst"
    psp.save(path)
    b.grenade = None
    for hold, speed, slack in THROWS:
        r = follow(b, path, hold, 2.4)
        if not len(r):
            claims.check(False, "the grenade was not found in memory")
            return None
        first = next(i for i in range(len(r)) if 0.5 < r[i + 1, 1] - r[i, 1] < 8 and r[i, 1] < 30)
        q = r[first:first + 30]
        t = q[:, 0] - q[0, 0]
        ahead, height = np.polyfit(t, q[:, 1], 1)[0], np.polyfit(t, q[:, 3], 2)
        got, up = math.hypot(ahead, height[1]), math.degrees(math.atan2(height[1], ahead))
        claims.check(abs(got - speed) < slack and abs(2 * height[0] + 98) < 3 and 9.5 < up < 12.5,
                     f"held {hold} ms: {got:.1f} a second, {up:.1f} degrees up, falling by {-2 * height[0]:.1f}")
    r = follow(b, path, 60, 2.4)
    i = next(i for i in range(10, len(r)) if r[i, 3] < 4 and r[i + 1, 3] >= r[i, 3])
    before, after = (r[i - 3] - r[i - 7]) / (r[i - 3, 0] - r[i - 7, 0]), (r[i + 6] - r[i + 2]) / (r[i + 6, 0] - r[i + 2, 0])
    claims.check(0.2 < after[1] / before[1] < 0.35, f"where it lands it goes on at {after[1] / before[1]:.2f} of its speed along the ground, and then lies: {abs(r[-1] - r[-20])[1:].max():.2f}")
    return path


def blasts(b, claims, path):
    """On the player, who is put somewhere beside the grenade once it lies, with much health and no armour."""
    psp, player = b.psp, b.mission.player
    found, times = [], []
    for distance in (6, 12, 18, 25, 35, 45, 60, 80, 100, 106, 114, 125):
        for angle in (0.0, 1.5, -1.5):
            b.load(path)
            for k in range(1, len(b.types)):
                b.psp.write(b.object(k) + POOLS + 4 * TORSO, struct.pack("<f", STRONG))
            (x, y, z), a = game.position(psp), game.yaw(psp)
            buttons(psp, cross=True)
            psp.run_for(60_000)
            buttons(psp, cross=False)
            psp.run_for(2_200_000)
            at = struct.unpack("<3f", psp.read(b.grenade, 12))
            px, pz = at[0] - distance * math.sin(a + angle), at[2] - distance * math.cos(a + angle)
            floor = b.mission.ground(px, pz, at[1] + 6)
            if floor is None or abs(floor - at[1]) > 5:
                continue
            b.set_body(player, STRONG)
            psp.write(player + POOLS, struct.pack("<3f", 1000, 0, 0))
            psp.write(player + POOLS + 16, struct.pack("<2f", 0, 0))
            psp.write(player + ARMOUR, struct.pack("<6f", *[0.0] * 6))
            t = 2_200_000
            while t < 2_800_000:
                psp.write(player + 0x18, struct.pack("<3f", px, floor + 0.3, pz))
                psp.run_for(16_683)
                t += 16_683
                if f32(psp, player + POOLS + 12) != STRONG or f32(psp, player + POOLS) != 1000:
                    times.append(t / 1e6)
                    away = math.dist(at, game.position(psp))
                    break
            else:
                away = math.dist(at, game.position(psp))
            psp.run_for(150_000)
            lost = STRONG - f32(psp, player + POOLS + 12) + 1000 - f32(psp, player + POOLS)
            found.append((round(away, 1), round(lost / (0.55 * FRAGMENT), 2)))
            print(f"      {away:.1f} from it: {lost:.2f} points, {lost / (0.55 * FRAGMENT):.2f} fragments", flush=True)
            break
    claims.check(len(found) >= 8 and all(abs(n - round(n)) < 0.05 for _, n in found), "what the player loses is so many times 53.9, 0.55 of 98")
    claims.check(all(n == 0 for d, n in found if d > 112) and any(d > 112 for d, _ in found), "none beyond 110")
    claims.check(all(n >= 1 for d, n in found if d < 105), "at least one up to there")
    claims.check(min(n for d, n in found if d < 13) > max(n for d, n in found if 40 < d < 105), "more near by")
    claims.check(times and all(2.45 < t < 2.65 for t in times), f"it goes off 2.5 to 2.6 s after it was let go of: {min(times):.2f} to {max(times):.2f}")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        b = Wheel(psp, directory, state, where)
        print("the second weapon", flush=True)
        second(b, claims)
        print("medkits", flush=True)
        medkit(b, claims)
        print("throwing", flush=True)
        thrown = grenades(b, claims)
        if thrown:
            print("going off", flush=True)
            blasts(b, claims, thrown)
        hostage = b.facing_one(HOSTAGES, (60,), False, "hostage", False)
        claims.check(hostage is not None, "there was someone to hit")
        if hostage:
            print("on others", flush=True)
            harmless(b, claims, *hostage)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_combat_wheel.py ISO DIRECTORY STATE")
    sys.exit(main(sys.argv[1], *(pathlib.Path(a).resolve() for a in sys.argv[2:])))
