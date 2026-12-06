#!/usr/bin/env python3
"""usage: check_effects.py DIRECTORY [FTB1_DIRECTORY]

Check every claim marked confirmed and static in docs/re/effects.md on the WEAP and MATL entries and all particles of FTB2,
and with FTB1_DIRECTORY those of its section "Fireteam Bravo 1" on the first game's WEAP.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_script import BLOCK_HEADER, animations, blocks, commands, locals_of, symbols, u32  # noqa: E402
from check_gameplay_zrdr import entries  # noqa: E402

EMIT, CALL, FIRST = 0x1E, 0x32, 58
SHAPES = (1, 2, 3, 5)
EFFECT = 0x34
BARREL = 0x6B0C6607


def zdbs(directory):
    return [p for p in sorted(pathlib.Path(directory).rglob("*")) if p.suffix.lower() == ".zdb"]


def only(directory, tag):
    for path in zdbs(directory):
        if path.name.upper() == "GLOBAL.ZDB":
            for _, entry in entries(path.read_bytes(), tag):
                return entry
    raise LookupError(tag)


def words(entry, at):
    begin, end = u32(entry, at), u32(entry, at + 4)
    return struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin)


def number(word):
    return struct.unpack("<f", struct.pack("<I", word))[0]


def effect(entry, at):
    low, high = struct.unpack_from("<2H", entry, at + 4)
    return {"range": (low, high), "sort": u32(entry, at + 0x18) & 0x3FF, "script": u32(entry, at + 0x20), "material": u32(entry, at + 0x30)}


def weapon_effects(directory, name):
    entry = only(directory, b"WEAP")
    every = words(entry, 0xB4)
    for at in words(entry, 0x64):
        if u32(entry, at + 0x190) == name:
            return [effect(entry, every[i]) for i in words(entry, u32(entry, at + 0x19C) + 0x40)]
    raise LookupError(hex(name))


def materials(directory):
    entry = only(directory, b"MATL")
    begin = u32(entry, 0x1C)
    return [u32(entry, at) for at in struct.unpack_from(f"<{(begin - 0x28) // 4}I", entry, 0x28)]


def particles(entry):
    """(script's name, its symbols, operands) of each command that sets particles loose, and (script, None, script it calls)."""
    names = symbols(entry)
    for animation in animations(entry):
        own = [names[i] for i in locals_of(entry, animation)]
        name = own[u32(entry, animation) & 0xFF]
        for at, length in blocks(entry, animation):
            for c, op, count, _ in commands(entry, at + BLOCK_HEADER, at + length):
                if op == EMIT:
                    yield name, own, struct.unpack_from(f"<{count - 1}I", entry, c + 4)
                elif op == CALL:
                    yield name, None, own[u32(entry, c + 4) >> 24]


def keys(operands, at, count, size):
    """Lists are at a place in bytes from the start of the command, whose first word is not among the operands."""
    begin = at // 4 - 1
    if at % 4 or begin < FIRST or begin + count * size > len(operands):
        return None
    return [[number(w) for w in operands[begin + size * i:begin + size * (i + 1)]] for i in range(count)]


def emitters(directory, folder):
    """By script, with what those it calls set loose."""
    own, calls = collections.defaultdict(list), collections.defaultdict(set)
    for path in zdbs(directory):
        if path.parent.name != folder:
            continue
        for _, entry in entries(path.read_bytes(), b"ZANM"):
            for name, names, what in particles(entry):
                if names is None:
                    calls[name].add(what)
                else:
                    own[name].append({"texture": names[what[3] & 0xFF], "count": what[2] >> 16})

    def every(name, seen):
        if name in seen:
            return []
        return own.get(name, []) + [e for c in calls.get(name, ()) for e in every(c, seen | {name})]
    return {name: every(name, frozenset()) for name in set(own) | set(calls)}


def ftb1(directory, claim, totals):
    entry = only(directory, b"WEAP")
    every = words(entry, 0xB4)
    totals["FTB1: effects of weapons"] = len(every)
    for at in every:
        claim(u32(entry, at) == at and at + EFFECT <= len(entry), "FTB1: an effect of a weapon has its own offset")
        claim(effect(entry, at)["range"][0] < effect(entry, at)["range"][1], "FTB1: and a range of distances, at 4 and 6")
        totals[f"FTB1: of sort {effect(entry, at)['sort']:x}"] += 1
    weapons = words(entry, 0x64)
    for at in weapons:
        parameters = u32(entry, at + 0x18)
        claim(u32(entry, parameters) == parameters, "FTB1: a weapon's parameters, at 18, have their own offset")
        own = words(entry, parameters + 0x38)
        claim(len(own) > 0 and all(i < len(every) for i in own), "FTB1: a weapon's numbers of effects, at 38 of them, are in the list")
    known = materials(directory)
    struck = [effect(entry, at)["material"] for at in every if effect(entry, at)["material"]]
    totals["FTB1: materials"] = len(known)
    totals["FTB1: effects with a material"] = len(struck)
    totals["FTB1: whose material is in the list"] = sum(m in known for m in struck)
    barrels = [u32(entry, at + 8) for at in words(entry, 0x94) if u32(entry, at + 0x164) == BARREL]
    totals["FTB1: attachments that go to the end of a barrel"] = len(barrels)


def main():
    directory = sys.argv[1]
    seen, bad, totals, wrong = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    entry = only(directory, b"WEAP")
    every = words(entry, 0xB4)
    totals["effects of weapons"] = len(every)
    for at in every:
        claim(u32(entry, at) == at and at + EFFECT <= len(entry), "an effect of a weapon has its own offset")
        claim(effect(entry, at)["range"][0] < effect(entry, at)["range"][1], "and a range of distances, at 4 and 6")
    known = materials(directory)
    claim(len(known) == len(set(known)) == 51, "51 materials, all different")
    scripts = set()
    for path in zdbs(directory):
        for _, z in entries(path.read_bytes(), b"ZANM"):
            names = symbols(z)
            for animation in animations(z):
                scripts.add(names[locals_of(z, animation)[u32(z, animation) & 0xFF]])
            for _, own, w in particles(z):
                if own is None:
                    continue
                totals["commands with particles"] += 1
                claim(w[3] & 0xFF < len(own), "the texture is a symbol of the script")
                claim(w[4] in SHAPES or w[4] == 21, "the shape is 1, 2, 3, 5 or 21")
                totals[f"of shape {w[4]}"] += 1
                if w[4] not in SHAPES:
                    continue
                colors = keys(w, w[51] >> 16, w[3] >> 16 & 0xFF, 5) if w[51] >> 16 else []
                scales = keys(w, w[52] & 0xFFFF, w[3] >> 24, 2) if w[52] & 0xFFFF else []
                if scales is None or any(not 0 <= k[0] <= 1.001 for k in scales):
                    totals["sizes that are read wrongly"] += 1  # of one command in each of 27 levels
                    continue
                for what, found in (("colors", colors), ("sizes", scales)):
                    claim(found is not None and all(0 <= k[0] <= 1.001 for k in found), f"{what} are in the command, and their times are from 0 to 1")
                    totals[f"{what} whose times do not ascend"] += any(a[0] > b[0] for a, b in zip(found or (), (found or ())[1:]))
                if colors:
                    claim(abs(colors[-1][0] - 1) < 0.01, "the last color is at 1")
                    other = keys(w, w[51] >> 16, w[3] >> 16 & 0xFF, 6)
                    wrong["colors of 6 words"] += other is not None and all(a[0] <= b[0] for a, b in zip(other, other[1:])) and abs(other[-1][0] - 1) < 0.01
                if colors or scales:
                    claim(0 < number(w[44]) <= number(w[45]), "a life of more than nothing, the shortest first")
                    claim(number(w[48]) <= number(w[49]), "distances of fading, the least first")
                    totals["sizes not with the least first"] += number(w[40]) > number(w[41])
    for at in every:
        e = effect(entry, at)
        if e["material"]:
            totals["effects with a material"] += 1
            totals["whose material is in the list"] += e["material"] in known
        totals["effects whose script is there"] += e["script"] in scripts
    for at in words(entry, 0x64):
        own = words(entry, u32(entry, at + 0x19C) + 0x40)
        claim(all(i < len(every) for i in own), "a weapon's numbers of effects are in the list")
    if len(sys.argv) == 3:
        ftb1(sys.argv[2], claim, totals)
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        ok = n < seen["the last color is at 1"] // 10
        bad["control"] += not ok
        print(f"  {'ok ' if ok else 'BAD'} control, {what}: {n} of {seen['the last color is at 1']}")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    sys.exit(main())
