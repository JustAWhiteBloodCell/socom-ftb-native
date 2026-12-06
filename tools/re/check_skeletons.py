#!/usr/bin/env python3
"""usage: check_skeletons.py DIRECTORY [ftb2|ftb1]

Check every claim marked confirmed and static in docs/re/skeletons.md on all weighted meshes of FTB2, or of FTB1, whose bone bytes
lie after its blocks (docs/re/ftb1.md).
"""
import collections
import pathlib
import struct
import sys

from check_meshes import BLOCK, draw_lists, objects, up
from check_parts import entries


def offsets(entry, at):
    begin, end = struct.unpack_from("<2I", entry, at)
    ok = begin <= end <= len(entry) and (end - begin) % 4 == 0
    return struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin) if ok else ()


def skeletons(entry):
    """{mesh: its nodes in file order as (offset, index of the parent or None)} of every second-table object's children."""
    out = {}
    count, = struct.unpack_from("<I", entry, 0)
    for part in struct.unpack_from(f"<{count}I", entry, 8):
        for top in offsets(entry, part + 0x18):
            for node in offsets(entry, top + 0x50) if top + 0xD4 <= len(entry) else ():
                if node + 0xD4 > len(entry):
                    continue
                for mesh in offsets(entry, node + 0x9C):
                    nodes, stack = [], [(node, None)]
                    while stack:
                        at, parent = stack.pop()
                        nodes.append((at, parent))
                        stack += [(c, len(nodes) - 1) for c in reversed(offsets(entry, at + 0x50))]
                    out.setdefault(mesh, []).append(nodes)
    return out


def bones(data):
    """The bone lists of a mesh's weighted draw lists, and whether all are weighted."""
    counts, = struct.unpack_from("<I", data, 0x70)
    total = (counts & 0xFFFF) + (counts >> 16)
    lists, end = draw_lists(data, 0x80 + BLOCK * total, total)
    at, out = up(end), []
    for commands in lists:
        n = (commands[0] >> 14 & 7) + 1 if commands[0] >> 9 & 3 else 0
        out.append(data[at:at + n])
        at += n
    return out


def bones_ftb1(data):
    """FTB1: after its blocks of 180, a byte for each weight of each block, in the blocks' order."""
    blocks, = struct.unpack_from("<I", data, 0x78)
    count = blocks & 0xFFFF
    at, out = 0x80 + 0x180 * count, []
    for i in range(count):
        form, = struct.unpack_from("<I", data, 0x80 + 0x180 * i + 0x12C)
        n = (form >> 14 & 7) + 1 if form >> 9 & 3 else 0
        out.append(data[at:at + n])
        at += n
    return out


def number(entry, at):
    """A node's bone number: word D4 leads to a word whose high half is 2 and low half the number. None if not."""
    record, = struct.unpack_from("<I", entry, at + 0xD4)
    if not 0 < record <= len(entry) - 4:
        return None
    word, = struct.unpack_from("<I", entry, record)
    return word & 0xFFFF if word >> 16 == 2 else None


def main():
    lists = bones_ftb1 if sys.argv[2:3] == ["ftb1"] else bones
    seen, bad, totals = collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for _, _, entry in entries(path.read_bytes()):
            found = None
            for begin, end, _ in objects(entry):
                own = lists(entry[begin:end])
                if not any(own):
                    continue
                found = skeletons(entry) if found is None else found
                totals["weighted meshes"] += 1
                claim(len(found.get(begin, ())) == 1, "a weighted mesh has one skeleton: a child of a second-table object")
                for nodes in found.get(begin, ())[:1]:
                    # The first node has the mesh, the second is the root, the rest are bones.
                    claim(max(max(b) for b in own if b) < len(nodes) - 2, "every bone byte is less than the count of bones")
                    claim(all(parent == 0 for _, parent in nodes[1:2]) and all(p for _, p in nodes[2:]), "all bones are below one root")
                    claim(not any(offsets(entry, at + 0x9C) for at, _ in nodes[1:]), "bones have no meshes")
                    for at, _ in nodes:
                        m = struct.unpack_from("<16f", entry, at + 0x10)
                        claim(all(abs(sum(m[4 * a + k] * m[4 * b + k] for k in range(3)) - (a == b)) < 1e-3 for a in range(3) for b in range(3))
                              and (m[3], m[7], m[11], m[15]) == (0, 0, 0, 1), "a bone's matrix is a rotation and a position")
                    numbers = [number(entry, at) for at, _ in nodes]
                    claim(numbers[0] is None and numbers[1] is None, "the first two nodes have no bone number")
                    claim(sorted(n for n in numbers[2:] if n is not None) == list(range(len(nodes) - 2)),
                          "word D4 of each bone leads to 2 << 16 and its number: 0 to the count less one, once each")
                    totals["skeletons whose numbers are not in file order"] += numbers[2:] != list(range(len(nodes) - 2))
                    totals[f"skeletons of {len(nodes) - 2} bones"] += 1
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
