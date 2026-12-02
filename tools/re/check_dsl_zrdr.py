#!/usr/bin/env python3
"""usage: check_dsl_zrdr.py DIRECTORY

R1 of docs/design/mission-dsl.md for ZRDR: every entry is read into its tree of nodes and its strings (docs/re/gameplay-zrdr.md) and
written anew, the strings in their order, the lists' children in the order the disc has them, with every place worked out again,
and must come out byte for byte. Then the move test: with a string made longer, it reads back the same but for that.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_zrdr import entries  # noqa: E402

INTEGER, FLOAT, STRING, LIST = 1, 2, 3, 4
TABLE = 0x40


class Bad(Exception):
    pass


class Zrdr:
    def __init__(self, e):
        if len(e) < TABLE:
            raise Bad("shorter than its head")
        self.head = bytearray(e[:TABLE])
        first = struct.unpack_from("<I", e, 0x10)[0]
        if first < TABLE or (first - TABLE) % 4 or first > len(e):
            raise Bad("the table of strings")
        places = struct.unpack_from(f"<{(first - TABLE) // 4}I", e, TABLE)
        self.strings = []
        index = {}
        for i, at in enumerate(places):
            end = e.index(b"\0", at)
            index[at] = i
            self.strings.append(bytes(e[at:end]))
        self.after_strings = (e.index(b"\0", places[-1]) + 1) if places else first
        top_type, top_count, top_first = struct.unpack_from("<HHI", e, 0)
        self.top_type = top_type
        self.nodes_at = top_first
        self.padding = bytes(e[self.after_strings:top_first])
        # The tree: a node is (type, count, value), a list's value its children; arrays in the order of their places.
        self.arrays = {}
        self.order = []

        def array(at, count, depth=0):
            if depth > 64 or at + 8 * count > len(e):
                raise Bad("a list outside")
            if at in self.arrays:
                raise Bad("a list twice")
            self.arrays[at] = count
            kids = []
            for i in range(count):
                kind, n, value = struct.unpack_from("<HHI", e, at + 8 * i)
                base = kind & 0x7F
                if base == LIST:
                    kids.append((kind, n, ("list", value)))
                elif base == STRING:
                    if value not in index:
                        raise Bad("a string that is not in the table")
                    kids.append((kind, n, ("string", index[value])))
                else:
                    kids.append((kind, n, ("value", value)))
            self.children[at] = kids
            for kind, n, (what, value) in kids:
                if what == "list" and n:
                    array(value, n, depth + 1)

        self.children = {}
        if top_count:
            array(top_first, top_count)
        self.top_count = top_count
        self.size = len(e)

    def write(self, longer=False):
        out = bytearray(self.head)
        strings = list(self.strings)
        if longer and strings:
            strings[0] = strings[0] + b"X"
        out.extend(bytes(4 * len(strings)))
        places = []
        for i, text in enumerate(strings):
            places.append(len(out))
            struct.pack_into("<I", out, TABLE + 4 * i, len(out))
            out.extend(text + b"\0")
        out.extend(self.padding_for(len(out)))
        # Arrays in the order of their old places, each moved as a whole.
        new = {}
        at = len(out)
        for old in sorted(self.arrays):
            new[old] = at
            at += 8 * self.arrays[old]
        out.extend(bytes(at - len(out)))
        for old, kids in self.children.items():
            for i, (kind, n, (what, value)) in enumerate(kids):
                value = new.get(value, value) if what == "list" and n else places[value] if what == "string" else value
                struct.pack_into("<HHI", out, new[old] + 8 * i, kind, n, value)
        struct.pack_into("<HHI", out, 0, self.top_type, self.top_count, new.get(self.nodes_at, self.nodes_at if not self.top_count else 0))
        struct.pack_into("<I", out, 0x10, TABLE + 4 * len(strings))
        struct.pack_into("<I", out, 0x14, TABLE + 4 * len(strings))
        return bytes(out)

    def padding_for(self, at):
        return bytes(-at % 16)

    def tree(self):
        """The nodes as values, with no places: what must not change when the entry is laid out anew."""
        def array(at):
            return [(kind, n, array(value) if what == "list" and n else (what, value if what != "list" else 0))
                    for kind, n, (what, value) in self.children[at]]
        return (self.top_type, array(self.nodes_at) if self.top_count else [])


def main():
    counts, failures = collections.Counter(), collections.Counter()
    for path in sorted(p for p in pathlib.Path(sys.argv[1]).rglob("*") if p.suffix.lower() == ".zdb"):
        for name, entry in entries(path.read_bytes(), b"ZRDR"):
            counts["entries"] += 1
            try:
                zrdr = Zrdr(entry)
            except (Bad, struct.error, ValueError) as error:
                failures[f"not read: {error}"] += 1
                continue
            again = zrdr.write()
            if again != entry:
                first = next((i for i, (a, b) in enumerate(zip(again, entry)) if a != b), min(len(again), len(entry)))
                failures["R1: not the same bytes"] += 1
                if failures["shown"] < 4:
                    failures["shown"] += 1
                    print(f"  {path.parent.name}/{path.name} {name}: differs at {first:X} of {len(entry):X} ({len(again):X}): {again[first:first + 12].hex()} for {entry[first:first + 12].hex()}")
                continue
            counts["R1"] += 1
            if not zrdr.strings:
                continue
            try:
                moved = Zrdr(zrdr.write(longer=True))
            except (Bad, struct.error, ValueError):
                failures["move test: not read"] += 1
                continue
            if moved.tree() == zrdr.tree() and moved.strings == [zrdr.strings[0] + b"X"] + zrdr.strings[1:]:
                counts["moved"] += 1
            else:
                failures["move test: not the same"] += 1
    print(dict(counts))
    for what, n in failures.most_common():
        if what != "shown":
            print(f"  FAIL {n}: {what}")
    return 0 if counts["R1"] == counts["entries"] and not failures else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main())
