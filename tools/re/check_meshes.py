#!/usr/bin/env python3
"""usage: check_meshes.py DIRECTORY ftb2|ftb1

Check every claim marked confirmed in docs/re/meshes.md on all objects of the first object table.
"""
import collections
import pathlib
import struct
import sys

from check_parts import entries

BLOCK = 0x140
RET = 0x0B
# Public PSP graphics commands: no-op, addresses, draw, base, vertex format, offset, origin, return.
DRAWING = {0x00, 0x01, 0x02, 0x04, 0x10, 0x12, 0x13, 0x14, RET}


def objects(entry):
    count, = struct.unpack_from("<I", entry, 0)
    for part in struct.unpack_from(f"<{count}I", entry, 8):
        words = struct.unpack_from("<14I", entry, part)
        values = struct.unpack_from(f"<{(words[11] - words[10]) // 4}I", entry, words[10])
        for i, (start, end) in enumerate(zip(values, values[1:] + (words[6],))):
            yield start, end, i == len(values) - 1


def run(data, at):
    """Command codes from at to the first return, or to the end of the object."""
    codes = []
    while at + 4 <= len(data):
        codes.append(data[at + 3])
        at += 4
        if codes[-1] == RET:
            break
    return codes


def up(n):
    return (n + 63) // 64 * 64


def vertex_layout(vtype):
    """(size, position offset, position format, weighted), by the PSP's public vertex format."""
    widths, offset, align = (0, 1, 2, 4), 0, 1

    def add(width, count):
        nonlocal offset, align
        offset = (offset + width - 1) // width * width
        start = offset
        offset += width * count
        align = max(align, width)
        return start

    weight, color = vtype >> 9 & 3, vtype >> 2 & 7
    if weight:
        add(widths[weight], (vtype >> 14 & 7) + 1)
    if vtype & 3:
        add(widths[vtype & 3], 2)
    if color:
        add(4 if color == 7 else 2, 1)
    if vtype >> 5 & 3:
        add(widths[vtype >> 5 & 3], 3)
    position = add(widths[vtype >> 7 & 3], 3) if vtype >> 7 & 3 else 0
    return (offset + align - 1) // align * align, position, vtype >> 7 & 3, bool(weight)


def draw_lists(data, start, count):
    """The commands of count lists, each at the next multiple of 64, and the end of the last."""
    lists, at = [], start
    for _ in range(count):
        commands, at = [], up(at)
        while at + 4 <= len(data):
            commands.append(struct.unpack_from("<I", data, at)[0])
            at += 4
            if commands[-1] >> 24 == RET:
                break
        lists.append(commands)
    return lists, at


def bone_bytes(lists):
    """Before the vertices: one byte per weight of each list, padded to 4."""
    formats = [commands[0] & 0xFFFFFF for commands in lists]
    total = sum((f >> 14 & 7) + 1 for f in formats if f >> 9 & 3)
    return (total + 3) // 4 * 4


def check_vertices(data, low, high, last, box, claim):
    lists, end = draw_lists(data, 0x80 + BLOCK * (low + high), low + high)
    if not claim(all(c and c[0] >> 24 == 0x12 and c[-1] >> 24 == RET and {x >> 24 for x in c} <= DRAWING
                     for c in lists), "one draw list per block, at multiples of 64"):
        return
    bones = data[up(end):]
    base, following = up(end) + bone_bytes(lists), 0
    for commands in lists:
        size, position, form, weighted = vertex_layout(commands[0] & 0xFFFFFF)
        claim(commands[0] & 3 == 2 and commands[0] >> 5 & 3 == 1, "16-bit texture coordinates and 8-bit normals")
        count = sum(c & 0xFFFF for c in commands if c >> 24 == 0x04)
        addresses = [c & 0xFFFFFF for c in commands if c >> 24 == 0x01]
        claim(all(a == 0 for a in addresses) and all(c & 0xFFFFFF == 0 for c in commands if c >> 24 == 0x10),
              "vertex addresses and bases are zero on disc")
        start = following
        following += size * count
        if not claim(form == 3 and base + following <= len(data), "float positions, vertices inside the object"):
            return
        if weighted:
            weights = (commands[0] >> 14 & 7) + 1
            indices, bones = bones[:weights], bones[weights:]
            claim(len(set(indices)) == weights, "the bones of a weighted list are distinct")
            claim(commands[0] >> 9 & 3 == 1 and all(126 <= sum(data[base + start + size * i:][:weights]) <= 130 for i in range(count)),
                  "weights are bytes that add up to about 128")
        points = [struct.unpack_from("<3f", data, base + start + size * i + position) for i in range(count)]
        claim(all(side[0] - 2e-3 - 2e-3 * (side[-1] - side[0]) <= v <= side[-1] + 2e-3 + 2e-3 * (side[-1] - side[0])
                  for point in points for v, side in zip(point, box)), "positions lie in the box")
    # The last object's range runs on to the next table. For the others a wrong stride or count would leave more
    # than padding behind.
    if not last:
        claim(0 <= len(data) - base - following < 64, "not last: vertices end within 64 bytes of the end")


FTB1_BLOCK, FTB1_WEIGHTED = 0x180, 4


