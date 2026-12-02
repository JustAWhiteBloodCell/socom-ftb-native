#!/usr/bin/env python3
"""usage: check_dsl_aimm.py DIRECTORY

R1 of docs/design/mission-dsl.md for AIMm: every entry on the disc is read into its parts (header, list of maps, a record per
map and the data of all vectors), which must use up every byte, and written anew with every place and size worked out again
and all other words kept; it must come out byte for byte. Then the move test: written again with a word more in the first
vector after the tree, read back, it must be the same but for that. The layout is in docs/re/gameplay-ai.md and ui-hud.md, and what
these checks add in docs/design/mission-dsl.md, section 3.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_zrdr import entries  # noqa: E402

HEADER = 0x48
HEADER_VECTORS = (0x18, 0x28, 0x38)  # 8-byte items (unknown), the boxes of the maps, and 24 bytes of each (unknown)
RECORD = 0x168
RECORD_VECTORS = (0x20, 0x30, 0x40, 0x50, 0x64, 0x84, 0x94, 0xC4, 0xD4)
# Vectors whose items hold a vector: the record's field, the size of an item, and where in it.
INNER = {0x84: (0x20, 0x10), 0xC4: (0x18, 0x00)}


class Bad(Exception):
    pass


def u32(data, at):
    if at + 4 > len(data):
        raise Bad(f"a word at {at:X} is outside")
    return struct.unpack_from("<I", data, at)[0]


class Aimm:
    """Parts in the order of the entry. A part is (bytes, references); a reference is (place in the part, kind, the part it is to):
    a vector (begin, end, end, size) or a place (one word)."""

    def __init__(self, data):
        if len(data) < HEADER or u32(data, 0x28) != HEADER:
            raise Bad("not of the form with maps at 48")
        self.parts = {}  # by where it begins
        refs = collections.defaultdict(list)

        def vector(holder, at, item=None):
            begin, end, again, size = (u32(data, at + 4 * i) for i in range(4))
            if not (begin <= end == again <= len(data)) or size != end - begin:
                raise Bad(f"not a vector at {at:X}")
            if end > begin:
                self.parts.setdefault(begin, end)
                if self.parts[begin] != end:
                    raise Bad(f"two vectors of {begin:X} end apart")
                refs[holder].append((at - holder, "vector", begin))
                if item is not None:
                    stride, inner = item
                    if (end - begin) % stride:
                        raise Bad(f"items of a vector at {at:X}")
                    for i in range(begin, end, stride):
                        vector(begin, i + inner)
            else:
                refs[holder].append((at - holder, "empty", begin))

        self.parts[0] = HEADER
        for at in HEADER_VECTORS:
            vector(0, at)
        top = u32(data, 0)
        count = (u32(data, 0x2C) - HEADER) // 0x20
        self.parts[top] = top + 0x14 + 4 * count
        refs[0].append((0, "place", top))
        if u32(data, top) != count:
            raise Bad("the number of maps")
        vector(top, top + 4)
        for i in range(count):
            record = u32(data, top + 0x14 + 4 * i)
            refs[top].append((0x14 + 4 * i, "place", record))
            self.parts[record] = record + RECORD
            for field in RECORD_VECTORS:
                vector(record, record + field, INNER.get(field))
        # A tree whose place is in word 4 lies between the header's data and the list of maps. It is kept whole and where it is,
        # with all before it: none of its words could be a place after it, where things move, and nothing but word 4 points into it.
        self.fixed = None
        tree = u32(data, 4)
        if tree:
            if not (HEADER <= tree < top) or any(b < top and e > tree and b != tree for b, e in self.parts.items()):
                raise Bad("the tree is not before the list of maps")
            self.parts[tree] = top
            refs[0].append((4, "place", tree))
            self.fixed = tree
            for i in range(tree, top - 3, 4):
                value = u32(data, i)
                if top < value < len(data) and value % 4 == 0:
                    raise Bad(f"a word of the tree at {i:X} could be a place after it, which moves")
        # The parts must use up the entry.
        at = 0
        self.order = sorted(self.parts)
        for begin in self.order:
            if begin != at:
                raise Bad(f"{begin - at:+d} bytes at {at:X} that nothing holds" if begin > at else f"parts overlap at {begin:X}")
            at = self.parts[begin]
        if at != len(data):
            raise Bad(f"{len(data) - at} bytes at the end that nothing holds")
        self.bytes = {b: bytes(data[b:self.parts[b]]) for b in self.order}
        self.refs = refs

    def write(self, more=False):
        """more: a word added to the first part that a vector holds."""
        grown = self._grown() if more else None
        out, new = bytearray(), {}
        for begin in self.order:
            new[begin] = len(out)
            out += self.bytes[begin] + (b"\0\0\0\0" if begin == grown else b"")
        ends = {b: new[b] + len(self.bytes[b]) + (4 if b == grown else 0) for b in self.order}
        # Where an empty vector begins is kept relative to the part after which it lies.
        for holder, refs in self.refs.items():
            for offset, kind, to in refs:
                at = new[holder] + offset
                if kind == "place":
                    struct.pack_into("<I", out, at, new[to])
                elif kind == "vector":
                    struct.pack_into("<4I", out, at, new[to], ends[to], ends[to], ends[to] - new[to])
                else:
                    before = max((b for b in self.order if b <= to), default=0)
                    place = new[before] + (to - before) + (4 if before == grown and to > before else 0)
                    struct.pack_into("<4I", out, at, place, place, place, 0)
        return bytes(out)

    def _grown(self):
        """The first part that a vector holds after the tree, which stays where it is when this grows."""
        after = self.fixed or 0
        return next((b for b in self.order if b > after and any(kind == "vector" and to == b for refs in self.refs.values() for _, kind, to in refs)), None)

    def shape(self, more=False):
        """The parts without the words that were worked out, and without the word that was added."""
        grown = self._grown() if more else None
        out = []
        for begin in self.order:
            kept = bytearray(self.bytes[begin][:len(self.bytes[begin]) - (4 if begin == grown else 0)])
            for offset, kind, _ in self.refs.get(begin, ()):
                kept[offset:offset + (4 if kind == "place" else 16)] = bytes(4 if kind == "place" else 16)
            out.append(bytes(kept))
        return out


def main():
    counts, failures = collections.Counter(), collections.Counter()
    for path in sorted(p for p in pathlib.Path(sys.argv[1]).rglob("*") if p.suffix.lower() == ".zdb"):
        for name, entry in entries(path.read_bytes(), b"AIMm"):
            counts["entries"] += 1
            if len(entry) < HEADER or struct.unpack_from("<I", entry, 0x28)[0] != HEADER:
                # Two entries of 120 bytes in archives of the menus; nothing reads them, and they are never written.
                counts["of another form"] += 1
                continue
            try:
                aimm = Aimm(entry)
            except (Bad, struct.error) as error:
                failures[f"not read: {error}"] += 1
                if failures["shown"] < 4:
                    failures["shown"] += 1
                    print(f"  {path.parent.name}/{path.name} {name}: {error}")
                continue
            counts["parts"] += len(aimm.order)
            again = aimm.write()
            if again != entry:
                first = next((i for i, (a, b) in enumerate(zip(again, entry)) if a != b), min(len(again), len(entry)))
                failures["R1: not the same bytes"] += 1
                if failures["shown"] < 4:
                    failures["shown"] += 1
                    print(f"  {path.parent.name}/{path.name} {name}: differs at {first:X}: {again[first:first + 16].hex()} for {entry[first:first + 16].hex()}")
                continue
            counts["R1"] += 1
            try:
                back = Aimm(aimm.write(more=True))
            except (Bad, struct.error) as error:
                failures[f"move: not read back: {error}"] += 1
                continue
            if not _same_but_grown(back, aimm):
                failures["move: not the same but for what moved"] += 1
                continue
            counts["moved"] += 1
    print(dict(counts))
    for what, n in failures.most_common():
        if what != "shown":
            print(f"  FAIL {n}: {what}")
    ok = not (set(failures) - {"shown"}) and counts["R1"] == counts["moved"] == counts["entries"] - counts["of another form"]
    print("R1 and the move test hold for all that are of this form" if ok else "R1 does not hold")
    return 0 if ok else 1


def _same_but_grown(back, aimm):
    """The read-back parts equal the first ones, but that the grown one has four zero bytes more."""
    a, b = aimm.shape(), back.shape()
    if len(a) != len(b):
        return False
    differ = [i for i, (x, y) in enumerate(zip(a, b)) if x != y]
    return len(differ) == 1 and b[differ[0]] == a[differ[0]] + b"\0\0\0\0"


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main())
