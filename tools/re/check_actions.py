#!/usr/bin/env python3
"""usage: check_actions.py DIRECTORY

Check every claim marked confirmed and static in docs/re/actions.md on all ACTN entries of FTB2, or of FTB1, whose
records are of 116 bytes.
"""
import collections
import pathlib
import struct
import sys

import check_gameplay_script as zanm
from check_levels import parts, tree, word, world
from check_parts import entries

RECORD, FIRST_RECORD, HEADER = 100, 116, 0x14
HIDDEN = 1 << 27


def raw(data, kind):
    base, = struct.unpack_from("<I", data, 0x10)
    for i in range(struct.unpack_from("<I", data, 0xC4)[0]):
        at = 0xC8 + i * 0x58
        if data[at + 64:at + 68] == kind:
            offset, size = struct.unpack_from("<2I", data, at + 72)
            yield data[base + offset:base + offset + size]


def records(entry):
    begin, end = struct.unpack_from("<2I", entry)
    return [struct.unpack_from("<25I", entry, at) for at in struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin)]


def directory_bytes(directory, kind):
    """All entries of a kind in a directory, one after another, to look for a hash in."""
    return b"".join(e for p in sorted(directory.iterdir()) if p.suffix.lower() == ".zdb" for e in raw(p.read_bytes(), kind))


def check_first(entry, offsets, end, directory, claim, totals, found):
    """FTB1's records: 116 bytes."""
    claim(all(o == end + FIRST_RECORD * i for i, o in enumerate(offsets)) and len(entry) == end + FIRST_RECORD * len(offsets),
          "FTB1: records of 116 bytes follow the list and fill the entry")
    for at in offsets:
        r = struct.unpack_from("<29I", entry, at)
        claim(all(r[i] == 0 for i in (1, 3, 4, 5, 10, 14, 19)), "FTB1: words 4, C, 10, 14, 28, 38 and 4C are zero")
        claim(r[13] & 0xFFFF == 0xBEEF, "FTB1: the low half of word 34 is BEEF")
        claim(r[17] == r[18] == 0xFFFFFFFF, "FTB1: words 44 and 48 are FFFFFFFF")
        text = entry[at + 0x54:at + FIRST_RECORD].split(b"\0")[0]
        claim(len(text) > 0 and all(32 <= b < 127 for b in text), "FTB1: a text at 54")
        if directory not in found:
            found[directory] = (directory_bytes(directory, b"ISLE"), directory_bytes(directory, b"ZANM"))
        isle, zanm = found[directory]
        totals["FTB1 records"] += 1
        totals["FTB1 nodes at 8 that the directory's ISLE has"] += struct.pack("<I", r[2]) in isle
        totals["FTB1 scripts at 24"] += r[9] != 0
        totals["FTB1 scripts at 24 that the directory's ZANM has"] += r[9] != 0 and struct.pack("<I", r[9]) in zanm
        totals["FTB1 variables at 20 that the directory's ZANM has"] += struct.pack("<I", r[8]) in zanm


def directory_actions(directory):
    return [r for p in sorted(directory.iterdir()) if p.suffix.lower() == ".zdb"
            for entry in raw(p.read_bytes(), b"ACTN") for r in records(entry)]


def hidden_at_start(found):
    """Hashes of the nodes that a mission starts without, if it changes nothing itself."""
    return {r[2] for r in found if r[22] & HIDDEN} | {r[4] for r in found if r[4] not in (0, r[2])}


def main():
    seen, bad, totals = collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    root, names, scripts, first_found = pathlib.Path(sys.argv[1]), {}, [], {}
    for path in sorted(root.rglob("*")):
        if path.suffix.lower() == ".zdb":
            for tag, _, entry in entries(path.read_bytes()):
                for part_hash, _, second, _ in parts(entry):
                    if tag == "ISLE" and (w := world(entry, part_hash, second)):
                        names[path.parent] = {word(entry, n + 4) for n in tree(entry, w)}
    for path in sorted(root.rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for entry in raw(path.read_bytes(), b"ACTN"):
            begin, end, again, zero = struct.unpack_from("<4I", entry)
            claim(begin == HEADER and end == again and zero == 0 and (end - begin) % 4 == 0, "a list of offsets at 14: begin, end, end, 0")
            offsets = struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin)
            if offsets and len(entry) - end == FIRST_RECORD * len(offsets):
                check_first(entry, offsets, end, path.parent, claim, totals, first_found)
                continue
            claim(all(o == end + RECORD * i for i, o in enumerate(offsets)) and len(entry) == end + RECORD * len(offsets),
                  "records of 100 bytes follow the list and fill the entry")
            for r in records(entry):
                claim(r[1] == 0, "word 4 is zero")
                claim(r[2] != 0 or r[3] == r[4] == 0, "a record without a first node has no others")
                if r[15] & 15 in (0, 2) and r[2] and r[5]:
                    claim(r[9] != 0, "one with a node and a variable that is used in way 0 or 2 has a script at 24")
                    scripts.append((path.parent, r[9]))
                elif r[15] & 15 in (10, 11, 13):
                    claim(r[9] == 0, "one that is used in way 10, 11 or 13 has none")
                totals["records"] += 1
                totals["records that start hidden"] += bool(r[22] & HIDDEN)
                totals["records with a second node"] += r[3] != 0
                totals["records whose second node is the first"] += r[3] == r[2] != 0
                totals["records with a third node"] += r[4] != 0
                for i in (2, 3, 4):
                    if r[i]:
                        totals["nodes named"] += 1
                        totals["nodes named that the directory's level has"] += r[i] in names.get(path.parent, ())
    known = {}
    for directory, name in scripts:
        if directory not in known:
            known[directory] = {h for p in directory.iterdir() if p.suffix.lower() == ".zdb" for e in raw(p.read_bytes(), b"ZANM") for h in zanm.symbols(e)}
        totals["scripts at 24"] += 1
        totals["scripts at 24 that the directory has the name of"] += name in known[directory]
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