def check_ftb1(data, last, box, claim):
    """FTB1: blocks of 180 from 80, each with its draw and vertex format; then the bones of weighted ones; then all vertices."""
    head, start, blocks = struct.unpack_from("<3I", data, 0x70)
    count, flags = blocks & 0xFFFF, blocks >> 16
    claim(start == 0x80, "FTB1: word 74 is 80, where the blocks start")
    if not claim(0 < count and 0x80 + FTB1_BLOCK * count <= head <= len(data), "FTB1: the blocks of word 78's low half end before word 70"):
        return
    draws = [struct.unpack_from("<2I", data, 0x80 + FTB1_BLOCK * i + 0x128) for i in range(count)]
    claim(all(d >> 24 == vertex_layout(v)[0] and d >> 16 & 0xFF in (1, 3, 4) for d, v in draws),
          "FTB1: a block's word 128 is the size of a vertex, a primitive (points, triangles, strips) and a count")
    claim(all(v >> 23 == 0 and v >> 7 & 3 == 3 and v & 3 == 2 and v >> 5 & 3 == 1 for _, v in draws), "FTB1: word 12C is a vertex format: float positions, 16-bit texture, 8-bit normals")
    weighted = [v for _, v in draws if v >> 9 & 3]
    claim(bool(weighted) == bool(flags & FTB1_WEIGHTED) and all(v >> 9 & 3 == 1 for v in weighted), "FTB1: word 78's flag 4 is set when blocks have weights, of bytes")
    bones = sum((v >> 14 & 7) + 1 for v in weighted)
    claim(head - 0x80 - FTB1_BLOCK * count == ((bones + 15) // 16 * 16 if weighted else 0), "FTB1: between the blocks and word 70, a byte for each weight of each block, to 16")
    at = head
    for d, v in draws:
        size, position, form, has_weights = vertex_layout(v)
        n = d & 0xFFFF
        if not claim(at + size * n <= len(data), "FTB1: vertices inside the object"):
            return
        if has_weights:
            w = (v >> 14 & 7) + 1
            claim(all(125 <= sum(data[at + size * i:at + size * i + w]) <= 130 for i in range(n)), "FTB1: weights are bytes that add up to about 128 (125 to 130)")
        points = [struct.unpack_from("<3f", data, at + size * i + position) for i in range(n)]
        claim(all(side[0] - 2e-3 - 2e-3 * (side[-1] - side[0]) <= p <= side[-1] + 2e-3 + 2e-3 * (side[-1] - side[0])
                  for point in points for p, side in zip(point, box)), "FTB1: positions lie in the box")
        at += size * n
    if not last:
        claim(0 <= len(data) - at < 64, "FTB1 not last: vertices end within 64 bytes of the end")


def check(data, disc, last, seen, bad):
    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok
        return ok

    corners = {struct.unpack_from("<3f", data, 0xC + 12 * i) for i in range(8)}
    sides = [sorted({c[axis] for c in corners}) for axis in range(3)]
    size = 1
    for side in sides:
        size *= len(side)
    claim(all(len(s) <= 2 for s in sides) and len(corners) == size, "words C-68 are the corners of a box")
    first = run(data, 0x80)
    claim(first[-1] == RET, "the list at 80 returns")
    if disc == "ftb1":
        check_ftb1(data, last, sides, claim)
        return
    if disc != "ftb2":
        return
    counts, second = struct.unpack_from("<2I", data, 0x70)
    low, high = counts & 0xFFFF, counts >> 16
    claim(struct.unpack_from("<I", data, 0x6C)[0] == 0x80, "word 6C is 80")
    claim((second == 0) == (high == 0), "word 74 is set exactly when the high count is")
    if high:
        claim(second == 0x80 + BLOCK * low, "word 74 follows the first group of blocks")
    start = 0x80 + BLOCK * (low + high)
    if not claim(start < len(data), "the draw list starts inside the object"):
        return
    blocks = [data[0x80 + BLOCK * i + 3] for i in range(low + high)]
    claim(set(blocks) == {0x20}, "each block starts with command 20")
    words = [struct.unpack_from("<80I", data, 0x80 + BLOCK * i) for i in range(low + high)]
    claim(all(w[3] >> 24 == 0x1D and w[5] >> 24 == 0xE7 for w in words), "block words 0C and 14 are the cull and depth write commands")
    claim(all(abs(x) < 1e6 for w in words for x in struct.unpack("<4f", struct.pack("<4I", *w[64:68]))), "block words 100 to 10C are reasonable floats")
    codes = run(data, start)
    claim(codes[0] == 0x12, "the draw list starts with a vertex format")
    claim(codes[-1] == RET and set(codes) <= DRAWING and 0x04 in codes,
          "the draw list holds only drawing commands, with a draw, and returns")
    check_vertices(data, low, high, last, sides, claim)


def main():
    seen, bad, count = collections.Counter(), collections.Counter(), 0
    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() == ".zdb":
            for _, _, entry in entries(path.read_bytes()):
                for start, end, last in objects(entry):
                    count += 1
                    check(entry[start:end], sys.argv[2], last, seen, bad)
    print(f"{count} objects")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    return 1 if sum(bad.values()) or not count else 0


if __name__ == "__main__":
    sys.exit(main())
