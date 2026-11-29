#!/usr/bin/env python3
"""usage: check_gameplay_collision.py DIRECTORY

Check every claim marked confirmed and static in docs/re/gameplay-collision.md on all ISLE entries of FTB2. Each layout
claim is also tried in wrong forms, which must fail.
"""
import collections
import math
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_parts import entries  # noqa: E402

IDENTITY = (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)
HEADER, VERTEX = 0x18, 16


def word(entry, at):
    return struct.unpack_from("<I", entry, at)[0] if 0 <= at <= len(entry) - 4 else 0


def words(entry, at):
    """The list whose begin and end are stored at a place."""
    begin, end = word(entry, at), word(entry, at + 4)
    ok = begin and begin <= end <= len(entry) and (end - begin) % 4 == 0
    return struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin) if ok else ()


def worlds(entry):
    for part in struct.unpack_from(f"<{word(entry, 0)}I", entry, 8):
        second = words(entry, part + 0x18)
        child = words(entry, second[-1] + 0x50) if second else ()
        if len(child) == 1 and word(entry, child[0] + 4) == word(entry, part):
            yield child[0]


def multiply(a, b):
    return tuple(sum(a[4 * i + k] * b[4 * k + j] for k in range(4)) for i in range(4) for j in range(4))


def nodes(entry, root):
    """(node, its matrix in the world) of the world and every node below it."""
    stack, seen = [(root, IDENTITY)], set()
    while stack:
        node, parent = stack.pop()
        if node in seen or node + 0x100 > len(entry):
            continue
        seen.add(node)
        matrix = multiply(struct.unpack_from("<16f", entry, node + 0x10), parent)
        yield node, matrix
        stack += [(child, matrix) for child in words(entry, node + 0x50)]


def corners(entry, polygon):
    count, at = word(entry, polygon + 0xC) >> 2 & 0xFF, word(entry, polygon + 0x14)
    if not 3 <= count <= 64 or at + VERTEX * count > len(entry):
        return None
    return [struct.unpack_from("<3f", entry, at + VERTEX * i) for i in range(count)]


def polygons(entry, root, instances=True):
    """(offset, word 0C, word 10, corners in the world, node, from a prototype?) of everything below a world."""
    for node, matrix in nodes(entry, root):
        sources = [(node, matrix, False)]
        prototype = word(entry, node + 0x88)
        if instances and prototype:
            local = struct.unpack_from("<16f", entry, prototype + 0x10)
            sources += [(q, multiply(m, matrix), True) for q, m in prototype_nodes(entry, prototype, local)]
        for source, m, copied in sources:
            for polygon in words(entry, source + 0x60):
                own = corners(entry, polygon)
                if own:
                    yield (polygon, word(entry, polygon + 0xC), word(entry, polygon + 0x10),
                           [tuple(v[0] * m[j] + v[1] * m[4 + j] + v[2] * m[8 + j] + m[12 + j] for j in range(3)) for v in own],
                           node, copied)


def prototype_nodes(entry, prototype, _local):
    """The prototype's nodes, relative to the node that is an instance of it: its own matrix is not applied."""
    stack = [(prototype, IDENTITY)]
    while stack:
        node, matrix = stack.pop()
        yield node, matrix
        stack += [(child, multiply(struct.unpack_from("<16f", entry, child + 0x10), matrix))
                  for child in words(entry, node + 0x50) if child + 0x100 <= len(entry)]


def normal(corner):
    n = [0.0, 0.0, 0.0]
    for a, b in zip(corner, corner[1:] + corner[:1]):
        for k in range(3):
            n[k] += (a[(k + 1) % 3] - b[(k + 1) % 3]) * (a[(k + 2) % 3] + b[(k + 2) % 3])
    size = math.sqrt(sum(x * x for x in n))
    return tuple(x / size for x in n) if size > 1e-9 else None


def main():
    seen, bad, totals = collections.Counter(), collections.Counter(), collections.Counter()
    materials, levels = collections.Counter(), 0

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    wrong = collections.Counter()
    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for tag, _, entry in entries(path.read_bytes()):
            if tag != "ISLE":
                continue
            for root in worlds(entry):
                levels += 1
                for node, _ in nodes(entry, root):
                    listed = words(entry, node + 0x60)
                    low, high = struct.unpack_from("<3f", entry, node + 0xB4), struct.unpack_from("<3f", entry, node + 0xC0)
                    totals["nodes with polygons"] += bool(listed)
                    for i, polygon in enumerate(listed):
                        count, at = word(entry, polygon + 0xC) >> 2 & 0xFF, word(entry, polygon + 0x14)
                        start = (polygon + HEADER + 15) // 16 * 16
                        claim(polygon % 4 == 0 and at + VERTEX * count <= len(entry), "a polygon and its corners are in the entry")
                        claim(at == start, "word 14 is the next multiple of 16 after the 18-byte header")
                        claim(3 <= count <= 8, "3 to 8 corners")
                        if i + 1 < len(listed):
                            claim(listed[i + 1] == at + VERTEX * count, "the next polygon of the node starts where the corners end")
                            wrong["bits 3-10 as the count"] += listed[i + 1] == at + VERTEX * (word(entry, polygon + 0xC) >> 3 & 0xFF)
                            wrong["12 bytes per corner"] += listed[i + 1] == at + 12 * count
                        own = corners(entry, polygon)
                        if own is None:
                            continue
                        claim(all(struct.unpack_from("<I", entry, at + VERTEX * k + 12)[0] == 0 for k in range(count)),
                              "the fourth word of a corner is zero")
                        totals[f"polygons with {count} corners"] += 1
                        claim(all(low[k] - 0.1 <= v[k] <= high[k] + 0.1 for v in own for k in range(3)),
                              "a polygon's corners, as stored, are in its node's box: lowest B4, highest C0")
                        n = normal(own)
                        totals["polygons without area"] += n is None
                        if n and count > 3:
                            flat = max(abs(sum(n[k] * (v[k] - own[0][k]) for k in range(3))) for v in own)
                            totals["polygons of 4 or more corners"] += 1
                            totals["of those flat within 0.5"] += flat < 0.5
                        materials[word(entry, polygon + 0xC) >> 10 & 63] += 1
                totals["polygons reached through prototypes"] += sum(1 for p in polygons(entry, root) if p[5])
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    chances = seen["the next polygon of the node starts where the corners end"]
    for what, n in wrong.items():
        # Right by accident for some is expected; a control only has to fail for most.
        ok = n < chances // 10
        bad["control"] += not ok
        print(f"  {'ok ' if ok else 'BAD'} control, {what}: {n} of {chances}")
    print(f"  reported: {levels} worlds")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    print("  reported: bits 10-15 of word 0C, most common:", materials.most_common(12))
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_gameplay_collision.py DIRECTORY")
    sys.exit(main())
