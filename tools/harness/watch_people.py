#!/usr/bin/env python3
"""Check docs/re/people.md against who is in the first missions of the running game. Takes an FTB2 ISO, the folder with the states
that the watch_gameplay_* scripts make (mission-stand, mission2, mission3, mission4), and the extracted disc.
"""
import collections
import math
import pathlib
import struct
import sys
import zlib

import watch_gameplay_common as game
from psp import launch

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
import check_gameplay_missions as missions  # noqa: E402
import check_people as people  # noqa: E402
from check_characters import CHARACTER, GEAR, every_entry, list_of, vector, word  # noqa: E402

LIST = 0x08D58910
SIDE, SIDES = 0xD8, {0: 0x40000000, 1: 0xD4000000}
RAM, SIZE = 0x08800000, 0x01800000
FILES = {"mission-stand": "MOUNTAIN_SP/SP.ZDB", "mission2": "POPPY_FIELD_SP/SP.ZDB", "mission3": "HEROIN_COMPLEX_SP/SP.ZDB", "mission4": "VILLA_SP/SP.ZDB"}
TEAMMATE, HAND, HOLSTER_BONE, SECONDARY = zlib.crc32(b"able2"), 0xF708CF93, 0x0EE0BC99, zlib.crc32(b"SECONDARY")


class Memory:
    def __init__(self, psp):
        self.raw = psp.read(RAM, SIZE)

    def word(self, at):
        return struct.unpack_from("<I", self.raw, at - RAM)[0] if RAM <= at <= RAM + SIZE - 4 else 0

    def floats(self, at, count):
        return struct.unpack_from(f"<{count}f", self.raw, at - RAM)

    def nodes(self, node):
        """(name, model, shown, parent's name) of everything under a node"""
        for at in range(self.word(node + 0x50), self.word(node + 0x54), 4):
            child = self.word(at)
            prototype = self.word(child + 0x88)
            yield self.word(child + 4), self.word(prototype + 4) if prototype else 0, self.word(child + 0x98) & 1, self.word(node + 4)
            yield from self.nodes(child)


