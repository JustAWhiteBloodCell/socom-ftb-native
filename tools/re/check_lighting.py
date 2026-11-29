#!/usr/bin/env python3
"""usage: check_lighting.py DIRECTORY

Check every claim marked confirmed and static in docs/re/lighting.md and fog.md on all UNIV entries of FTB2.
"""
import collections
import math
import pathlib
import struct
import sys


def universes(data):
    base, = struct.unpack_from("<I", data, 0x10)
    for i in range(struct.unpack_from("<I", data, 0xC4)[0]):
        at = 0xC8 + i * 0x58
        if data[at + 64:at + 68] == b"UNIV":
            offset, size = struct.unpack_from("<2I", data, at + 72)
            yield data[base + offset:base + offset + size]


def fog_of(entry):
    """(color, start, end, far, end again) of an entry."""
    at, = struct.unpack_from("<I", entry, 0x180)
    end, far, start, again = struct.unpack_from("<4f", entry, at + 0x1AC)
    return struct.unpack_from("<3f", entry, at + 0x160), start, end, far, again


def main():
    seen, bad, distinct = collections.Counter(), collections.Counter(), set()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for entry in universes(path.read_bytes()):
            claim(struct.unpack_from("<2I", entry) == (0, 0x40), "words 0 and 4 are 0 and 40")
            vectors = [struct.unpack_from("<4f", entry, 0x40 + 16 * i) for i in range(7)]
            claim(all(v[3] == 0 for v in vectors), "seven vectors of three floats and a zero from 40 on")
            claim(all(0 < math.hypot(*v[:3]) < 1e4 for v in vectors[:3]), "the first three are directions, not zero")
            colors = (vectors[3], vectors[4], vectors[6])  # the third light's is never used, and nonsense in one entry
            claim(all(0 <= x <= 1 and abs(x * 255 - round(x * 255)) < 0.02 for v in colors for x in v[:3]), "70, 80 and A0 are colors, whole 255ths from 0 to 1")
            color, start, end, far, again = fog_of(entry)
            claim(all(0 <= c <= 1 and abs(c * 255 - round(c * 255)) < 0.02 for c in color), "the fog color is whole 255ths from 0 to 1")
            claim(0 <= start < end <= far and end == again, "fog starts before it ends, no farther than what is seen")
            distinct.add(entry[0x40:0xB0])
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    print(f"  reported: {len(distinct)} different")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
