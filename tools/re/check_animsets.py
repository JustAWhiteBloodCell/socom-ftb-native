#!/usr/bin/env python3
"""usage: check_animsets.py DIRECTORY

Check every claim marked confirmed and static in docs/re/animsets.md on the ANMS entry and the BONE entries of FTB2.
"""
import collections
import math
import pathlib
import struct
import sys
import zlib

from check_actions import raw
from check_animations import clips
from check_characters import every_entry, word

# Where the header has each table's place, buckets and nodes; the buckets are 12 bytes, the nodes 16.
USES, ACTIONS, STYLES = 0x18, 0x40, 0x54
KINDS, KIND, RECORD, CHOICE = 14, 16, 16, 8
NONE = 0xFFFF
KIND_OF_CHARACTER, NOTHING = 0x2EC, zlib.crc32(b"test")  # a character's vector of one name; what stands for none


def table(entry, header):
    """{key: value} of one table, and whether it is what it should be."""
    at, buckets, count = struct.unpack_from("<3I", entry, header)
    nodes = at + 12 * buckets
    found = {}
    good = nodes + 16 * count <= len(entry)
    for k in range(count):
        _, _, key, value = struct.unpack_from("<4I", entry, nodes + 16 * k)
        good &= key not in found
        found[key] = value
    return found, good


def record(entry, at):
    """(offset of its styles or 0, clip number, action number, styles)."""
    styles, clip, _, action, _, flags = struct.unpack_from("<IHHHHB", entry, at)
    return styles, clip, action, flags & 0x7F


def choices(entry, at, count):
    """Yields (style, [(clip number, weight)]) of a record's styles."""
    for _ in range(count):
        style, n = entry[at], entry[at + 2]
        at += 4
        yield style, [(c, w) for c, _, w in (struct.unpack_from("<HHf", entry, at + CHOICE * k) for k in range(n))]
        at += CHOICE * n


def numbers(directory):
    """{clip number: [(file, place in it, hash)]}"""
    out = collections.defaultdict(list)
    for path in sorted(directory.rglob("*")):
        if path.suffix.lower() == ".zdb":
            for entry in raw(path.read_bytes(), b"BONE"):
                for place, (_, w, _) in enumerate(clips(entry)):
                    out[w[0x58 // 4] & 0x3FF].append((path.name, place, w[9]))
    return out


def animsets(directory):
    return [e for p in sorted(directory.rglob("*")) if p.suffix.lower() == ".zdb" for e in raw(p.read_bytes(), b"ANMS")]


def uses(entry):
    """{clip number: hashes of the actions it is for}"""
    actions = {number: key for key, number in table(entry, ACTIONS)[0].items()}
    out = collections.defaultdict(set)
    for key, at in table(entry, USES)[0].items():
        styles, clip, _, n = record(entry, at)
        out[clip].add(actions[key >> 16])
        if styles:
            for _, picks in choices(entry, styles, n):
                for c, _ in picks:
                    out[c].add(actions[key >> 16])
    return out


def main():
    directory = pathlib.Path(sys.argv[1])
    seen, bad, totals = collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    by_number = numbers(directory)
    for found in by_number.values():
        claim(len({h for _, _, h in found}) == 1, "clips with the same number have the same hash")
    claim(len({f[0][2] for f in by_number.values()}) == len(by_number), "different numbers, different hashes")
    totals["clip numbers"] = len(by_number)

    for entry in animsets(directory):
        tables = [table(entry, h) for h in (USES, ACTIONS, STYLES)]
        for _, good in tables:
            claim(good, "a table's nodes are in the entry and its keys differ")
        (use, _), (action, _), (style, _) = tables
        claim(len(set(action.values())) == len(action), "actions have different numbers")
        claim(sorted(style.values()) == list(range(len(style))), "styles are numbered from 0")
        begin, end = struct.unpack_from("<2I", entry)
        claim((end - begin) // KIND == KINDS and (end - begin) % KIND == 0, "14 kinds, between the offsets at 00 and 04")
        known, used, lists = set(action.values()), set(), {}
        for key, at in use.items():
            claim(key & 0xFFFF < KINDS and key >> 16 in known, "a use is of a kind and an action")
            claim(0x170 <= at and at + RECORD <= len(entry) and at % RECORD == 0, "a use's record is in the entry")
            styles, clip, own, n = record(entry, at)
            used.add(clip)
            totals["records of another action than their use"] += own != key >> 16
            claim(entry[at + 6:at + 8] == b"\xff\xff" and entry[at + 13] == 0xFF, "a record has no clip's place or file yet")
            claim(bool(styles) or n == 1, "a record without styles says 1")
            if styles:
                found = list(choices(entry, styles, n))
                claim(found[0][0] == 0 and clip in [c for c, _ in found[0][1]], "style 0 comes first and has the record's own clip")
                claim(len({s for s, _ in found}) == n, "a record has a style once")
                lists[styles] = styles
                for index, picks in choices(entry, styles, n):
                    lists[styles] += 4 + CHOICE * len(picks)
                    claim(index in style.values(), "a style has a name")
                    claim(math.isclose(sum(w for _, w in picks), 1, abs_tol=1e-4), "weights add up to 1")
                    used |= {c for c, _ in picks}
        spans = sorted((a, b) for a, b in lists.items())
        claim(all(x[1] == y[0] for x, y in zip(spans, spans[1:])) and spans[-1][1] <= struct.unpack_from("<I", entry, USES)[0],
              "the lists of styles lie end to end, before the first table")
        totals["kinds"] += KINDS
        totals["uses"] += len(use)
        totals["records"] += len(set(use.values()))
        totals["actions"] += len(action)
        totals["styles"] += len(style)
        totals["clip numbers used"] += len(used)
        totals["of them, numbers of clips on the disc"] += len(used & set(by_number))
        totals["actions with the hash of a clip"] += len(set(action) & {f[0][2] for f in by_number.values()})
    kinds = {struct.unpack_from("<I", e, struct.unpack_from("<I", e)[0] + KIND * k)[0] for e in animsets(directory)[:1] for k in range(KINDS)}
    for path in sorted(directory.rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for tag, entry in every_entry(path.read_bytes()):
            if tag != "CHAR":
                continue
            for place in range(word(entry, 0x24), word(entry, 0x28), 4):
                at = word(entry, place) + KIND_OF_CHARACTER
                begin, end = word(entry, at), word(entry, at + 4)
                claim(end - begin == 4 and word(entry, begin) in kinds | {NOTHING}, "a character's 2EC is one name: a kind, or test for none")
                totals["characters of a kind"] += word(entry, begin) in kinds
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen or not totals["uses"] else 0


if __name__ == "__main__":
    sys.exit(main())
