#!/usr/bin/env python3
"""usage: check_zdb.py DIRECTORY ALIGN (64 for FTB2, 16 for FTB1)

Check every claim marked confirmed in docs/re/zdb.md against all ZDB files under a directory."""
import collections
import pathlib
import struct
import sys
import zlib

HEADER, ENTRY = 0xC8, 0x58


def up(n, align):
    return (n + align - 1) // align * align


def check(data, seen, align):
    """Return the list of claims this file breaks."""
    bad = []

    def claim(ok, what):
        seen[what] += 1
        if not ok:
            bad.append(what)

    header, entry, version, kind, base, span = struct.unpack_from("<6I", data, 0)
    count, = struct.unpack_from("<I", data, 0xC4)
    claim((header, entry) == (HEADER, ENTRY), "header and entry size")
    claim((version, kind) == (7, 1) or (version, kind, align) == (7, 10, 16), "words 8 and C")
    claim(not any(data[0x24:0xC4]), "header bytes 24-C3 are zero")
    if bad or HEADER + count * ENTRY > len(data):
        return bad + ["table fits"]
    claim(base == up(HEADER + count * ENTRY, align), "data starts at the table end, aligned")
    claim(base + span == len(data), "data span reaches the end of the file")
    used = []
    for i in range(count):
        at = HEADER + i * ENTRY
        raw = data[at:at + 64]
        tag = data[at + 64:at + 68]
        _, offset, size, crc, zero = struct.unpack_from("<5I", data, at + 68)
        name = raw.split(b"\0")[0]
        claim(bool(name) and raw == name.ljust(64, b"\0"), "name is zero padded")
        claim(zero == 0, "last word of an entry is zero")
        if tag == b"DEP_":
            claim((offset, crc) == (0, 0) and (size in (2, 0xFFFFFFFF) if align == 64 else size == 0), "DEP_ has no data")
            continue
        claim(offset % align == 0 and base + offset + size <= len(data), "data aligned and inside the file")
        claim(zlib.crc32(data[base + offset:base + offset + size]) == crc, "hash is CRC-32 of the data")
        used.append((offset, size))
    position = 0
    for offset, size in sorted(used):
        claim(offset == position, "data packed with no gaps or overlaps")
        claim(not any(data[base + offset + size:base + up(offset + size, align)]), "padding is zero")
        position = up(offset + size, align)
    claim(position == span, "data fills the span")
    return bad


def main():
    files = [p for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.suffix.lower() == ".zdb"]
    seen, broken, failed = collections.Counter(), collections.Counter(), 0
    for path in files:
        bad = check(path.read_bytes(), seen, int(sys.argv[2]))
        broken.update(bad)
        failed += bool(bad)
    print(f"{len(files)} files, {failed} break a claim")
    for what, n in seen.items():
        print(f"  {'ok ' if not broken[what] else 'BAD'} {what}: {n - broken[what]} of {n}")
    return 1 if failed or not files else 0


if __name__ == "__main__":
    sys.exit(main())
