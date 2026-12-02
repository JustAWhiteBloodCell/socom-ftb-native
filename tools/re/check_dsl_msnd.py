#!/usr/bin/env python3
"""usage: check_dsl_msnd.py DIRECTORY

R1 of docs/design/mission-dsl.md for MSNd: every entry on the disc is read into its sections, records and vectors and written
anew, with every place and size worked out again and the words nobody knows kept, and must come out byte for byte. Then the
move test: each is written again with one more word in the first vector of each section, read back, and must be the same but
for that. The layout is in docs/re/gameplay-missions.md.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_zrdr import entries  # noqa: E402

HEADER, TABLE, SECTIONS = 0x90, 0x1C, 7
# Per section: the size of a record, and where in it its vectors are; those marked True hold vectors themselves.
RECORDS = {
    0: (0x8C, ((0x30, False), (0x40, False), (0x50, False), (0x60, False))),
    1: (0xA0, ((0x48, False), (0x60, True), (0x84, False))),
    2: (0xF0, ((0x04, False), (0x54, False), (0xBC, False), (0xD8, False))),
    3: (0x44, ((0x10, True),)),
    4: (0x100, ((0x30, False),)),
    5: (0x18, ((0x04, False),)),
    6: (0x38, ((0x04, False), (0x14, False), (0x24, False))),
}
# The order in which a record's vectors have their data, where it is not that of their places: found by trying all.
ORDER = {2: (0xBC, 0x54, 0x04, 0xD8)}


class Bad(Exception):
    pass


def quad(data, at):
    if at + 16 > len(data):
        raise Bad(f"a vector at {at:X} is outside")
    return struct.unpack_from("<4I", data, at)


class Vector:
    """Begin, end, the end again, and the size with all that belongs to it. deep: its words are vectors."""

    def __init__(self, data, at, deep):
        begin, end, again, size = quad(data, at)
        if not (begin <= end == again <= len(data)):
            raise Bad(f"not a vector at {at:X}")
        self.begin = begin
        self.items = [Vector(data, i, False) for i in range(begin, end, 16)] if deep else None
        self.data = bytes(data[begin:end]) if not deep else None
        if size != (end - begin) + sum(i.size for i in self.items or ()):
            raise Bad(f"the size of a vector at {at:X}")
        self.size = size

    def shape(self):
        return (self.data, [i.shape() for i in self.items] if self.items is not None else None)


class Msnd:
    def __init__(self, data):
        if len(data) < HEADER:
            raise Bad("shorter than its header")
        self.head = bytes(data[:TABLE])
        self.after_table = bytes(data[TABLE + 16 * SECTIONS:HEADER])
        self.sections = []
        at = HEADER
        for number in range(SECTIONS):
            begin, end, again, size = quad(data, TABLE + 16 * number)
            record, fields = RECORDS[number]
            if begin != at or end != again or (end - begin) % record or begin + size > len(data):
                raise Bad(f"section {number}")
            records = []
            for place in range(begin, end, record):
                raw = bytearray(data[place:place + record])
                vectors = [Vector(data, place + offset, deep) for offset, deep in fields]
                for offset, _ in fields:
                    raw[offset:offset + 16] = bytes(16)
                records.append((bytes(raw), vectors))
            self.sections.append(records)
            at = begin + size
        if at != len(data):
            raise Bad("the last section does not reach the end")
        self.original = bytes(data)

    def write(self, more=False):
        out = bytearray(self.head) + bytes(16 * SECTIONS) + self.after_table

        def place(vector, holder, extra):
            """Its data at the end; the vector itself at holder. Returns its size."""
            begin = len(out)
            if vector.items is None:
                out.extend(vector.data + extra)
                size = len(out) - begin
                struct.pack_into("<4I", out, holder, begin, len(out), len(out), size)
                return size
            out.extend(bytes(16 * len(vector.items)))
            end = len(out)
            size = end - begin
            for i, item in enumerate(vector.items):
                size += place(item, begin + 16 * i, b"")
            struct.pack_into("<4I", out, holder, begin, end, end, size)
            return size

        for number, records in enumerate(self.sections):
            begin = len(out)
            record_size, fields = RECORDS[number]
            for raw, _ in records:
                out.extend(raw)
            end = len(out)
            # The word more goes into the first vector of words of the section, by place.
            target = next(((i, o) for i, (_, vectors) in enumerate(records) for (o, _), v in zip(fields, vectors) if v.items is None), None) if more else None
            for index, (_, vectors) in enumerate(records):
                by_place = dict(zip((offset for offset, _ in fields), vectors))
                for offset, vector in ((o, by_place[o]) for o in ORDER.get(number, by_place)):
                    place(vector, begin + index * record_size + offset, b"\0\0\0\0" if (index, offset) == target else b"")
            struct.pack_into("<4I", out, TABLE + 16 * number, begin, end, end, len(out) - begin)
        return bytes(out)

    def shape(self, more=False):
        out = []
        for records in self.sections:
            first = more
            kept = []
            for raw, vectors in records:
                shapes = []
                for vector in vectors:
                    data, items = vector.shape()
                    if first and items is None:
                        data, first = data[:-4], False
                    shapes.append((data, items))
                kept.append((raw, shapes))
            out.append(kept)
        return (self.head, self.after_table, out)


def main():
    counts, failures = collections.Counter(), collections.Counter()
    for path in sorted(p for p in pathlib.Path(sys.argv[1]).rglob("*") if p.suffix.lower() == ".zdb"):
        for name, entry in entries(path.read_bytes(), b"MSNd"):
            counts["entries"] += 1
            try:
                msnd = Msnd(entry)
            except (Bad, struct.error) as error:
                failures[f"not read: {error}"] += 1
                continue
            again = msnd.write()
            if again != entry:
                first = next((i for i, (a, b) in enumerate(zip(again, entry)) if a != b), min(len(again), len(entry)))
                failures[f"R1: not the same bytes (first at {first:X} of {len(entry):X})"] += 1
                if failures["shown"] < 3:
                    failures["shown"] += 1
                    print(f"  {path.parent.name}/{path.name} {name}: differs at {first:X}: {again[first:first + 16].hex()} for {entry[first:first + 16].hex()}")
                continue
            counts["R1"] += 1
            try:
                back = Msnd(msnd.write(more=True))
            except (Bad, struct.error) as error:
                failures[f"move: not read back: {error}"] += 1
                continue
            if back.shape(more=True) != msnd.shape():
                failures["move: not the same but for what moved"] += 1
                continue
            counts["moved"] += 1
    print(dict(counts))
    for what, n in failures.most_common():
        if what != "shown":
            print(f"  FAIL {n}: {what}")
    ok = not (set(failures) - {"shown"}) and counts["R1"] == counts["entries"] == counts["moved"]
    print("R1 and the move test hold for all" if ok else "R1 does not hold")
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main())
