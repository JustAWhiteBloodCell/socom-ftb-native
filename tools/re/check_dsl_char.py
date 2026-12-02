#!/usr/bin/env python3
"""usage: check_dsl_char.py DIRECTORY

R1 of docs/design/mission-dsl.md for CHAR, with the layout of docs/re/characters.md (All of an entry): every entry on the disc is read
into its parts (the head, the tables of characters, gear and records of 10 bytes, each character's vectors' data, the mounts with the
block after them, and the tail) and written anew in the order that all have, with every place worked out again, and must come out byte
for byte. Then the move test: written again with one more word in the first character's weapons, it reads back the same but for that.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_zrdr import entries  # noqa: E402

HEAD = 0x70
TABLES = ((0x24, 0x4D4), (0x38, 0x24), (0x4C, 0x10))  # the place of a table, and the size of its records
# A character's vectors, in the order of their data: begin, end, room, size, its own place.
VECTORS = (0x32C, 0x2C4, 0x340, 0x300, 0x314, 0x2EC, 0x2D8)
DEEP = 0x4B8  # a table of places and records of 14 bytes, its own place at 4CC
ITEM = 0x14
SELF = 0x4D0
LAST = 0x368  # begin, end and room at the end of the character, in all 5,881


class Bad(Exception):
    pass


def u32(data, at):
    if at + 4 > len(data):
        raise Bad(f"a word at {at:X} is outside")
    return struct.unpack_from("<I", data, at)[0]


class Char:
    def __init__(self, e):
        self.head = bytearray(e[:HEAD])
        self.tables = {}
        for at, size in TABLES:
            begin, end, room, total, own = struct.unpack_from("<5I", e, at)
            count = (end - begin) // 4
            if own != at or end != room or total != count * (4 + size):
                raise Bad(f"the table at {at:X}")
            records = []
            for i in range(count):
                if u32(e, begin + 4 * i) != begin + 4 * count + size * i:
                    raise Bad(f"the places of the table at {at:X}")
                records.append(bytearray(e[begin + 4 * count + size * i:begin + 4 * count + size * (i + 1)]))
            self.tables[at] = (begin, records)
        # Each character's data.
        self.data = []
        for record in self.tables[0x24][1]:
            mine = {}
            for field in VECTORS:
                begin, end, room = struct.unpack_from("<3I", record, field)
                mine[field] = (bytes(e[begin:end]), room - end)
            begin, end, room, total = struct.unpack_from("<4I", record, DEEP)
            count = (end - begin) // 4
            if total != count * (4 + ITEM):
                raise Bad("a character's table at 4B8")
            mine[DEEP] = ([bytearray(e[begin + 4 * count + ITEM * i:begin + 4 * count + ITEM * (i + 1)]) for i in range(count)], room - end)
            self.data.append(mine)
        self.mounts = bytes(e[u32(e, 0x60):u32(e, 0x68)])
        self.tail = bytes(e[u32(e, 0x68):u32(e, 0x68) + u32(e, 0x6C)])
        if u32(e, 0x68) + u32(e, 0x6C) != len(e):
            raise Bad("the tail does not reach the end")
        self.original = bytes(e)

    def shape(self):
        """All but the places that are worked out."""
        def masked(record, fields):
            kept = bytearray(record)
            for at, size in fields:
                kept[at:at + size] = bytes(size)
            return bytes(kept)
        character_places = [(f, 20) for f in VECTORS] + [(DEEP, 16), (0x4CC, 4), (SELF, 4), (LAST, 12)]
        return ([masked(r, character_places) for r in self.tables[0x24][1]], [masked(r, [(0x20, 4)]) for r in self.tables[0x38][1]], self.tables[0x4C][1],
                [{k: (v[0] if k != DEEP else [masked(i, [(0x10, 4)]) for i in v[0]], v[1]) for k, v in d.items()} for d in self.data], self.mounts, self.tail)

    def write(self, more=False):
        out = bytearray(self.head)

        def put(at, value):
            struct.pack_into("<I", out, at, value)

        def align(to):
            out.extend(bytes(-len(out) % to))

        def table(at, size):
            begin, records = self.tables[at][0], self.tables[at][1]
            count = len(records)
            start = len(out)
            out.extend(bytes(4 * count))
            places = []
            for i, record in enumerate(records):
                places.append(len(out))
                put(start + 4 * i, len(out))
                out.extend(record)
            struct.pack_into("<5I", out, at, start, start + 4 * count, start + 4 * count, count * (4 + size), at)
            return places

        characters = table(0x24, 0x4D4)
        for index, (place, mine) in enumerate(zip(characters, self.data)):
            for field in VECTORS:
                bytes_, extra = mine[field]
                if more and index == 0 and field == 0x300:
                    bytes_ = bytes_ + b"\0\0\0\0"
                begin = len(out)
                out.extend(bytes_)
                struct.pack_into("<5I", out, place + field, begin, len(out), len(out) + extra, len(out) - begin, place + field)
            items, extra = mine[DEEP]
            begin = len(out)
            out.extend(bytes(4 * len(items)))
            for i, item in enumerate(items):
                put(begin + 4 * i, len(out))
                struct.pack_into("<I", item, 0x10, len(out))
                out.extend(item)
            end = begin + 4 * len(items)
            struct.pack_into("<4I", out, place + DEEP, begin, end, end + extra, len(out) - begin)
            put(place + 0x4CC, place + DEEP)
            put(place + SELF, place)
            struct.pack_into("<3I", out, place + LAST, place + 0x4D4, place + 0x4D4, place + 0x4D4)
        gear = table(0x38, 0x24)
        for place in gear:
            put(place + 0x20, place)
        align(16)
        table(0x4C, 0x10)
        align(16)
        put(0x60, len(out))
        out.extend(self.mounts)
        put(0x68, len(out))
        out.extend(self.tail)
        return bytes(out)


def main():
    counts, failures = collections.Counter(), collections.Counter()
    for path in sorted(p for p in pathlib.Path(sys.argv[1]).rglob("*") if p.suffix.lower() == ".zdb"):
        for name, entry in entries(path.read_bytes(), b"CHAR"):
            counts["entries"] += 1
            try:
                char = Char(entry)
            except (Bad, struct.error) as error:
                failures[f"not read: {error}"] += 1
                continue
            counts["characters"] += len(char.data)
            again = char.write()
            if again != entry:
                first = next((i for i, (a, b) in enumerate(zip(again, entry)) if a != b), min(len(again), len(entry)))
                failures["R1: not the same bytes"] += 1
                if failures["shown"] < 4:
                    failures["shown"] += 1
                    print(f"  {path.parent.name}/{path.name}: differs at {first:X} of {len(entry):X} ({len(again):X}): {again[first:first + 16].hex()} for {entry[first:first + 16].hex()}")
                continue
            counts["R1"] += 1
            if not char.data:
                continue
            try:
                back = Char(char.write(more=True))
            except (Bad, struct.error) as error:
                failures[f"move: not read back: {error}"] += 1
                continue
            grown = back.shape()
            grown[3][0][0x300] = (grown[3][0][0x300][0][:-4], grown[3][0][0x300][1])
            if grown != char.shape():
                failures["move: not the same but for what moved"] += 1
                continue
            counts["moved"] += 1
    print(dict(counts))
    for what, n in failures.most_common():
        if what != "shown":
            print(f"  FAIL {n}: {what}")
    print("R1 and the move test hold for all" if counts["R1"] == counts["entries"] == counts["moved"] else "R1 does not hold")
    return 0 if counts["R1"] == counts["entries"] == counts["moved"] else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main())
