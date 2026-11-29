#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/zar.md against all ZAR files under a directory."""
import collections
import pathlib
import struct
import sys

STRINGS, ENTRY = 0x64, 16


def check(data, seen):
    bad = []

    def claim(ok, what):
        seen[what] += 1
        if not ok:
            bad.append(what)
        return ok

    zero, count, text, pointer, align = struct.unpack_from("<5I", data, 0)
    version, = struct.unpack_from("<I", data, 0x60)
    claim(zero == 0 and align == 0x800, "words 0 and 10")
    claim(not any(data[0x14:0x60]), "header bytes 14-5F are zero")
    claim(version == 0x20002, "word 60")
    table = STRINGS + text
    end = table + count * ENTRY
    if not claim(end <= len(data), "table fits"):
        return bad
    strings = data[STRINGS:table]
    starts = {0} | {i + 1 for i, b in enumerate(strings) if b == 0}
    base = (end + align - 1) // align * align
    claim(set(data[end:base]) <= {0xAF}, "padding after the table is AF")
    entries = [struct.unpack_from("<4I", data, table + i * ENTRY) for i in range(count)]
    claim(entries[0][:3] == (0, 0, 0), "first entry is an unnamed root")
    # Pre-order: each entry is followed by its children. Every entry must be used exactly once.
    pending = 1
    for i, (_, _, _, children) in enumerate(entries):
        if pending == 0:
            claim(False, "child counts make one pre-order tree")
            break
        pending += children - 1
    claim(pending == 0, "child counts make one pre-order tree")
    position = 0
    for name, offset, size, children in entries[1:]:
        claim(name - pointer in starts and name - pointer < text, "name points at the start of a string")
        claim(children == 0, "only the root has children")
        claim(base + offset + size <= len(data), "data inside the file")
        claim(offset % 128 == 0, "data aligned to 128")
        claim(offset >= position, "data in table order, no overlaps")
        claim(set(data[base + position:base + offset]) <= {0xAF}, "gaps are AF")
        position = offset + size
    end = base + (position + 127) // 128 * 128
    if count > 2:
        claim(end == len(data) and set(data[base + position:]) <= {0xAF}, "file ends with the last data, padded to 128")
    return bad


def main():
    files = [p for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.suffix.lower() == ".zar"]
    seen, broken, failed = collections.Counter(), collections.Counter(), 0
    for path in files:
        bad = check(path.read_bytes(), seen)
        broken.update(bad)
        failed += bool(bad)
    print(f"{len(files)} files, {failed} break a claim")
    for what, n in seen.items():
        print(f"  {'ok ' if not broken[what] else 'BAD'} {what}: {n - broken[what]} of {n}")
    return 1 if failed or not files else 0


if __name__ == "__main__":
    sys.exit(main())
