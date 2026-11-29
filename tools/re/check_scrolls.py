#!/usr/bin/env python3
"""usage: check_scrolls.py DIRECTORY

Check every claim marked confirmed and static in docs/re/scrolls.md on all parts of FTB2.
"""
import collections
import pathlib
import struct
import sys

from check_meshes import objects
from check_parts import entries

RECORD, TAIL = 24, 64


def scrolls(entry, part):
    """(mesh hash, block, other half, u, v, two words) of each record, and what is left of the table's room."""
    words = struct.unpack_from("<14I", entry, part)
    begin, room = part + words[13], words[6] - part - words[13] - TAIL
    if room < 0 or room % RECORD:
        return None
    return [struct.unpack_from("<I2H2f2I", entry, begin + RECORD * i) for i in range(room // RECORD)]


def main():
    seen, bad, totals = collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for tag, _, entry in entries(path.read_bytes()):
            count, = struct.unpack_from("<I", entry, 0)
            meshes = {}
            for begin, _, _ in objects(entry):
                meshes.setdefault(struct.unpack_from("<I", entry, begin + 8)[0], []).append(begin)
            for part in struct.unpack_from(f"<{count}I", entry, 8):
                found = scrolls(entry, part)
                claim(found is not None, "from word 34 on, whole records and 64 bytes to the second table")
                totals["parts"] += 1
                for name, block, _, u, v, a, b in found or ():
                    totals[f"records in {tag}"] += 1
                    claim(name in meshes, "the hash is word 08 of a mesh of the entry")
                    for mesh in meshes.get(name, ())[:1]:
                        totals["records whose hash names one mesh"] += len(meshes[name]) == 1
                        low, high = struct.unpack_from("<2H", entry, mesh + 0x70)
                        claim(block < low + high, "the block is one of the mesh's")
                    claim(abs(u) < 10 and abs(v) < 10, "speeds are below 10")
                    totals["records that stand still"] += u == v == 0
                    claim((a, b) == (0xFFFFFFFF, 0), "the last words are FFFFFFFF and 0")
                at = part + struct.unpack_from("<I", entry, part + 0x34)[0] + RECORD * len(found or ())
                claim(entry[at:at + RECORD] == bytes(RECORD) or not found, "zeros follow the records")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
