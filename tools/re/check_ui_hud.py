#!/usr/bin/env python3
"""usage: check_ui_hud.py DIRECTORY

Check every claim marked confirmed and static in docs/re/ui-hud.md on FTB2: who is called what, and the models of the HUD.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_zrdr import entries  # noqa: E402
from check_ui_scripts import crc  # noqa: E402
from check_ui_text import Texts  # noqa: E402

RECORD, NODE, LINE, OBJECTIVE = 0x1BC, 0xF0, 0x18, 0xA0
DIAL, PLAYER, MATE = 0xE521309C, 0x9D1E069E, 0xFE851903
DOT, UP, DOWN, LEFT, RIGHT = 0xCA825A56, 0xBA3DB7DD, 0x2702F26B, 0xDB760438, 0x266F33F0
PIECES = {("compass", DIAL, "plate"), ("compass", "player"), ("compass", DIAL, PLAYER), ("compass", DIAL, MATE)} | {("reticule", "XM8_auto_burst", n) for n in (DOT, UP, DOWN, LEFT, RIGHT)}


def u32(entry, at):
    return struct.unpack_from("<I", entry, at)[0]


def offsets(entry, at):
    begin, end = u32(entry, at), u32(entry, at + 4)
    return list(struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin)) if begin < end <= len(entry) else []


def main():
    seen, bad, total = collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    files = [p for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.suffix.lower() == ".zdb"]
    texts = Texts(next(e for p in files if p.name.upper() == "STATES.ZDB" for _, e in entries(p.read_bytes(), b"LOCZ")))
    for path in files:
        if not path.parent.name.upper().endswith(("_SP", "_SP1", "_SP2")) or path.name.upper() not in ("SP.ZDB", "SP1.ZDB", "SP2.ZDB"):
            continue
        data = path.read_bytes()
        signs = [e for _, e in entries(data, b"MSNv")]
        people = [e for _, e in entries(data, b"CHAR")]
        claim(len(signs) == 1 and len(people) == 1, "a mission has one MSNv and one CHAR entry")
        begin, end = struct.unpack_from("<2I", signs[0], 0)
        claim(begin == 0x14 and (end - begin) % RECORD == 0 and end <= len(signs[0]), "MSNv begins with the begin, 14, and the end of records of 1BC bytes")
        records = [(signs[0][at:at + 32].split(b"\0")[0], u32(signs[0], at + 0x20), u32(signs[0], at + 0x24)) for at in range(begin, end, RECORD)]
        claim([name for name, _, _ in records[:4]] == [b"player", b"lonestar", b"wraith", b"bronco"], "the first four are the two teams of two")
        total["records"] += len(records)
        for _, text, kind in records:
            claim(text in texts.hashes, "a record's 20 is a text of the table")
            claim(struct.pack("<I", kind) in people[0], "and its 24 is in the mission's CHAR entry")
            total["texts a word later"] += kind in texts.hashes
        places = set()
        for _, areas in entries(data, b"AIMm"):
            top = u32(areas, 0)
            for i in range(u32(areas, top)):
                at = u32(areas, top + 0x14 + 4 * i)
                places |= {areas[p + 8:p + 24].split(b"\0")[0] for p in range(u32(areas, at + 0x20), u32(areas, at + 0x24), 28)}
        for i, at in enumerate(range(begin, end, RECORD)):
            place = signs[0][at + 0x38:at + 0x48].split(b"\0")[0]
            claim(not place or place in places, "a record's 38 is the name of a place, or none")
            claim(u32(signs[0], at + 0x54) < 8, "its 54 is one of eight ways")
            claim(i > 3 or u32(signs[0], at + 0x13C) >> 31 == 1, "bit 31 of 13C is set for the two teams")
            claim(i not in (0, 2) or place, "the player and the teammate have a place")
            total["besides"] += i > 3
            total["placeless"] += i > 3 and not place
        numbers, others = set(), set()
        for _, areas in entries(data, b"AIMm"):
            top = u32(areas, 0)
            for i in range(u32(areas, top)):
                at = u32(areas, top + 0x14 + 4 * i)
                for line in range(u32(areas, at + 0xC4), u32(areas, at + 0xC8), LINE):
                    how = u32(areas, line + 0x10)
                    (numbers if how & 15 == 6 else others).add(how >> 5 & 0xFF)
        for _, story in entries(data, b"MSNd"):
            for at in range(u32(story, 0x2C), u32(story, 0x30), OBJECTIVE):
                for number in offsets(story, at + 0x48):
                    total["areas"] += 1
                    total["areas with a line"] += number in numbers
                    total["areas with a line of another type"] += number in others
    for path in files:
        for _, areas in entries(path.read_bytes(), b"AIMm"):
            top = u32(areas, 0)
            for i in range(u32(areas, top)):
                at = u32(areas, top + 0x14 + 4 * i)
                first, last, again = struct.unpack_from("<3I", areas, at + 0xC4)
                total["maps"] += 1
                claim(first <= last == again <= len(areas) and (last - first) % LINE == 0, "AIMm: a map's C4 is a vector of lines of 18 bytes")
                after = last
                for line in range(first, last, LINE):
                    begin, end, third, size, how = struct.unpack_from("<5I", areas, line)
                    claim(begin == after and end == third and size == end - begin and size % 8 == 0 and end <= len(areas), "a line's points are 8 bytes each, right after those of the line before")
                    after = end
                    claim(how & 15 <= 8 and how & 0x8000, "its type is one of the 9 of hud_tacmap, and bit 15 is set")
                    total["lines"] += 1
                    for point in range(begin, end, 8):
                        cell, part = struct.unpack_from("<2I", areas, point)
                        claim(cell & 63 == i, "a point's cell has its map in the low 6 bits, as a region's number")
                        claim(part & 15 <= 10 and part >> 4 <= 10, "and tenths of a cell follow")
    entry = next(e for p in files if p.name.upper() == "KEYSTONE.ZDB" for _, e in entries(p.read_bytes(), b"ASST"))
    root = next(at - 4 for at in range(4, len(entry) - NODE, 4) if u32(entry, at) == crc("HUD.mb"))

    def walk(at, path):
        yield path, at
        for child in offsets(entry, at + 0x50):
            yield from walk(child, path + (u32(entry, child + 4),))

    nodes = {}
    for path, at in walk(root, ()):
        nodes.setdefault(path, at)
    for piece in PIECES:
        path = tuple(crc(n) if isinstance(n, str) else n for n in piece)
        claim(path in nodes and len(offsets(entry, nodes[path] + 0x9C)) == 1, "each piece of the compass and the reticle is a node of HUD.mb with one mesh")
    dial = struct.unpack_from("<3f", entry, nodes[crc("compass"), DIAL] + 0x10 + 48)
    claim(all(abs(a - b) < 0.01 for a, b in zip(dial, (162.496, 79.998, -0.242))), "the dial is where the game draws it, 298 nearer")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    print(f"  {'BAD' if total['texts a word later'] else 'ok '} control, a word later is a text too: {total['texts a word later']}")
    print(f"  reported: {total['records']} records, {total['besides']} besides the teams, {total['placeless']} of them without a place, {total['maps']} maps, {total['lines']} lines, "
          f"{total['areas']} areas of objectives, {total['areas with a line']} with a line of type 6 of that number and {total['areas with a line of another type']} with one of another type")
    return 1 if sum(bad.values()) or total["texts a word later"] else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_ui_hud.py DIRECTORY")
    sys.exit(main())
