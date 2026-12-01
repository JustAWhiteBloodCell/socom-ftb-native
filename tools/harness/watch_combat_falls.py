#!/usr/bin/env python3
"""Check which clips people fall down dead with (docs/re/weapons.md). Takes an FTB2 ISO, its extracted files, and the start of
the second mission. One enemy, whom one shot kills, is shot from all sides and at all heights.

usage: watch_combat_falls.py ISO DIRECTORY STATE
"""
import collections
import math
import pathlib
import random
import struct
import sys
import tempfile

import watch_gameplay_common as game
from psp import USER_RAM, launch
from watch_combat import ARMOUR, ASLEEP, ENEMIES, HEALTH, LEGS, POOLS, TORSO, Bench
from watch_gameplay_common import Claims, buttons, f32, u32
from watch_gameplay_mission import memory
from watch_gameplay_sight import facing

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_actions import raw  # noqa: E402
from check_animations import clips  # noqa: E402

PLAYED, STEP = 0x200, 0x24  # of a character: where the list of the clips that it plays is
HEAD, LIMB, OTHERS = {374, 375, 376, 377}, 367, {368, 383, 388, 394, 398, 399}
KILLS = 100


def loaded(ram, directory):
    """{address of a clip: its number}"""
    out = {}
    for path in sorted(p for p in directory.rglob("*") if p.suffix.lower() == ".zdb"):
        for entry in raw(path.read_bytes(), b"BONE"):
            for at, words, _ in clips(entry):
                key = struct.pack("<I", words[9])
                found = ram.find(key)
                while found >= 0:
                    begin = found - 0x24
                    if found % 4 == 0 and ram[begin + 0x2C:begin + 0x30] == entry[at + 0x2C:at + 0x30] and ram[begin + 0x58:begin + 0x5C] == entry[at + 0x58:at + 0x5C]:
                        out[USER_RAM + begin] = words[0x58 // 4] & 0x3FF
                    found = ram.find(key, found + 1)
    return out


def main(disc, directory, state):
    claims, rng = Claims(), random.Random(3)
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        bench = Bench(psp, directory, state, where)
        mission = bench.mission
        who, path = bench.facing_one(ENEMIES, (60, 40, 90), False, "enemy", True) or sys.exit("no enemy to shoot at")
        bench.load(path)
        known = loaded(memory(psp), directory)
        seen, angles = collections.defaultdict(collections.Counter), collections.defaultdict(list)
        kills = 0
        for _ in range(6 * KILLS):
            if kills == KILLS:
                break
            bench.load(path)
            character = bench.object(who)
            mission.set_param(who, ASLEEP, 1)
            tx, ty, tz = bench.place_of(who)
            side, away = rng.uniform(0, 2 * math.pi), rng.choice((22, 30, 40))
            x, z = tx + away * math.sin(side), tz + away * math.cos(side)
            y = mission.ground(x, z, ty)
            if y is None or abs(y - ty) > 3 or mission.room(x, z, y) < 5:
                continue
            mission.go(x, z, y, 150_000)
            mission.face(tx, tz)
            psp.run_for(rng.randrange(60_000, 400_000))  # what is chosen at random is another then
            bench.line_up(who, 60.0)
            bench.raised()
            mission.set_param(who, ASLEEP, 0)
            psp.run_for(40_000)
            psp.write(character + POOLS + 4 * TORSO, struct.pack("<f", 3.0))
            psp.write(character + ARMOUR, struct.pack("<6f", *[0] * 6))
            bench.line_up(who, rng.choice((1.0, 1.75, 2.5, 3.25, 4.0)), rng.choice((-8, -6, -4, -2, 0, 2, 4, 5)))
            faced, here = facing(mission, who), game.position(psp)
            # At once, as more shots of the burst change what is left.
            buttons(psp, cross=True)
            for n in range(40):
                psp.run_for(5_000)
                if n == 8:
                    buttons(psp, cross=False)
                if f32(psp, character + HEALTH) <= 0:
                    break
            buttons(psp, cross=False)
            if f32(psp, character + HEALTH) > 0:
                continue
            left = bench.body(who)[0]
            psp.run_for(150_000)
            number = known.get(u32(psp, u32(psp, character + PLAYED)))
            limbs = [k for k in (1, 2, 4, 5) if left[k] == 0]
            part = "torso" if len(limbs) == 4 else "head" if left[0] == 0 else "leg" if limbs and limbs[0] in LEGS else "arm"
            seen[part][number] += 1
            angles[number].append(math.remainder(math.atan2(here[0] - tx, here[2] - tz) - faced, 2 * math.pi))
            kills += 1
        for part, counts in seen.items():
            print(f"      {part}: {dict(counts)}")
        claims.check(kills == KILLS, f"{kills} were killed")
        limbs = seen["leg"] + seen["arm"]
        for what, counts, own in (("the head", seen["head"], HEAD), ("the torso", seen["torso"], OTHERS), ("a limb", limbs, {LIMB})):
            total, mine = sum(counts.values()), sum(n for k, n in counts.items() if k in own)
            claims.check(total > 5 and mine > 0.7 * total and set(counts) <= HEAD | OTHERS | {LIMB}, f"by a hit on {what} {mine} of {total}: {sorted(own)}; the rest of these too")
        claims.check(set(seen["torso"]) >= OTHERS, "all six of the torso's were seen")
        ahead = [n for n in OTHERS if any(abs(a) < math.pi / 2 for a in angles[n])]
        behind = [n for n in OTHERS if any(abs(a) > math.pi / 2 for a in angles[n])]
        claims.check(len(ahead) >= 5 and len(behind) >= 3, f"from the front {sorted(ahead)} and from behind {sorted(behind)}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_combat_falls.py ISO DIRECTORY STATE")
    sys.exit(main(sys.argv[1], *(pathlib.Path(a).resolve() for a in sys.argv[2:])))
