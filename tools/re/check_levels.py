#!/usr/bin/env python3
"""usage: check_levels.py DIRECTORY

Check every claim marked confirmed in docs/re/levels.md on all ASST and ISLE entries of FTB2.
"""
import collections
import pathlib
import struct
import sys

from check_parts import entries

CELL, PLACEMENT, HEADER = 24, 0x60, 0x40
IDENTITY = (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)


def up16(n):
    return (n + 15) // 16 * 16


def word(entry, at):
    return struct.unpack_from("<I", entry, at)[0] if 0 <= at <= len(entry) - 4 else None


def words(entry, begin, end):
    ok = begin <= end <= len(entry) and (end - begin) % 4 == 0
    return struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin) if ok else ()


def parts(entry):
    """(hash, mesh offsets, second-table offsets, end) of each part that has both."""
    count, = struct.unpack_from("<I", entry, 0)
    offsets = struct.unpack_from(f"<{count}I", entry, 8)
    for at, end in zip(offsets, offsets[1:] + (len(entry),)):
        meshes = words(entry, word(entry, at + 0x28), word(entry, at + 0x2C))
        second = words(entry, word(entry, at + 0x18), word(entry, at + 0x1C))
        yield word(entry, at), set(meshes), second, end


def world(entry, part_hash, second):
    """The world object: the only child of the last second-table object, with the part's hash."""
    if not second:
        return None
    begin, end = word(entry, second[-1] + 0x50), word(entry, second[-1] + 0x54)
    children = words(entry, begin, end) if begin is not None and end is not None else ()
    found = children[0] if len(children) == 1 else None
    return found if found and word(entry, found + 4) == part_hash else None


def regions(entry, at):
    count = word(entry, at + 0x158)
    return [at + x for x in words(entry, at + 0x160, at + 0x160 + 4 * count)]


def cells(entry, region):
    meshes, placements = word(entry, region + 0x24), word(entry, region + 0x28)
    count = ((meshes or placements) - HEADER) // CELL
    return [struct.unpack_from("<12H", entry, region + HEADER + CELL * i) for i in range(count)]


def walk(own, i=0):
    """Cells of a region as they are entered and left: (index, whether it is left). Words 2 to 5 lead to children."""
    yield i, False
    for step in own[i][2:6]:
        if step:
            yield from walk(own, i + step)
    yield i, True


def node_lists(entry, at):
    """(begin, end) words of a node's child and mesh lists."""
    return struct.unpack_from("<2I", entry, at + 0x50), struct.unpack_from("<2I", entry, at + 0x9C)


def tree(entry, at):
    """{node: parent or None} below the world."""
    out, stack = {}, [(n, None) for n in words(entry, *struct.unpack_from("<2I", entry, at + 0x50))]
    while stack:
        node, parent = stack.pop()
        if node in out:
            raise ValueError("a node has two parents")
        out[node] = parent
        stack += [(child, node) for child in words(entry, *node_lists(entry, node)[0])]
    return out


def multiply(a, b):
    return tuple(sum(a[4 * i + k] * b[4 * k + j] for k in range(4)) for i in range(4) for j in range(4))


def composed(entry, nodes, node):
    matrix = IDENTITY
    while node is not None:
        matrix = multiply(matrix, struct.unpack_from("<16f", entry, node + 0x10))
        node = nodes[node]
    return matrix


