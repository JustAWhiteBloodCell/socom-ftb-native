#!/usr/bin/env python3
"""usage: check_people.py DIRECTORY

Check every claim marked confirmed and static in docs/re/people.md on all MSNd, AIMm and CHAR entries of FTB2 that go together.
Layout claims are also tried in wrong forms, which must fail.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
import check_gameplay_missions as missions  # noqa: E402
from check_characters import CHARACTER, every_entry, word  # noqa: E402
from check_characters import vector as owned_vector  # noqa: E402

LINEUP, KIND = 5, 6  # sections
LINEUP_SIZE, KIND_SIZE, REGION_SIZE = 0x18, 0x38, 0x20
TAKE, RESTRAIN = 2, 3  # kinds of task
CELL = 10.0


def text(e, at, size):
    return e[at:at + size].split(b"\0")[0]


def orders(parts):
    """Every list of kinds that parts (kind, least, up to that many more) can give."""
    out = [[]]
    for kind, least, more in parts:
        out = [o + [kind] * n for o in out for n in range(least, least + more + 1)]
    return out


class Mission:
    def __init__(self, d):
        # One of the three vectors of a kind is used.
        self.vectors = [[missions.vector(d, at + k) for k in (4, 0x14, 0x24)] for at in missions.records(d, KIND, KIND_SIZE)]
        self.kinds = [[t for v in vectors for t in v or ()] for vectors in self.vectors]
        self.lineups = []
        for at in missions.records(d, LINEUP, LINEUP_SIZE):
            words = missions.vector(d, at + 4)
            self.lineups.append([(k, n & 0xFFFF, n >> 16) for k, n in zip(words[::2], words[1::2])] if words is not None and len(words) % 2 == 0 else None)
        self.groups = []
        for at in missions.records(d, missions.GROUPS, 0x100):
            begin, end = word(d, at + 0x30), word(d, at + 0x34)
            slots = []
            for s in range(0x40, 0x40 + 3 * 0x3C, 0x3C):
                first, more, flags = word(d, at + s), word(d, at + s + 4) & 0xFFFF, word(d, at + s + 0x34)
                number, times = first & 0xFFFF, first >> 16
                slot = {"number": number, "times": times, "lineup": bool(flags & 4), "nobody": bool(flags & 8)}
                if slot["nobody"]:
                    slots.append(None)
                    continue
                known = number < (len(self.lineups) if slot["lineup"] else len(self.kinds))
                parts = (self.lineups[number] or []) * times if slot["lineup"] and known else [(number, times, more)]
                slots.append(slot | {"known": known, "orders": orders(parts) if len(parts) < 8 else [[k for k, n, _ in parts for _ in range(n)]]})
            self.groups.append({
                "name": text(d, at + 4, 16), "slots": slots, "flags": [(word(d, at + s) & 0xFFFF, word(d, at + s + 0x34) >> 3 & 1) for s in range(0x40, 0xF4, 0x3C)],
                "height": struct.unpack_from("<f", d, at + 0xFC)[0],
                "cells": [struct.unpack_from("<2H", d, k) for k in range(begin, end, 4)] if 0 < begin <= end <= len(d) and (end - begin) % 4 == 0 else None})
        self.areas = []
        for at in missions.records(d, missions.AREAS, missions.STRIDES[missions.AREAS]):
            self.areas.append(([word(d, at + 4 * s) & 0xFFFF for s in (1, 2, 3)], [g for s in missions.nested(d, at + 0x10) for g in s]))
        self.single = {}  # by task: a group and a kind
        for number, at in enumerate(missions.records(d, missions.TASKS, 0xF0)):
            if word(d, at + 0x78) & 31 in (TAKE, RESTRAIN):
                self.single[number] = (word(d, at + 0x50) & 0xFFFF, word(d, at + 0x14) & 0xFFFF)
        self.sets = [s for o in missions.objectives(d) for s in o[5]]


def regions(e):
    """(number, (across x, across z), flags, name) of all maps, or None if an offset is out of place"""
    top, out = word(e, 0), []
    maps = (word(e, 0x2C) - word(e, 0x28)) // 0x20
    if word(e, 0x28) != 0x48 or word(e, top) != maps:
        return None
    for m in range(maps):
        at = word(e, top + 0x14 + 4 * m) + 0x50
        begin, end, room, size = (word(e, at + 4 * k) for k in range(4))
        if not begin <= end == room <= len(e) or size != end - begin or size % REGION_SIZE:
            return None
        for r in range(begin, end, REGION_SIZE):
            across = word(e, r + 4)
            out.append((word(e, r), (across & 0xFFFF, across >> 16), word(e, r + 8), text(e, r + 0x10, 16), m))
    return out


def region_of(listed, name):
    """The last of the name, which a mission can have twice."""
    found = [r for r in listed if r[3] == name]
    return found[-1] if found else None


def box(e, region):
    return struct.unpack_from("<6f", e, 0x50 + 0x20 * (region[0] & 63))


def origin(region):
    return region[0] >> 6 & 0x1FFF, region[0] >> 19


def main():
    run = next(p for p in pathlib.Path(sys.argv[1]).rglob("*") if p.name.upper() == "RUN")
    seen, bad, wrong, totals = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(p for p in run.rglob("*") if p.suffix.lower() == ".zdb"):
        found = {}
        for tag, e in every_entry(path.read_bytes()):
            found.setdefault(tag, e)
        if not {"MSNd", "AIMm", "CHAR"} <= found.keys():
            continue
        d, e, chars = found["MSNd"], found["AIMm"], found["CHAR"]
        totals["missions and other games"] += 1
        mission = Mission(d)
        types = {word(chars, c) for c in owned_vector(chars, 0x24, 4 + CHARACTER)}
        listed = regions(e)
        claim(listed is not None, "word 0 leads to the number of maps and, at 14, an offset for each; at 50 from there is a vector of regions of 20 bytes")
        if listed is None:
            continue
        claim(all(r[3].isascii() and r[0] & 63 == r[4] for r in listed), "a region's number has its map in the low 6 bits, and its name is text")
        totals["regions"] += len(listed)
        for at in missions.records(d, KIND, KIND_SIZE):
            claim(None not in [missions.vector(d, at + k) for k in (4, 0x14, 0x24)], "section 6: 38 bytes, a name and three vectors")
        for at in missions.records(d, KIND, 0x24):
            wrong["section 6 as 24 bytes"] += missions.vector(d, at + 4) is not None and word(d, at + 4) != 0
        for vectors in mission.vectors:
            claim(any(vectors), "one of them or more has names")
            if path.stem.upper() in ("SP", "SP1", "SP2"):
                claim(sum(bool(v) for v in vectors) == 1, "in a mission for one player just one has")
        for k in mission.kinds:
            claim(bool(k) and all(t in types for t in k), "and they are of the file's characters")
        totals["kinds"] += len(mission.kinds)
        for l in mission.lineups:
            claim(bool(l) and all(k < len(mission.kinds) and n + m > 0 for k, n, m in l), "section 5: 18 bytes, a name and a vector of pairs of a kind and an amount")
        totals["line-ups"] += len(mission.lineups)
        for g in mission.groups:
            totals["groups"] += 1
            totals["groups without cells"] += not g["cells"]
            for slot, (number, nobody) in zip(g["slots"], g["flags"]):
                claim((number == 0xFFFF) == bool(nobody), "a slot's number is FFFF exactly if bit 3 of its flags is set")
                if slot is not None:
                    claim(slot["known"] and slot["times"] > 0, "else it is one of the line-ups if bit 2 is set, or of the kinds, once or more")
                    wrong["bit 2 the other way about"] += number >= len(mission.kinds if slot["lineup"] else mission.lineups)
            named = region_of(listed, g["name"])
            if named is None:
                totals["groups without a region of their name"] += 1
                continue
            first = next(r for r in listed if r[3] == g["name"])
            if first is not named:
                totals["groups with two regions of their name"] += 1
                wrong["the first region of the name does not hold the cells"] += not all(x < first[1][0] and z < first[1][1] for x, z in g["cells"] or ())
            claim(all(x < named[1][0] and z < named[1][1] for x, z in g["cells"] or ()), "the cells are in the last region of the group's name")
            wrong["z before x"] += not all(x < named[1][1] and z < named[1][0] for x, z in g["cells"] or ())
            low, high = box(e, named)[1], box(e, named)[4]
            totals["groups with cells whose height is not in their map's box"] += bool(g["cells"]) and not low - 1 <= g["height"] <= high + 1
        for counts, listed_groups in mission.areas:
            claim(0 < sum(counts) <= len(listed_groups) and all(g < len(mission.groups) for g in listed_groups), "the three counts of an area are together at most the number of its groups")
            totals["areas with a second count"] += counts[1] > 0
            totals["areas with a third count"] += counts[2] > 0
        in_areas = [g for _, gs in mission.areas for g in gs]
        totals["groups in two areas"] += len(in_areas) - len(set(in_areas))
        for number, (group, kind) in mission.single.items():
            totals["tasks with one person"] += 1
            claim(group < len(mission.groups) and kind < len(mission.kinds), "a task of kind 2 or 3 has a group at 50 and a kind at 14")
        unused = len(set(range(len(mission.groups))) - set(in_areas) - {g for g, _ in mission.single.values()})
        claim(unused == 0, "every group is in an area or a task")
        totals["groups in an area and a task"] += len(set(in_areas) & {g for g, _ in mission.single.values()})
        in_sets = [t for s in mission.sets for t in s]
        claim(set(mission.single) <= set(in_sets), "and is in a set of an objective")
        totals["sets with single tasks"] += sum(any(t in mission.single for t in s) for s in mission.sets)
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        print(f"  control, {what}: {n}")
    for what, n in totals.items():
        print(f"  {n} {what}")
    return 1 if any(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
