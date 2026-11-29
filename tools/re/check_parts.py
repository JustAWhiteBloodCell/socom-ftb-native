#!/usr/bin/env python3
"""usage: check_parts.py DIRECTORY

Check every claim marked confirmed in docs/re/parts.md on all ASST and ISLE entries under a directory.
"""
import collections
import pathlib
import struct
import sys
import zlib

TYPES = (b"ASST", b"ISLE")


def entries(data):
    base, = struct.unpack_from("<I", data, 0x10)
    for i in range(struct.unpack_from("<I", data, 0xC4)[0]):
        at = 0xC8 + i * 0x58
        tag = data[at + 64:at + 68]
        offset, size = struct.unpack_from("<2I", data, at + 72)
        if tag in TYPES:
            name = data[at:at + 64].split(b"\0")[0]
            yield tag.decode(), name, data[base + offset:base + offset + size]


def check(tag, name, entry, seen, markers, third_starts):
    bad = []

    def claim(ok, what):
        seen[what] += 1
        if not ok:
            bad.append(what)
        return ok

    count, size = struct.unpack_from("<2I", entry, 0)
    claim(size == len(entry), "word 4 is the entry size")
    if count == 0:
        claim(not any(entry[8:]), "an empty entry is zero after word 4")
        return bad
    if not claim(8 + 4 * count <= len(entry), "offset table fits"):
        return bad
    offsets = struct.unpack_from(f"<{count}I", entry, 8)
    claim(offsets[0] == 8 + 4 * count, "the first part follows the offset table")
    claim(all(a < b for a, b in zip(offsets, offsets[1:] + (len(entry),))), "part offsets ascend, inside the entry")
    ends = offsets[1:] + (len(entry),)
    for offset, end in zip(offsets, ends):
        if not claim(offset + 0x38 <= len(entry), "part header fits"):
            continue
        words = struct.unpack_from("<14I", entry, offset)
        claim(words[3] == 0 and words[4] == 0, "part words C and 10 are zero")
        claim(words[6] <= words[7] <= words[8] and words[10] <= words[11] == words[12],
              "words 18-20 and 28-30 ascend, and 2C equals 30")
        if not claim(offset <= words[10] and words[12] <= words[6] and words[8] <= end,
                     "table 28 comes before table 18, both inside the part"):
            continue
        third = struct.unpack_from("<3I", entry, offset + 0x38) if offset + 0x44 <= end else (0, 0, 0)
        if claim(offset <= third[0] <= third[1] == third[2] <= words[10],
                 "words 38-40 are a third table, before table 28"):
            values = struct.unpack_from(f"<{(third[1] - third[0]) // 4}I", entry, third[0])
            claim((third[1] - third[0]) % 4 == 0 and all(p < q for p, q in zip(values, values[1:])) and
                  all(v % 16 == 0 and third[2] <= v < words[10] for v in values),
                  "third table ascends, multiples of 16, before table 28")
            third_starts[third[0] - offset] += 1
            for value in values:
                markers["38"][struct.unpack_from("<I", entry, value)[0]] += 1
        claim(not any(entry[words[7]:words[8]]), "bytes from word 1C to word 20 are zero")
        for label, first, last, low, high in (("28", words[10], words[11], words[12], words[6]),
                                              ("18", words[6], words[7], words[8], end)):
            if not claim((last - first) % 4 == 0, f"table {label} holds whole words"):
                continue
            values = struct.unpack_from(f"<{(last - first) // 4}I", entry, first)
            claim(all(p < q for p, q in zip(values, values[1:])), f"table {label} strictly ascends")
            claim(all(v % 16 == 0 and low <= v <= high - 4 for v in values),
                  f"table {label} values are multiples of 16 in the region after it")
            for value in values:
                if value + 4 <= len(entry):
                    markers[label][struct.unpack_from("<I", entry, value)[0]] += 1
    if tag == "ISLE":
        hashes = [struct.unpack_from("<I", entry, o)[0] for o in offsets if o + 4 <= len(entry)]
        claim(hashes.count(zlib.crc32(name)) == 1, "ISLE: one part's hash is the CRC-32 of the entry name")
    return bad


def main():
    seen, broken, count, failed = collections.Counter(), collections.Counter(), collections.Counter(), 0
    markers = {"28": collections.Counter(), "18": collections.Counter(), "38": collections.Counter()}
    third_starts = collections.Counter()
    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() == ".zdb":
            for tag, name, entry in entries(path.read_bytes()):
                bad = check(tag, name, entry, seen, markers, third_starts)
                count[tag] += 1
                broken.update(bad)
                failed += bool(bad)
    print(dict(count), f"{failed} break a claim")
    for what, n in seen.items():
        print(f"  {'ok ' if not broken[what] else 'BAD'} {what}: {n - broken[what]} of {n}")
    for label, found in markers.items():
        # Reported rather than claimed: the values are addresses of one build of the game.
        print(f"  objects in table {label}: {sum(found.values())}, first words: {len(found)} distinct")
    print(f"  third table starts, from the part: {dict(third_starts.most_common(4))}")
    return 1 if failed or not count else 0


if __name__ == "__main__":
    sys.exit(main())