def main():
    seen, bad, totals = collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for tag, _, entry in entries(path.read_bytes()):
            worlds = [(w, meshes, second, end) for h, meshes, second, end in parts(entry) if (w := world(entry, h, second))]
            totals[f"{tag} entries with a world"] += bool(worlds)
            totals[f"{tag} entries"] += 1
            claim(len(worlds) == (tag == "ISLE"), "exactly one part of every ISLE has a world, and none of an ASST")
            for w, meshes, second, end in worlds:
                claim(struct.unpack_from("<16f", entry, w + 0x10) == IDENTITY, "the world's matrix is the identity")
                children = word(entry, w + 0x50)
                table = regions(entry, w)
                claim(word(entry, w + 0x158) <= word(entry, w + 0x154) == 64, "word 154 is 64 and the region count at most that")
                claim(all(a < b for a, b in zip(table, table[1:])) and all(r % 16 == 0 and w < r < children for r in table),
                      "regions ascend, aligned, between the world and its children")
                listed, placed = [], set()
                for region, following in zip(table, table[1:] + [None]):
                    claim(word(entry, region) & 0xFFFF in (0, 4) and (not following or word(entry, following) & 4 <= word(entry, region) & 4),
                          "the low half of word 00 is 4 in the first regions and 0 in the rest")
                    cell_at, mesh_at, placement_at = struct.unpack_from("<3I", entry, region + 0x20)
                    claim(cell_at == HEADER, "cells start at 40")
                    own = cells(entry, region)
                    meshes_here, placements_here = sum(c[10] & 255 for c in own), sum(c[6] for c in own)
                    after = HEADER + CELL * len(own)
                    claim(mesh_at == (after if meshes_here else 0), "the mesh list follows the cells, or is 0 if empty")
                    after += 4 * meshes_here
                    claim(placement_at == (up16(after) if placements_here else 0), "placements follow, aligned, or are 0")
                    after = up16(after) + PLACEMENT * placements_here
                    if following is not None:
                        claim(region + after == following, "the region ends where the next starts")
                    try:
                        entered = [i for i, left in walk(own) if not left]
                    except (IndexError, RecursionError):
                        entered = []
                    claim(entered == list(range(len(own))), "cell words 2 to 5 make a tree: each cell once, parents first, in file order")
                    claim(all(c[1] == c[9] == 0 for c in own), "cell words 1 and 9 are zero")
                    starts = [0, 0]
                    for c in own:
                        if c[10] & 255:
                            claim(c[0] == starts[0], "a cell's meshes follow the last cell's")
                        if c[6]:
                            claim(c[8] == starts[1], "a cell's placements follow the last cell's")
                        starts[0] += c[10] & 255
                        starts[1] += c[6]
                        claim(bool(c[11] & 0x800) == bool(c[10] & 255), "bit 11 of a cell's last word: it has meshes")
                    here = words(entry, region + mesh_at, region + mesh_at + 4 * meshes_here) if meshes_here else ()
                    claim(set(here) <= meshes, "listed meshes are in the part's first table")
                    listed += here
                    for i in range(placements_here):
                        at = region + placement_at + PLACEMENT * i
                        m = struct.unpack_from("<16f", entry, at)
                        claim((m[3], m[7], m[11], m[15]) == (0, 0, 0, 1), "a placement's last column is 0 0 0 1")
                        # In the game's units: rotations, some of them scaled or mirrored.
                        totals["placements that are pure rotations"] += all(
                            abs(sum(m[4 * a + k] * m[4 * b + k] for k in range(3)) - (a == b)) < 1e-3 for a in range(3) for b in range(3))
                        totals["mirrored placements"] += (m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8])
                                                          + m[2] * (m[4] * m[9] - m[5] * m[8])) < 0
                        claim(entry[at + 0x4C] in (0x01, 0x05, 0x0D, 0x15, 0x1D) and entry[at + 0x47] == 0xFF,
                              "a placement's byte 4C is one of five, and its color's alpha is FF")
                        totals["placements with bit 2 of byte 4C"] += entry[at + 0x4C] >> 2 & 1
                        claim(word(entry, at + 0x40) in meshes, "a placement's mesh is in the part's first table")
                        placed.add(word(entry, at + 0x40))
                        totals["placements"] += 1
                    totals["regions"] += 1
                claim(len(listed) == len(set(listed)), "no mesh is listed twice")
                claim(not placed & set(listed), "no mesh is both listed and placed")
                nodes, on_nodes = tree(entry, w), set()
                claim({n for n in words(entry, *struct.unpack_from("<2I", entry, w + 0x110))} <= {n for n, p in nodes.items() if p is None},
                      "the list at 110 repeats children of the world")
                box = struct.unpack_from("<6f", entry, w + 0xB4)
                for node, parent in nodes.items():
                    claim(w < node < end and node % 16 == 0, "nodes are in the part, aligned")
                    for begin, finish in node_lists(entry, node):
                        claim(begin <= finish <= end and (finish - begin) % 4 == 0, "a node's lists are in the part")
                    m = struct.unpack_from("<16f", entry, node + 0x10)
                    claim((m[3], m[7], m[11], m[15]) == (0, 0, 0, 1), "a node's last column is 0 0 0 1")
                    own = words(entry, *node_lists(entry, node)[1])
                    claim(set(own) <= meshes, "a node's meshes are in the part's first table")
                    on_nodes |= set(own)
                    totals["nodes"] += 1
                    totals["nodes with a mesh"] += bool(own)
                    totals["nodes with two or more meshes"] += len(own) > 1
                    totals["nodes that are hidden"] += not word(entry, node + 0x98) & 1
                    if own:
                        x = composed(entry, nodes, node)[12:15]
                        claim(all(box[k] - 50 <= x[k] <= box[3 + k] + 50 for k in range(3)) or not any(x), "a node with a mesh is in the world's box, or at 0")
                        chain = node
                        while chain is not None and word(entry, chain + 0x98) & 1:
                            chain = nodes[chain]
                        totals["nodes with a mesh, hidden by a flag on the way up"] += chain is not None
                claim(not on_nodes & (placed | set(listed)), "no mesh of a node is listed or placed")
                claim(meshes == on_nodes | placed | set(listed), "every mesh is listed, placed or on a node")
                totals["meshes listed"] += len(listed)
                totals["meshes placed"] += len(placed)
                totals["meshes on nodes"] += len(on_nodes)
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
