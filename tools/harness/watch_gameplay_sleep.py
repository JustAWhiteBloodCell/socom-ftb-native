#!/usr/bin/env python3
"""Check which characters the game keeps awake (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its extracted files, and the starts
of the second, third and fifth mission. The player is put near random characters; at the routine that decides, the rule is
worked out from memory, and compared with what the routine leaves.
"""
import math
import pathlib
import random
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_enemies import grid
from watch_gameplay_mission import CHARACTERS, Mission

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_ai_grid import cell  # noqa: E402

DECIDES = 0x08A8AC30
RAM, SIZE = 0x08800000, 0x01800000
LIMIT, DISTANCES = 8, ((20, 5, 100), (60, 10, 50), (100, 50, 14), (150, 100, 5), (300, 100, 3))  # radius, height either way, points
KEPT, NEVER, ASLEEP, LOCKED, ALWAYS, ENEMY, COUNTED = 2, 0x100, 0x200, 0x400, 0x800, 0x400000, 0x80000000
NO_CELL = 10
PLACES = 20


class Memory:
    def __init__(self, psp, begin=RAM, size=SIZE):
        self.begin, self.ram = begin, psp.read(begin, size)

    def at(self, address, layout):
        size = struct.calcsize(layout)
        place = address - self.begin
        return struct.unpack(layout, self.ram[place:place + size]) if 0 <= place <= len(self.ram) - size else (0,) * len(struct.unpack(layout, bytes(size)))

    def word(self, address):
        return self.at(address, "<I")[0]


def character(memory, at):
    ai = memory.word(at + 0xD0)
    part = memory.word(memory.word(0x08CB8254) + 8 * memory.at(at + 0x38C, "<H")[0])
    return {"at": at, "position": memory.at(at + 0x18, "<3f"), "flags": memory.word(ai + 0x2D4), "marked": memory.at(ai + 0x114, "B")[0],
            "cell": memory.word(at + 0xF8), "part": (memory.word(part + 0x10) >> 14) & 63 if part else 0,
            "drawn": memory.word(memory.word(at + 0x2C) + 0xC), "cone": memory.at(ai + 0x84, "<10f")}


def characters(memory):
    return [character(memory, memory.word(at)) for at in range(memory.word(CHARACTERS), memory.word(CHARACTERS + 4), 4)]


def inside(a, b, radius, height):
    return (a[0] - b[0]) ** 2 + (a[2] - b[2]) ** 2 < radius * radius and abs(a[1] - b[1]) <= height


def in_cone(position, cone):
    reach, slope, point, scale, *rest = cone
    off = [p - r for p, r in zip(position, rest[:3])]
    along = sum(o * d for o, d in zip(off, rest[3:6]))
    return 0 < along <= reach and sum(o * o for o in off) - along * along <= (along * scale * slope + point) ** 2


def decide(memory, maps, entry, parts=True, limit=LIMIT, again=2):
    """{index: awake} by the rule, or by one with something left out."""
    people, camera, frame = characters(memory), memory.word(0x08D58D80), memory.word(0x08D30608)
    far, seen = memory.at(camera + 0x1B8, "<f")[0], memory.word(camera + 0x238)
    player = next(c for c in people if c["at"] == memory.word(0x08D06218))
    waiting, answer = [], {}
    for index, c in enumerate(people):
        flags = c["flags"]
        if c is player or flags & KEPT or not flags & ENEMY:
            continue
        points = next((n for r, h, n in DISTANCES if inside(c["position"], player["position"], r, h)), 0)
        if inside(c["position"], player["position"], far, 100) and in_cone(c["position"], player["cone"]):
            points += 10
        if not flags & (LOCKED | ASLEEP):
            points += again
        near = inside(c["position"], player["position"], far, far)
        points = points + 1 if near and (not parts or seen >> c["part"] & 1 or c["part"] == player["part"]) else 0
        x, z, level = c["cell"] >> 6 & 0x1FFF, c["cell"] >> 19, c["cell"] & 63
        box_, table = maps[level] if level < len(maps) else (None, None)
        value = cell(entry, table[0], table[1], x, z) if table else None
        if value is None or value >> 10 & 15 == NO_CELL:
            points = 0
        if flags & ALWAYS or c["marked"]:
            points += 1000
        if points and not flags & COUNTED:
            points += 10
        if points == 0 or flags & NEVER or (points < 3 and frame - c["drawn"] not in (0, 1)):
            answer[index] = False
        else:
            waiting.append((-points, -index, index))
    for rank, (_, _, index) in enumerate(sorted(waiting)):
        answer[index] = rank < limit
    for index in answer:
        if people[index]["flags"] & LOCKED:
            answer[index] = not people[index]["flags"] & ASLEEP
    distance = {i: math.dist(people[i]["position"], player["position"]) for i in answer}
    return answer, distance, far


def main(disc, directory, states):
    claims, right, total, awake, crowded = Claims(), {}, 0, 0, 0
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for folder, state in zip(("POPPY_FIELD_SP", "HEROIN_COMPLEX_SP", "AIRPORT_SP"), states):
            psp.load(state)
            stick(psp)
            psp.run_for(300_000)
            mission, rng = Mission(psp, directory, folder), random.Random(9)
            entry, maps = grid(directory, folder)
            good = asked = 0
            for _ in range(PLACES):
                x, y, z = mission.where(rng.randrange(5, max(mission.indices.values()) + 1))
                x, z = x + rng.uniform(-200, 200), z + rng.uniform(-200, 200)
                y = mission.ground(x, z, y)
                if y is None:
                    continue
                for _ in range(2):
                    psp.write(mission.player + 0x18, struct.pack("<3f", x, y + 0.5, z))
                    psp.run_for(100_000)
                mission.heal()
                psp.run_for(rng.choice((100_000, 600_000)))
                psp.run_to(DECIDES)
                back, before = psp.register("ra"), Memory(psp)
                psp.run_to(back)
                after = [not c["flags"] & ASLEEP for c in characters(Memory(psp))]
                rules = {"the rule": {}, "all the parts of the level": {"parts": False}, "no limit": {"limit": 999}, "not favouring who is awake": {"again": 0}}
                for name, options in rules.items():
                    answer, distance, far = decide(before, maps, entry, **options)
                    right[name] = right.get(name, 0) + sum(answer[i] == after[i] for i in answer)
                right["distance"] = right.get("distance", 0) + sum((distance[i] < far) == after[i] for i in answer)
                total += len(answer)
                awake += sum(after[i] for i in answer)
                crowded = max(crowded, sum(after[i] for i in answer))
                good += sum(a == after[i] for i, a in decide(before, maps, entry)[0].items())
                asked += len(answer)
            claims.check(asked > 300 and good == asked, f"{folder}, far distance {far:.0f}: awake or asleep as the rule says for {good} of {asked}")
    claims.check(crowded == LIMIT and awake > 100, f"never more than {LIMIT} are awake ({crowded} at most), of {total} asked {awake} are")
    for name, count in right.items():
        if name != "the rule":
            claims.check(count < right["the rule"], f"control, {name}: {count} of {total}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit("usage: watch_gameplay_sleep.py ISO DIRECTORY SECOND THIRD FIFTH")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), [pathlib.Path(a) for a in sys.argv[3:]]))
