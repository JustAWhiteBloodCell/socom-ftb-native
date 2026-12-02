#!/usr/bin/env python3
"""usage: check_dsl_char.py DIRECTORY

The layout of CHAR entries as far as the mission language's writer has it (docs/re/characters.md, All of an entry): the tables at
24, 38 and 4C, and the vectors of every character, on all CHAR entries of FTB2. Not yet R1: what lies in the vectors' data, and the
order of it, are not all read.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_zrdr import entries  # noqa: E402

TABLES = {0x24: 0x4D4, 0x38: 0x24, 0x4C: 0x10}  # the place of a table, and the size of its records
VECTORS = (0x2C4, 0x2D8, 0x2EC, 0x300, 0x314, 0x32C, 0x340)  # of a character: begin, end, room, size, its own place


def main():
    seen, bad = collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(p for p in pathlib.Path(sys.argv[1]).rglob("*") if p.suffix.lower() == ".zdb"):
        for _, e in entries(path.read_bytes(), b"CHAR"):
            def u32(at):
                return struct.unpack_from("<I", e, at)[0]

            for at, size in TABLES.items():
                begin, end, room, total, own = struct.unpack_from("<5I", e, at)
                count = (end - begin) // 4
                places = [u32(begin + 4 * i) for i in range(count)]
                claim(own == at and end == room and places == [begin + 4 * count + size * i for i in range(count)] and total == count * (4 + size),
                      f"the vector at {at:X} is a table of places, then the records of {size:X} bytes there, and its size counts both")
            begin, end = u32(0x24), u32(0x28)
            for character in (u32(begin + 4 * i) for i in range((end - begin) // 4)):
                for field in VECTORS:
                    b, en, room, total, own = struct.unpack_from("<5I", e, character + field)
                    claim(own == character + field and b <= en <= room <= len(e) and total == en - b,
                          "a character's vectors at 2C4, 2D8, 2EC, 300, 314, 32C and 340: begin, end, room, size, and its own place")
                b, en, room = struct.unpack_from("<3I", e, character + 0x4B8)
                claim(u32(character + 0x4CC) == character + 0x4B8 and b <= en <= room <= len(e),
                      "the vector at 4B8 has its own place at 4CC, a word later than the others")
                claim(u32(character + 0x4D0) == character, "a character's own place is at 4D0")
    for what in seen:
        print(f"{'ok  ' if not bad[what] else 'FAIL'} {seen[what] - bad[what]} of {seen[what]}: {what}")
    return 0 if not any(bad.values()) else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main())
