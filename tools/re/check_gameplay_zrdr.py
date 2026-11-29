#!/usr/bin/env python3
"""usage: check_gameplay_zrdr.py DIRECTORY

Check every claim marked confirmed and static in docs/re/gameplay-zrdr.md on all ZRDR entries of FTB2. Wrong readings
of the layout are tried too, and must fail.
"""
import collections
import pathlib
import struct
import sys

HEADER, NODE = 0x40, 8
INTEGER, REAL, STRING, LIST = 1, 2, 3, 4
TOP = 0x80


class BadEntry(Exception):
    pass


def entries(data, wanted=b"ZRDR"):
    base, = struct.unpack_from("<I", data, 0x10)
    for i in range(struct.unpack_from("<I", data, 0xC4)[0]):
        at = 0xC8 + i * 0x58
        if data[at + 64:at + 68] == wanted:
            offset, size = struct.unpack_from("<2I", data, at + 72)
            yield data[at:at + 64].split(b"\0")[0].decode("latin1"), data[base + offset:base + offset + size]


def strings(entry):
    """Offsets of the strings, and the end of the last one."""
    start, = struct.unpack_from("<I", entry, 0x10)
    if not HEADER <= start <= len(entry) or (start - HEADER) % 4:
        raise BadEntry("string table")
    offsets = struct.unpack_from(f"<{(start - HEADER) // 4}I", entry, HEADER)
    end = entry.find(b"\0", offsets[-1]) + 1 if offsets and offsets[-1] < len(entry) else start
    return offsets, end


def nodes(entry, size=NODE, count_at=2):
    """(offset, type, count, value) of every node, each once."""
    stack, seen = [0], set()
    while stack:
        at = stack.pop()
        if at in seen or at + 8 > len(entry):
            raise BadEntry("a node is outside or used twice")
        seen.add(at)
        kind, value = struct.unpack_from("<H", entry, at)[0] & ~TOP, struct.unpack_from("<I", entry, at + 4)[0]
        count = struct.unpack_from("<H", entry, at + count_at)[0] if count_at == 2 else entry[at + 3]
        yield at, kind, count, value
        if kind == LIST:
            if value + count * size > len(entry):
                raise BadEntry("a list is outside")
            stack += [value + size * i for i in range(count)]
        elif kind not in (INTEGER, REAL, STRING):
            raise BadEntry(f"type {kind}")


def parse(entry, at=0):
    """The entry as lists, strings, ints and floats."""
    kind, count, value = struct.unpack_from("<HHI", entry, at)
    kind &= ~TOP
    if kind == LIST:
        return [parse(entry, value + NODE * i) for i in range(count)]
    if kind == STRING:
        return entry[value:entry.index(b"\0", value)].decode("latin1")
    return struct.unpack_from("<i" if kind == INTEGER else "<f", entry, at + 4)[0]


def pairs(values):
    """The key and value list of a list that alternates them."""
    return {k: v for k, v in zip(values, values[1:]) if isinstance(k, str) and isinstance(v, list)}


def main():
    seen, bad, unused, kinds, wrong, files = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter(), 0

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for _, entry in entries(path.read_bytes()):
            files += 1
            head = struct.unpack_from("<16I", entry, 0)
            claim(head[3] == HEADER and head[4] == head[5] and head[6] == 0 and not any(head[8:]),
                  "word 0C is 40, 10 equals 14, 18 and 20 to 3C are zero")
            claim(entry[0] & ~TOP == LIST, "the first node is a list")
            try:
                offsets, end = strings(entry)
                found = list(nodes(entry))
            except (BadEntry, struct.error):
                claim(False, "the entry parses")
                continue
            claim(True, "the entry parses")
            claim(not offsets or offsets[0] == head[4], "the strings follow their table of offsets")
            claim(all(entry[b - 1] == 0 for b in offsets[1:]) and all(a < b for a, b in zip(offsets, offsets[1:])), "every string ends where the next starts")
            named = {v for _, k, _, v in found if k == STRING}
            claim(named <= set(offsets), "string nodes name only strings of the table")
            unused["strings"] += len(offsets)
            unused["of them not named"] += len(set(offsets) - named)
            used = bytearray(len(entry))
            for at, *_ in found:
                for i in range(at, at + NODE):
                    used[i] += 1
            first = head[1] if found[0][2] else len(entry)
            claim(first >= end and not any(entry[end:first]), "only zeros lie between the strings and the first list")
            claim(all(n == 1 for n in used[first:]), "from the first list on, every byte is in exactly one node")
            for _, kind, count, _ in found:
                kinds[kind] += 1
                if kind != LIST:
                    claim(count == 0, "the count of anything but a list is zero")
            for what, arguments in (("nodes of 12 bytes", (12, 2)), ("the count in byte 3", (NODE, 3))):
                try:
                    tried = list(nodes(entry, *arguments))
                    wrong[what] += len(tried) == len(found)
                except (BadEntry, struct.error):
                    wrong[what] += 0
            wrong["strings one byte further"] += bool(named) and {v + 1 for v in named} <= set(offsets)
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        bad["control"] += n > files // 10
        print(f"  {'BAD' if n > files // 10 else 'ok '} control, {what}: {n} of {files}")
    print(f"  reported: {files} entries, nodes by type {dict(sorted(kinds.items()))}")
    print(f"  reported: {dict(unused)}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_gameplay_zrdr.py DIRECTORY")
    sys.exit(main())
