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
from check_gameplay_script import BLOCK_HEADER, animations, blocks, commands, locals_of, symbols  # noqa: E402
from check_ui_scripts import crc  # noqa: E402
from check_ui_text import Texts  # noqa: E402

IF, ELSEIF, REGION = 4, 5, 0x5A
RECORD, CARD, OBJECTIVE = 0x38, 0x8C, 0xA0
# The names that the map gives its places.
NAMES = "P1a P2a P2b P2c P3a P4a P4b P5a P6a P7a P7b P7c P7d P8a".split()
MISSIONS = [crc(n) for n in NAMES]
TEXTS = {"title": 0x0C, "briefing": 0x10, "terrain": 0x14, "overview": 0x20, "list of what is to be done": 0x24}
INTEL, PICTURE, INFLUENCE = 0x10, 0x28, [-50, 0, 200, 400, 600]


def u32(entry, at):
    return struct.unpack_from("<I", entry, at)[0]


def record(data, name, size=(256, 128)):
    """Whether a texture record of this name and size is in there."""
    at = data.find(struct.pack("<2I", name, 0x30))
    return at >= 0 and struct.unpack_from("<2H", data, at + 12) == size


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
    cards, pictures = {}, {}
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
            known = [struct.unpack_from("<i3I", entry, intel + INTEL * i) for i in range(number)]
            claim([k[0] for k in known] == INFLUENCE, "its intel is for -50, 0, 200, 400 and 600")
            pictures[name] = {u32(entry, card + PICTURE)}
            for influence, text, picture, caption in known:
                claim(text in texts.hashes, "intel has a text of the table at 4")
                claim((picture != 0) == (caption != 0) and (not caption or caption in texts.hashes), "and a picture at 8 only with a text at C")
                claim(picture != 0 or influence < 400, "and has both from 400 on")
                pictures[name] |= {picture} - {0}
            wrong["the level's hash is of the table too"] += u32(entry, card + 8) in texts.hashes
            cards[name] = [u32(entry, card + o) for o in (8, *TEXTS.values())]
            first, last = u32(entry, block + 0x2C), u32(entry, block + 0x30)
            claim((last - first) % OBJECTIVE == 0 and last > first, "its second section is of objectives of A0 bytes")
    claim(sorted(cards) == sorted(MISSIONS), "the map's 14 missions are all there")
    for path in files:
        data = path.read_bytes()
        for _, one in entries(data, b"MSNd"):
            first, last = struct.unpack_from("<2I", one, 0x1C)
            name = u32(one, first + 4) if first < last else None
            for picture in pictures.get(name, ()):
                for other, theirs in pictures.items():
                    if other == name:
                        claim(record(data, picture), "its pictures are textures of 256 by 128 of the mission's own file")
                    elif not theirs & pictures[name]:
                        wrong["another mission's pictures"] += sum(record(data, p) for p in theirs)
    common = next(p for p in files if p.name.upper() == "GLOBAL.ZDB").read_bytes()
    _, arms = next(entries(common, b"WEAP"))
    weapons, attachments = ({u32(arms, at + 0x190): at for at in (u32(arms, k) for k in range(u32(arms, where), u32(arms, where + 4), 4))} for where in (0x64, 0x94))
    for path in files:
        data = path.read_bytes()
        if not any(u32(one, u32(one, 0x1C) + 4) in cards for _, one in entries(data, b"MSNd") if u32(one, 0x1C) < u32(one, 0x20)):
            continue
        _, people = next(entries(data, b"CHAR"))
        for at in (u32(people, u32(people, 0x24) + 4 * i) for i in range(4)):
            items = [u32(people, k) for k in range(u32(people, at + 0x300), u32(people, at + 0x304), 4)]
            claim(len(items) == 8 and all(i in weapons for i in items[:5]) and all(i in attachments for i in items[5:]), "one of the two teams has five weapons and then three attachments")
            claim(all(u32(arms, (weapons | attachments)[i] + 0x198) in texts.hashes for i in items), "each is called a text of the table, at 198")
            claim([u32(arms, weapons[i] + 0x1A4) for i in items[:2]] == [crc("PRIMARY"), crc("SECONDARY")], "the first two are of the classes PRIMARY and SECONDARY")
            wrong["the second two are"] += [u32(arms, weapons[i] + 0x1A4) for i in items[2:4]] == [crc("PRIMARY"), crc("SECONDARY")]
    missions = dict(zip(MISSIONS, NAMES))
    scripts = next(p for p in files if p.name.upper() == "UI_FLASH.ZDB").read_bytes()
    _, entry = next(iter(entries(scripts, b"ZANM")))
    symbol = symbols(entry)
    unlock = next(a for a in animations(entry) if symbol[locals_of(entry, a)[1]] == crc("ga_MissionUnlockLogic"))
    own = [symbol[i] for i in locals_of(entry, unlock)]
    number, done = None, {}
    for at, length in blocks(entry, unlock):
        for c, op, words, *_ in commands(entry, at + BLOCK_HEADER, at + length):
            operands = [u32(entry, c + 4 + 4 * k) for k in range(words - 1)]
            if op in (IF, ELSEIF) and len(operands) >= 4 and operands[2] < len(own) and own[operands[2]] == crc("gv_MissionNum"):
                number = operands[3]
            elif op == REGION and operands[1:] == [0xFFFFFFFF, 2]:
                done[operands[0]] = number
    claim(sorted(done) == sorted(MISSIONS), "ga_MissionUnlockLogic sets each of the 14 missions to 2 for one value of gv_MissionNum")
    for mission, value in done.items():
        name = missions.get(mission, "P0a")
        claim(value == int(name[1]) * 10 + ord(name[2]) - ord("a") + 1, "which is the digit of its name and the letter's place")
    flash = next(p for p in files if p.name.upper() == "FLASH_SP.ZDB").read_bytes()
    for name in ("mission_briefing.dds", "mission_intel.dds"):
        claim(record(flash, crc(name), (8, 8)), "the menus' library has an 8 by 8 texture of the hash of mission_briefing.dds, and of mission_intel.dds")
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
