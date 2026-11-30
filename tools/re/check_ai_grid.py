#!/usr/bin/env python3
"""usage: check_ai_grid.py DIRECTORY (the extracted files of FTB2)

Check the grids of cells in AIMi entries (docs/re/gameplay-ai.md)."""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
from check_gameplay_zrdr import entries  # noqa: E402

CELL, ROW, MAP_HEADER = 4, 12, 0x30
LAYERS, ROWS, LAYER_CELLS = 0x110, 0x150, 0x64  # offsets of vectors: in a map, in a map, in a layer
BLOCKED = 0xFF


def maps(entry):
    """(offset, end, box, width, depth, cells) of each map of an AIMi entry."""
    count, = struct.unpack_from("<I", entry, 0)
    offsets = [o for o in struct.unpack_from("<12I", entry, 12)[:count] if o]
    for i, at in enumerate(offsets):
        end = offsets[i + 1] if i + 1 < len(offsets) else len(entry)
        yield at, end, struct.unpack_from("<6f", entry, at), *struct.unpack_from("<2I", entry, at + 24), struct.unpack_from("<I", entry, at + 0x30 + 0x40)[0]


def rows(entry, at, end, width, depth, cells, row=ROW):
    """The rows of a map: [(first x, end x, index of the first cell)], and where the cells begin; or None."""
    table, = struct.unpack_from("<I", entry, at + ROWS)
    layers, = struct.unpack_from("<I", entry, at + LAYERS)
    if table + row * (depth - 1) + 12 > end or layers + 4 > end:
        return None
    layer, = struct.unpack_from("<I", entry, layers)
    if layer + LAYER_CELLS + 8 > end:
        return None
    start, last = struct.unpack_from("<2I", entry, layer + LAYER_CELLS)
    found = []
    for i in range(depth):
        spans, first, _ = struct.unpack_from("<3I", entry, table + row * i)
        found.append((spans & 0xFFFF, spans >> 16, first))
    if last - start == CELL * cells and last <= end and all(a <= b <= width for a, b, _ in found) and found[-1][2] + found[-1][1] - found[-1][0] == cells \
            and found[0][2] == 0 and all(f[2] + f[1] - f[0] == g[2] for f, g in zip(found, found[1:])):
        return found, start
    return None


def cell(entry, found, start, x, z):
    """The word of a cell, or None where it has none."""
    first, last, index = found[z]
    return struct.unpack_from("<I", entry, start + CELL * (index + x - first))[0] if first <= x < last else None


def main():
    seen, bad, totals, low, wrong = (collections.Counter() for _ in range(5))

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.upper() != ".ZDB":
            continue
        for _, entry in entries(path.read_bytes(), b"AIMi"):
            totals["AIMi entries"] += 1
            for at, end, box, width, depth, cells in maps(entry):
                totals["maps"] += 1
                claim(abs((box[3] - box[0]) / 10 - width) < 0.01 and abs((box[5] - box[2]) / 10 - depth) < 0.01, "a map's box is width and depth cells of 10 units")
                table = rows(entry, at, end, width, depth, cells)
                wrong["rows read as 8 bytes"] += rows(entry, at, end, width, depth, cells, 8) is not None
                wrong["the number of cells one more"] += rows(entry, at, end, width, depth, cells + 1) is not None
                claim(table is not None, "a layer with cells, and a row table: spans in the width, indices that add up to the number of cells")
                claim(cells <= width * depth, "no more cells than the box has")
                if table is None:
                    continue
                found, start = table
                claim(start > at + MAP_HEADER, "the cells begin after the map's header")
                totals["cells"] += cells
                totals["maps with every cell"] += cells == width * depth
                for i in range(cells):
                    value = struct.unpack_from("<I", entry, start + CELL * i)[0]
                    low[value & 0xFF == BLOCKED] += 1
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        bad[what] += n > seen["no more cells than the box has"] // 10
        print(f"  {'BAD' if bad[what] else 'ok '} control, {what}: {n} of {seen['no more cells than the box has']}")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    print(f"  reported: {low[True]} cells with a low byte of FF, {low[False]} others")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_ai_grid.py DIRECTORY")
    sys.exit(main())
