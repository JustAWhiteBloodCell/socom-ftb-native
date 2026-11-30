#!/usr/bin/env python3
"""usage: check_ui_missions.py DIRECTORY

Check every claim marked confirmed and static in docs/re/ui-missions.md on the list of missions of FTB2.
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

RECORD, CARD, OBJECTIVE = 0x38, 0x8C, 0xA0
# The names that the map gives its places.
MISSIONS = [crc(n) for n in "P1a P2a P2b P2c P3a P4a P4b P5a P6a P7a P7b P7c P7d P8a".split()]
TEXTS = {"title": 0x0C, "briefing": 0x10, "terrain": 0x14, "overview": 0x20}


def u32(entry, at):
    return struct.unpack_from("<I", entry, at)[0]


def main():
    seen, bad, wrong, total = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    files = [p for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.suffix.lower() == ".zdb"]
    _, table = next(e for p in files if p.name.upper() == "STATES.ZDB" for e in entries(p.read_bytes(), b"LOCZ"))
    texts = Texts(table)
    lists = [e for p in files for _, e in entries(p.read_bytes(), b"MINl")]
    claim(len(lists) == 1, "one MINl entry")
    entry = lists[0]
    begin, end, again, size = struct.unpack_from("<4I", entry, 0x10)
    claim(u32(entry, 0) == 0x10 and begin == 0x20 and end == again and begin + size == len(entry) and (end - begin) % RECORD == 0, "a vector of 38-byte records to the end of the entry")
    cards = {}
    for at in range(begin, end, RECORD):
        name, intel, number, block = u32(entry, at), u32(entry, at + 0x24), u32(entry, at + 0x2C), u32(entry, at + 0x30)
        claim(u32(entry, at + 0x34) == 0xFFFFFFFE, "a record ends with FFFFFFFE")
        total["records"] += 1
        if not block:
            claim(u32(entry, at + 8) in texts.hashes, "a record without a mission has a text")
            continue
        claim(intel + 0x10 * number == block, "a mission's intel is its number of 10 bytes, before the mission")
        card, card_end = u32(entry, block + 0x1C), u32(entry, block + 0x20)
        claim(card == block + 0x90 and u32(entry, card + 4) == name, "a mission's first section is at 90 and names it")
        story = name in MISSIONS
        claim((card_end - card == CARD) == story, "the section is 8C for the map's 14 missions, and not for others")
        if story:
            for what, offset in TEXTS.items():
                claim(u32(entry, card + offset) in texts.hashes, f"its {what} is of the table of texts")
            wrong["the level's hash is of the table too"] += u32(entry, card + 8) in texts.hashes
            cards[name] = [u32(entry, card + o) for o in (8, *TEXTS.values())]
            first, last = u32(entry, block + 0x2C), u32(entry, block + 0x30)
            claim((last - first) % OBJECTIVE == 0 and last > first, "its second section is of objectives of A0 bytes")
    claim(sorted(cards) == sorted(MISSIONS), "the map's 14 missions are all there")
    for path in files:
        for _, one in entries(path.read_bytes(), b"MSNd"):
            at, last = struct.unpack_from("<2I", one, 0x1C)
            if last - at == CARD and u32(one, at + 4) in cards:
                total["MSNd entries of these missions"] += 1
                claim([u32(one, at + o) for o in (8, *TEXTS.values())] == cards[u32(one, at + 4)], "the MSNd entry of the mission says the same")
                wrong["another mission's"] += any([u32(one, at + o) for o in (8, *TEXTS.values())] == v for k, v in cards.items() if k != u32(one, at + 4))
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        bad["control"] += n > 1
        print(f"  {'BAD' if n > 1 else 'ok '} control, {what}: {n}")
    for what, n in sorted(total.items()):
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_ui_missions.py DIRECTORY")
    sys.exit(main())
