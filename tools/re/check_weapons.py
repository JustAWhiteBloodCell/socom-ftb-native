#!/usr/bin/env python3
"""usage: check_weapons.py DIRECTORY

Check every claim marked confirmed and static in docs/re/weapons.md on the WEAP entry and all CHAR entries of FTB2. Layout claims
are also tried in wrong forms, which must fail.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_characters import CHARACTER, every_entry, vector, word  # noqa: E402

NAMES = {"pools": 0x40C, "armour": 0x424, "pools again": 0x43C, "armour again": 0x454}
RIFLE = 0x2F8542C7
SCOPE = 0xF7FB9763  # a class of attachments


def words(e, at):
    begin, end = word(e, at), word(e, at + 4)
    return struct.unpack_from(f"<{(end - begin) // 4}I", e, begin) if begin <= end <= len(e) and (end - begin) % 4 == 0 else ()


def number(e, at):
    return struct.unpack_from("<f", e, at)[0]


def main():
    seen, bad, totals, wrong = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for tag, e in every_entry(path.read_bytes()):
            if tag == "WEAP":
                totals["WEAP entries"] += 1
                weapons, ammunition = words(e, 0x64), words(e, 0x74)
                totals["weapons"] += len(weapons)
                totals["kinds of ammunition"] += len(ammunition)
                for r in ammunition:
                    claim(word(e, r + 0x194) == r and r + 0x1D8 <= len(e), "ammunition is 1D8 bytes and has its own offset at 194")
                for r in weapons:
                    p = word(e, r + 0x19C)
                    claim(word(e, r + 0x194) == r and word(e, p) == p, "a weapon has the offset of its parameters at 19C, which start with their own")
                    claim(word(e, p + 4) < len(ammunition), "parameter 04 is the number of a kind of ammunition")
                    wrong["parameter 04 is the number of one of 4 kinds"] += word(e, p + 4) >= 4
                    rounds, magazines, four = word(e, p + 0x10) >> 15, word(e, p + 0x10) & 0x7FFF, word(e, p + 0x14) >> 15
                    if rounds > 1 and number(e, p + 0x28) > 0 and word(e, p + 0x18) & 0xFFFF:
                        totals["weapons that shoot"] += 1
                        claim(0 < rounds <= 100 and 0 < magazines <= 600, "parameter 10 has rounds over magazines")
                        claim(four % rounds == 0, "the upper part of parameter 14 is a multiple of the rounds")
                        low, high, lock = number(e, p + 0x2C), number(e, p + 0x28), number(e, p + 0x30)
                        claim(0 < low <= high <= 1000, "the effective range at 2C is at most the farthest at 28")
                        cones = [word(e, p + at) for at in (0x78, 0xA0, 0xC8)]
                        if 0 < lock:
                            parts = [(c >> 8 & 0xFF, c >> 16 & 0xFF, c >> 24) for c in cones]
                            claim(parts[0][0] >= parts[1][0] >= parts[2][0], "the base of a cone does not get larger from standing to crouching to prone")
                            totals["bases over the most"] += sum(a > b for a, b, _ in parts)
                            wrong["the bytes of a cone the other way: base"] += not parts[0][2] >= parts[0][0]
                magnified = {}
                for at in words(e, 0x54):
                    claim(word(e, at) == at and 1 < number(e, at + 8) <= 16, "a magnification is its own offset, a name, and 1.01 to 16 times")
                    magnified[word(e, at + 4)] = number(e, at + 8)
                totals["magnifications"] += len(magnified)
                for at in words(e, 0x94):
                    steps = words(e, at + 0x1C4) if word(e, at + 0x1A0) == SCOPE else ()
                    if word(e, at + 0x1A0) == SCOPE:
                        totals[f"scopes of {', '.join(f'{magnified.get(n, 0):g}' for n in steps)}"] += 1
                        claim(0 < len(steps) <= 3 and all(n in magnified for n in steps), "an attachment of the class of scopes has the names of one to three magnifications at 1C4")
                        claim(all(magnified[a] < magnified[b] for a, b in zip(steps, steps[1:])), "from less to more")
                    wrong["the list of scopes in other attachments"] += word(e, at + 0x1A0) != SCOPE and not all(n in magnified for n in words(e, at + 0x1C4) or (0,))
                for r in weapons:
                    p = word(e, r + 0x19C)
                    if word(e, p + 0x10) >> 15 > 1 and number(e, p + 0x28) > 0 and word(e, p + 0x18) & 0xFFFF:
                        for at in (0x80, 0xA8, 0xD0):
                            least, more = word(e, p + at) & 0xFF, word(e, p + at) >> 8 & 0xFF
                            claim(0 < more < least <= 3 and number(e, p + at + 4) in (3, 5) and number(e, p + at + 8) == 30 or not any((least, more, number(e, p + at + 4), number(e, p + at + 8))),
                                  "two kicks at 80, A8 and D0, then two rates, 3 or 5 and 30, or no kick and no rates")
                if RIFLE in [word(e, r + 0x190) for r in weapons]:
                    r = next(r for r in weapons if word(e, r + 0x190) == RIFLE)
                    p = word(e, r + 0x19C)
                    claim((word(e, p + 8) & 0xFFFF, word(e, p + 0x10), word(e, p + 0x18) & 0xFFFF, number(e, p + 0x28), number(e, p + 0x2C), number(e, p + 0x30), word(e, p + 4)) ==
                          (2500, 30 << 15 | 10, 74, 800.0, 450.0, 400.0, 7), "the rifle of the live measurements has the numbers they use")
            elif tag == "CHAR":
                types = vector(e, 0x24, CHARACTER + 4)
                claim(types is not None, "a CHAR entry has its vector of characters")
                for at in types or ():
                    totals["characters"] += 1
                    values = {k: struct.unpack_from("<6f", e, at + v) for k, v in NAMES.items()}
                    claim(all(0 <= x <= 10000 for x in values["pools"] + values["armour"]), "six numbers of health at 40C and six of armour at 424, 0 to 10000")
                    claim(values["pools"][3] > 0, "the fourth of health is above 0")
                    totals["health again at 43C"] += values["pools"] == values["pools again"]
                    claim(all(a[1] == a[2] and a[4] == a[5] for a in values.values()), "the second and third are the same, and the fifth and sixth")
                    wrong["the first and second are the same"] += values["pools"][0] != values["pools"][1]
                    wrong["the numbers one word on"] += values["pools"] != struct.unpack_from("<6f", e, at + 0x410)
                    totals[f"torso {values['pools'][3]:g}, head {values['pools'][0]:g}, limbs {values['pools'][1]:g}, armour {values['armour'][3]:g}"] += 1
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        print(f"  control, {what}: {n}")
    for what, n in totals.items():
        print(f"  {n} {what}")
    return 1 if any(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
