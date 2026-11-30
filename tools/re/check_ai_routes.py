#!/usr/bin/env python3
"""usage: check_ai_routes.py DIRECTORY (the extracted files of FTB2)

Check the patrol routes in AIMm entries, and the orders that name one (docs/re/gameplay-ai.md)."""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
import check_gameplay_script as script  # noqa: E402
from check_gameplay_missions import GROUPS, STRIDES, records  # noqa: E402
from check_gameplay_zrdr import entries  # noqa: E402

ROUTES, ROUTE, POINT = 0x84, 32, 12
NONE = 0xFE00
GOTO, BY_ROUTE = 0x84, 0x20000
BLOCK = 0x1C


def u32(entry, at):
    return struct.unpack_from("<I", entry, at)[0]


def map_offsets(entry):
    top = u32(entry, 0)
    return [u32(entry, top + 0x14 + 4 * i) for i in range(u32(entry, top))]


def routes(entry):
    """(map, number on the map, hash of the name, (x, z) in cells of each point) of an AIMm entry."""
    for number, at in enumerate(map_offsets(entry)):
        begin, end = u32(entry, at + ROUTES), u32(entry, at + ROUTES + 4)
        for k, route in enumerate(range(begin, end, ROUTE)):
            points = []
            for point in range(u32(entry, route + 0x10), u32(entry, route + 0x14), POINT):
                where, part, _ = struct.unpack_from("<3I", entry, point)
                points.append(((where >> 6 & 0x1FFF) + (part & 15) / 10, (where >> 19) + (part >> 4) / 10))
            yield number, k, u32(entry, route), points


def main():
    seen, bad, totals = (collections.Counter() for _ in range(3))

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.upper() != ".ZDB":
            continue
        data, named, numbers = path.read_bytes(), set(), collections.Counter()
        for _, entry in entries(data, b"AIMm"):
            for number, at in enumerate(map_offsets(entry)):
                first, last, again, size = struct.unpack_from("<4I", entry, at + ROUTES)
                claim(first <= last == again <= len(entry) and size == last - first and size % ROUTE == 0, "at 84 of a map a vector of routes of 32 bytes")
                low, high = struct.unpack_from("<3f", entry, 0x50 + 0x20 * number), struct.unpack_from("<3f", entry, 0x5C + 0x20 * number)
                wide, deep = round((high[0] - low[0]) / 10), round((high[2] - low[2]) / 10)
                after = None
                for k, route in enumerate(range(first, last, ROUTE)):
                    name, zero, one, two, begin, end, third, length = struct.unpack_from("<8I", entry, route)
                    totals["routes"] += 1
                    named.add(name)
                    claim((zero, one, two) == (0, 0xFFFFFFFF, 0xFFFFFFFF), "words 4, 8 and C of a route are 0, -1 and -1")
                    claim(end == third <= len(entry) and length == end - begin and length % POINT == 0 and length >= 2 * POINT, "then a vector of two or more points of 12 bytes")
                    claim(after in (None, begin), "its points are right after those of the route before")
                    after = end
                    for point in range(begin, end, POINT):
                        where, part, word = struct.unpack_from("<3I", entry, point)
                        totals["points"] += 1
                        totals["points with another last word"] += word != NONE
                        claim(where & 63 == number and where >> 6 & 0x1FFF < wide and where >> 19 < deep, "a point is a cell of the map")
                        claim(part & 15 <= 10 and part >> 4 <= 10, "and tenths of a cell")
                        claim(word & 0xFF == 0 and word < 0x10000, "its last word has bits 8 to 15 only")
                numbers[number] = (last - first) // ROUTE
        for _, entry in entries(data, b"MSNd"):
            for at in records(entry, GROUPS, STRIDES[GROUPS]):
                for k in range(3):
                    value = u32(entry, at + 0x4C + 4 * k)
                    if value:
                        totals["routes named by groups"] += 1
                        totals["of them not in the mission"] += value not in named
                        totals["the same word of the second slot"] += u32(entry, at + 0x88 + 4 * k) in named
        for _, entry in entries(data, b"ZANM"):
            for animation in script.animations(entry):
                for at, length in script.blocks(entry, animation):
                    for c, number, words, _ in script.commands(entry, at + BLOCK, at + length):
                        flags = u32(entry, c + 0x14) if number == GOTO and words >= 6 else 0
                        if flags & BY_ROUTE and numbers:
                            totals["orders with a route"] += 1
                            claim(flags >> 24 < numbers[flags >> 18 & 63], "flag 20000 of GOTO: a map in bits 18 to 23 and a number of a route of that map in bits 24 to 31")
    claim(totals["of them not in the mission"] < 0.02 * totals["routes named by groups"] and not totals["the same word of the second slot"],
          "nearly all names at 4C to 54 of a group are of routes of the mission, and none of the words of its second slot are")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    print("  " + ", ".join(f"{k} {v}" for k, v in totals.items()))
    return any(bad.values())


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main())
