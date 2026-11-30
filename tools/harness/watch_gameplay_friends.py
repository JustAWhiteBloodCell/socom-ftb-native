#!/usr/bin/env python3
"""Check what docs/re/gameplay-ai.md and people.md say of friends, in the mission that has some, VILLAGE_SP1.

Takes an FTB2 ISO, its extracted files, and the start of that mission. A friend and an enemy are put before each other, the
player behind the friend and the teammate far away. Nothing is done to either but that.
"""
import collections
import math
import pathlib
import random
import struct
import sys
import zlib

from psp import launch
from watch_gameplay_common import Claims, start, stick, u32

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
import check_people as people  # noqa: E402
from check_characters import CHARACTER, every_entry, vector, word  # noqa: E402

CHARACTERS, SIDE, HEALTH, PLACE, AI, FLAGS, ASLEEP = 0x08D58910, 0xD8, 0xA48, 0x18, 0xD0, 0x2D4, 0x200
ARMED, CIVILIAN = 0x5846D17C, 0xFD7044E7
BOTH, ENEMY, FRIEND, CLEARED = 0xD4000000, 0x40000000, 0x84000000, 0x40000000
FRIENDS, ENEMIES = (b"Rebel_IntroA", b"Rebel_IntroB"), (b"Para_IntroA",)
NEAR, FAR = (40, 70), (130, 160, 190, 220, 260, 320)


def main(disc, directory, state):
    claims, rng = Claims(), random.Random(1)
    path = next(p for p in directory.rglob("SP1.ZDB") if p.parent.name == "VILLAGE_SP1")
    found = {t: e for t, e in every_entry(path.read_bytes()) if t in ("MSNd", "CHAR")}
    mission, chars = people.Mission(found["MSNd"]), found["CHAR"]
    sorts = {word(chars, c): word(chars, word(chars, c + 0x2EC)) for c in vector(chars, 0x24, 4 + CHARACTER)}
    area = {g: counts for counts, groups in mission.areas for g in groups}
    names = {zlib.crc32(g["name"] + b"_Dyn_%d" % k): (i, k) for i, g in enumerate(mission.groups) for k in range(30)}
    with launch(disc, stopped=True) as psp:
        def floats(at, n=1):
            return struct.unpack(f"<{n}f", psp.read(at, 4 * n))

        def put(character, place):
            for _ in range(3):
                psp.write(character + PLACE, struct.pack("<3f", *place))
                psp.run_for(40_000)

        psp.run_for(1_000_000)
        start(psp, state, 100_000)
        stick(psp)
        begin, end = u32(psp, CHARACTERS), u32(psp, CHARACTERS + 4)
        listed = struct.unpack(f"<{(end - begin) // 4}I", psp.read(begin, end - begin))
        who, sides = {}, collections.defaultdict(collections.Counter)
        for c in listed:
            named = names.get(u32(psp, u32(psp, c + 0x2C) + 4))
            if named is None or named[0] not in area:
                continue
            who[mission.groups[named[0]]["name"], named[1]] = c
            counts = area[named[0]]
            if sum(n > 0 for n in counts) == 1:
                slot = next(i for i, n in enumerate(counts) if n)
                sides[slot, sorts.get(u32(psp, u32(psp, c + 0x650)))][u32(psp, c + SIDE)] += 1
        for key, seen in sorted(sides.items(), key=str):
            print("  ", key[0], f"{key[1] or 0:08X}", {f"{s:08X}": n for s, n in seen.items()})
        claims.check(set(sides[2, ARMED]) == {FRIEND}, f"armed people of the third count have 84000000, all {sum(sides[2, ARMED].values())}")
        claims.check(set(sides[2, CIVILIAN]) == {FRIEND | ENEMY}, f"and civilians of it C4000000, all {sum(sides[2, CIVILIAN].values())}")
        claims.check(sides[1, CIVILIAN] and all(s & ~CLEARED == BOTH & ~CLEARED for s in sides[1, CIVILIAN]), f"civilians of the second D4000000, where no script has cleared a bit: {sum(sides[1, CIVILIAN].values())}")

        friend, other, enemy = who[FRIENDS[0], 0], who[FRIENDS[1], 0], who[ENEMIES[0], 0]

        def duel(distance, seconds):
            """(where the enemy really is, changes of (friend, enemy))"""
            angle = rng.uniform(0, 2 * math.pi)
            start(psp, state, 100_000)
            put(other, (757, 55, 500))
            x, y, z = floats(friend + PLACE, 3)
            dx, dz = math.sin(angle), math.cos(angle)
            put(listed[0], (x - 25 * dx, y + 4, z - 25 * dz))
            put(listed[1], (1317, -15, 788))
            psp.run_for(500_000)
            put(enemy, (x + distance * dx, y + 6, z + distance * dz))
            off = math.dist(floats(friend + PLACE, 3), floats(enemy + PLACE, 3))
            last, out = (1.0, 1.0), []
            for _ in range(int(seconds * 20)):
                psp.run_for(50_000)
                for c in listed[:2]:
                    psp.write(c + HEALTH, struct.pack("<f", 1.0))
                now = tuple(floats(c + HEALTH)[0] for c in (friend, enemy))
                if now != last:
                    out.append(now)
                    last = now
                if 0 in now:
                    break
            return off, out

        losses = collections.Counter()
        won = collections.Counter()
        tries = []
        for i in range(24):
            distance = NEAR[i % len(NEAR)]
            off, changes = duel(distance, 10)
            # Where it cannot stand, the game does not take it there.
            if abs(off - distance) > 15:
                continue
            tries.append(bool(changes))
            last = (1.0, 1.0)
            for now in changes:
                for before, after in zip(last, now):
                    if before != after:
                        losses[round(before - after, 2)] += 1
                last = now
            won["friend" if last[1] == 0 else "enemy" if last[0] == 0 else "neither"] += 1
        fights = sum(tries)
        claims.check(len(tries) >= 8 and fights >= 0.6 * len(tries), f"put before each other at 40 and 70, they shoot in {fights} of {len(tries)}")
        claims.check(set(losses) <= {0.5, 1.0} and losses[0.5] >= 10, f"a hit takes half: {dict(losses)}")
        claims.check(won["friend"] >= 2 and won["enemy"] >= 2, f"either wins: {dict(won)}")
        # No claim: how far they see is not settled.
        for distance in FAR:
            far = [changes for _ in range(8) for off, changes in [duel(distance, 10)] if abs(off - distance) <= 15]
            print(f"   at {distance} they shoot in {sum(map(bool, far))} of {len(far)}")

        # Friends and civilians sleep and wake as enemies do.
        start(psp, state, 100_000)
        there = who[b"RebelRun2", 0], who[b"Victim", 0]
        sleeping = lambda: [bool(u32(psp, u32(psp, c + AI) + FLAGS) & ASLEEP) for c in there]  # noqa: E731
        before = sleeping()
        x, y, z = floats(there[1] + PLACE, 3)
        put(listed[0], (x + 12, y + 3, z))
        psp.run_for(2_000_000)
        claims.check(before == [True, True] and sleeping() == [False, False], "a friend and a civilian sleep far from the player, and wake near")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_friends.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