def check(claims, memory, found, weapons, where):
    mission, chars, maps = people.Mission(found["MSNd"]), found["CHAR"], found["AIMm"]
    listed = people.regions(maps)
    types = {word(chars, c): c for c in vector(chars, 0x24, 4 + CHARACTER)}
    gear = vector(chars, 0x38, 4 + GEAR)
    names = {zlib.crc32(g["name"] + b"_Dyn_%d" % k): (i, k) for i, g in enumerate(mission.groups) for k in range(30)}
    single = {group: kind for group, kind in mission.single.values()}
    begin, end = memory.word(LIST), memory.word(LIST + 4)
    score, control, present = collections.Counter(), collections.Counter(), collections.Counter()
    everyone = []
    for at in range(begin, end, 4):
        character = memory.word(at)
        node = memory.word(character + 0x2C)
        everyone.append((character, node, memory.word(node + 4), memory.word(memory.word(character + 0x650))))
    known = [(c, n, names[h], t) for c, n, h, t in everyone if h in names]
    claims.check(len(known) >= 20, f"{where}: {len(known)} of {len(everyone)} characters are called after a group")
    for character, node, (number, k), kind in known:
        g = mission.groups[number]
        present[number] += 1
    # How many of which kind.
    in_slot = collections.defaultdict(list)
    for character, node, (number, k), kind in known:
        in_slot[number].append((k, kind, character, node))
    for number, members in in_slot.items():
        g = mission.groups[number]
        members.sort()
        if number in single:
            score["type"] += members[0][1] in mission.kinds[single[number]]
            score["types"] += 1
            score["sizes"] += 1
            score["size"] += len(members) == 1
            continue
        options = []
        for slot in g["slots"]:
            if slot is None:
                continue
            for expected in slot["orders"]:
                options.append(len(expected) == len(members) and all(t in mission.kinds[e] for (_, t, *_), e in zip(members, expected)))
        score["sizes"] += 1
        score["size"] += any(options)
        wrong = [len(x) == len(members) and all(t in mission.kinds[(e + 1) % len(mission.kinds)] for (_, t, *_), e in zip(members, x)) for s in g["slots"] if s for x in s["orders"]]
        control["the next kind"] += any(wrong)
    claims.check(score["size"] == score["sizes"], f"{where}: {score['size']} of {score['sizes']} groups are made of the kinds and numbers that one of their slots says")
    claims.check(control["the next kind"] <= score["sizes"] // 3, f"{where}: control, with the kind after it: {control['the next kind']}")
    # Where they stand. The game moves those it has woken.
    cells, centred, turned, eighth, reversed_cells = 0, 0, 0, 0, 0
    heights = 0
    for character, node, (number, k), kind in known:
        g = mission.groups[number]
        region = people.region_of(listed, g["name"])
        box, first = people.box(maps, region), people.origin(region)
        x, y, z = memory.floats(character + 0x18, 3)
        across = ((x - box[0]) / people.CELL, (z - box[2]) / people.CELL)
        if any(abs(a % 1 - 0.5) > 0.01 for a in across):
            continue
        centred += 1
        cell = (math.floor(across[0]) - first[0], math.floor(across[1]) - first[1])
        cells += cell in g["cells"]
        reversed_cells += cell[::-1] in g["cells"]
        back = memory.floats(character + 0x90 + 32, 3)
        yaw = math.atan2(-back[0], -back[2])
        eighth += abs(math.remainder(yaw, math.pi / 4)) < 0.01
        heights += abs(y - g["height"]) < 40
    claims.check(centred >= len(known) - 4 and cells == centred, f"{where}: {cells} of {centred} that are in the middle of a cell are in one of their group's; {len(known) - centred} are not in the middle of one")
    claims.check(reversed_cells < centred * 0.7, f"{where}: control, x and z the other way about: {reversed_cells}")
    claims.check(eighth > centred * 0.8, f"{where}: {eighth} of {centred} look one of eight ways")
    print(f"  reported: {heights} of {centred} are within 40 of their group's height")
    # How many groups.
    right = 0
    for at, (_, groups) in zip(missions.records(found["MSNd"], missions.AREAS, 0x44), mission.areas):
        wanted = sum(word(found["MSNd"], at + 4 * s) & 0xFFFF for s in (1, 2, 3))
        right += sum(g in present for g in groups) == wanted
    claims.check(right == len(mission.areas), f"{where}: {right} of {len(mission.areas)} areas have as many groups as their three counts together")
    # Whose side they are on, where an area is made by one slot only. Bit 25 comes and goes.
    sides = collections.defaultdict(collections.Counter)
    for counts, groups in mission.areas:
        if sum(n > 0 for n in counts) == 1:
            slot = next(i for i, n in enumerate(counts) if n)
            for g in groups:
                for *_, character, _ in in_slot.get(g, ()):
                    sides[slot][memory.word(character + SIDE) & ~0x02000000] += 1
    for slot, found_sides in sides.items():
        claims.check(list(found_sides) == [SIDES[slot]], f"{where}: {sum(found_sides.values())} people of slot {slot + 1} are on side {', '.join(f'{s:08x}' for s in found_sides)}")
    starts = {zlib.crc32(found["MSNv"][a:a + 32].split(b"\0")[0]): word(found["MSNv"], a + 0x13C) for a in range(word(found["MSNv"], 0), word(found["MSNv"], 4), 0x1BC)}
    named = [(memory.word(c + SIDE), starts[h]) for c, _, h, _ in everyone if h in starts]
    claims.check(named and all(side == says | (says >> 31) << 26 for side, says in named), f"{where}: {len(named)} characters of MSNv are on the side it says, friends with 04000000 too")
    claims.check(sum(h in starts for _, _, h, _ in everyone) == len(starts) - 3, f"{where}: all of MSNv are there but for three of the teams")
    sets = [[mission.single[t][0] for t in s if t in mission.single] for s in mission.sets]
    taken = [sum(g in present for g in s) for s in sets if s]
    claims.check(all(t >= 1 for t in taken), f"{where}: of the sets of single people, {taken} of {[len(s) for s in sets if s]} are there")
    # What they wear and hold.
    right = held = holders = pistols = with_pistol = 0
    models = {word(weapons, r + 0x190): (word(weapons, r + 0x1A0), word(weapons, r + 0x1A4)) for r in list_of(weapons, 0x64)}
    for character, node, _, kind in known:
        c = types.get(kind)
        if c is None:
            continue
        nodes = list(memory.nodes(node))
        expected = sorted(word(chars, gear[i] + 0x10) for i in vector(chars, c + 0x32C))
        all_gear = {word(chars, g + 0x10) for g in gear}
        right += expected == sorted(m for _, m, _, _ in nodes if m in all_gear)
        own = [models[h] for h in vector(chars, c + 0x300) if h in models and models[h][0]]
        if own:
            holders += 1
            held += [m for _, m, _, p in nodes if p == HAND and m in {x for x, _ in own}] == [own[0][0]]
            for model, sort in own[1:]:
                if sort == SECONDARY:
                    with_pistol += 1
                    pistols += any(m == model and p == HOLSTER_BONE for _, m, _, p in nodes)
    claims.check(right == len(known), f"{where}: {right} of {len(known)} wear what their type's list has, and nothing else")
    claims.check(held == holders, f"{where}: {held} of {holders} with a weapon hold their first one")
    claims.check(pistols == with_pistol, f"{where}: {pistols} of {with_pistol} with a pistol besides have it at the thigh")
    # The teammate.
    mate = [(c, n) for c, n, h, _ in everyone if h == TEAMMATE]
    third = vector(chars, 0x24, 4 + CHARACTER)[2]
    worn = sorted(m for _, m, _, _ in memory.nodes(mate[0][1]) if m in {word(chars, g + 0x10) for g in gear}) if mate else []
    claims.check(bool(worn) and worn == sorted(word(chars, gear[i] + 0x10) for i in vector(chars, third + 0x32C)), f"{where}: the teammate wears what the third type's list has")
    second = vector(chars, 0x24, 4 + CHARACTER)[1]
    claims.check(worn != sorted(word(chars, gear[i] + 0x10) for i in vector(chars, second + 0x32C)), f"{where}: control, not what the second's has")


def main(disc, states, extracted):
    claims = game.Claims()
    run = next(p for p in extracted.rglob("*") if p.name.upper() == "RUN")
    weapons = next(e for tag, e in every_entry((run / "GLOBAL.ZDB").read_bytes()) if tag == "WEAP")
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for state, file in FILES.items():
            game.start(psp, states / f"{state}.ppst", 100_000)
            found = {}
            for tag, e in every_entry((run / file).read_bytes()):
                found.setdefault(tag, e)
            check(claims, Memory(psp), found, weapons, file.split("/")[0])
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_people.py ISO STATES DIRECTORY")
    sys.exit(main(sys.argv[1], pathlib.Path(sys.argv[2]).resolve(), pathlib.Path(sys.argv[3]).resolve()))
