#!/usr/bin/env python3
"""usage: check_characters.py DIRECTORY

Check every claim marked confirmed and static in docs/re/characters.md on all CHAR, WEAP and ZANM entries of FTB2. Layout claims
are also tried in wrong forms, which must fail.
"""
import collections
import pathlib
import struct
import sys
import zlib

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_parts import entries as models  # noqa: E402

CHARACTER, GEAR, MOUNT, POINT = 0x4D4, 0x24, 0x128, 0x20
PLAYER, HAND = zlib.crc32(b"player"), 0xF708CF93
NOTHING, SEAL, RIFLE = zlib.crc32(b"test"), zlib.crc32(b"SEAL"), zlib.crc32(b"M16A2")
WEAPON_TRACK = zlib.crc32(b"weapon")


def word(e, at):
    return struct.unpack_from("<I", e, at)[0] if 0 <= at <= len(e) - 4 else 0xFFFFFFFF


def every_entry(data):
    base, count = word(data, 0x10), word(data, 0xC4)
    for i in range(count):
        at = 0xC8 + i * 0x58
        tag, (offset, size) = data[at + 64:at + 68], struct.unpack_from("<2I", data, at + 72)
        if tag != b"DEP_":
            yield tag.decode("latin1"), data[base + offset:base + offset + size]


def vector(e, at, each=4):
    """The words of a vector: begin, end, end of its room, bytes, its own place. None if it is not one."""
    begin, end, room, size, own = struct.unpack_from("<5I", e, at)
    if own != at or not begin <= end <= room <= len(e) or (end - begin) % 4 or (end - begin) // 4 * each != size:
        return None
    return struct.unpack_from(f"<{(end - begin) // 4}I", e, begin)


def list_of(e, at):
    begin, end = word(e, at), word(e, at + 4)
    return struct.unpack_from(f"<{(end - begin) // 4}I", e, begin) if 0 < begin <= end <= len(e) and (end - begin) % 4 == 0 else ()


class Model:
    """Hashes of a part's second-table objects and of the textures of meshes, by what is in an ASST entry."""

    def __init__(self, files):
        self.nodes, self.bones, self.textures = {}, set(), set()
        for path in files:
            for _, _, e in models(path.read_bytes()):
                for part in struct.unpack_from(f"<{word(e, 0)}I", e, 8):
                    for record in list_of(e, part + 0x38):
                        self.textures.add(word(e, record + 4))
                    for node in list_of(e, part + 0x18):
                        self.nodes.setdefault(word(e, node + 4), (e, node))
                        stack = [node]
                        while stack:
                            at = stack.pop()
                            self.bones.add(word(e, at + 4))
                            stack += list_of(e, at + 0x50)


def scripts(e):
    """(symbols, object table, commands) of every animation of a ZANM entry."""
    shift = 4 if word(e, 4) == 0x18 else 0
    listed, count = struct.unpack_from("<2I", e, word(e, 0x20 + shift))
    symbols = struct.unpack_from(f"<{count}I", e, listed)
    for a in list_of(e, 0x40 + shift):
        offset, count = word(e, a + 0x28), word(e, a + 0x2C)
        own = [symbols[i] for i in struct.unpack_from(f"<{count}H", e, offset)]
        table, objects = word(e, a + 0x44), e[a + 0x3A]
        code, length, commands = word(e, a + 0x60), word(e, a + 0x64), []
        at = code
        while at < code + length:
            stop = at + word(e, at + 0xC)
            at += 0x1C
            while at < stop:
                number, flags = struct.unpack_from("<2H", e, at)
                commands.append((number, e[at + 4:at + 4 * (flags >> 4)]))
                at += 4 * max(flags >> 4, 1)
        yield own, [word(e, table + 8 * i) for i in range(objects)], commands


def main():
    root = pathlib.Path(sys.argv[1])
    seen, bad, wrong, totals = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()
    starts, missing = {}, []

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    run = next(p for p in root.rglob("*") if p.name.upper() == "RUN")
    paths = sorted(p for p in run.rglob("*") if p.suffix.lower() == ".zdb")
    common = Model([p for p in paths if p.name.upper() == "GLOBAL.ZDB"])
    weapons, attachments, weapon_models = {}, [], []
    for tag, e in every_entry(next(p for p in paths if p.name.upper() == "GLOBAL.ZDB").read_bytes()):
        if tag != "WEAP":
            continue
        records = list_of(e, 0x64)
        for r in records:
            claim(word(e, r + 0x194) == r, "a weapon's word 194 is its own place")
            wrong["a weapon's word 190"] += word(e, r + 0x190) == r
            weapons[word(e, r + 0x190)] = r
            weapon_models.append(word(e, r + 0x1A0))
        attachments = list_of(e, 0x94)
        for a in attachments:
            claim(word(e, a + 0x194) == a, "an attachment's word 194 is its own place")
            weapons[word(e, a + 0x190)] = a
            totals["attachments with a model in GLOBAL"] += word(e, a + 0x19C) in common.nodes
        for r in records:
            points = list_of(e, r + 0x1E0)
            for p in points:
                claim(word(e, p) == p and all(abs(v) < 100 for v in struct.unpack_from("<6f", e, p + 8)), "a point of a weapon is 20 bytes that begin with its place")
                claim(word(e, p + 4) < len(attachments), "its number is below the number of attachments")
                wrong["a point's number is one of weapons' 13"] += word(e, p + 4) < 13
            claim(len({word(e, p + 4) for p in points}) == len(points), "no weapon has two points for an attachment")
            totals["points"] += len(points)
        # The other lists of records: found by the word that is their own place.
        for at in range(0, len(e) - 0x198, 4):
            if at and word(e, at + 0x194) == at:
                weapons.setdefault(word(e, at + 0x190), at)
    for h in weapon_models:
        claim(h == 0 or h in common.nodes, "a weapon's model is in GLOBAL, or it has none")
    claim(len(weapons) > 60, "weapons were found")

    for path in paths:
        data = path.read_bytes()
        for tag, e in every_entry(data):
            if tag == "ZANM":
                try:
                    animations = list(scripts(e))
                except (struct.error, IndexError):
                    continue
                for symbols, objects, commands in animations:
                    for number, operands in commands:
                        if number not in (0x15, 0x16) or len(operands) < 16:
                            continue
                        first, x, y, z = struct.unpack_from("<I3f", operands)
                        place = first >> 16
                        if place >= 0xF9 or not objects:
                            continue
                        claim(place < len(objects), "the object of a command 15 or 16 is in its script's table")
                        if place >= len(objects):
                            continue
                        symbol = objects[place] >> 8 & 0xFF
                        totals["commands 15 and 16"] += 1
                        if symbol < len(symbols) and symbols[symbol] == PLAYER and path.stem.upper().endswith("_INS"):
                            starts.setdefault(str(path.relative_to(run)), []).append((number, round(x, 2), round(y, 2), round(z, 2)))
                        wrong["counted from 1"] += 0 < place and (objects[place - 1] >> 8 & 0xFF) < len(symbols) and symbols[objects[place - 1] >> 8 & 0xFF] == PLAYER
            if tag != "CHAR":
                continue
            totals["CHAR entries"] += 1
            characters, gear, third = (vector(e, at, 4 + size) for at, size in ((0x24, CHARACTER), (0x38, GEAR), (0x4C, 0x10)))
            claim(None not in (characters, gear, third), "three vectors at 24, 38 and 4C")
            if None in (characters, gear, third):
                continue
            wrong["vectors at 28"] += vector(e, 0x28) is not None
            mounts, count = word(e, 0x60), word(e, 0x64)
            claim(mounts + MOUNT * count <= len(e), "the mounts are in the entry")
            # The models are in the file that goes with this one.
            near = [p for p in paths if p.parent == path.parent and p.name.upper() == f"VCOMMON_{path.stem.upper()}.ZDB"]
            own = Model(near)
            names = {}
            for i in range(count):
                m = mounts + MOUNT * i
                names[word(e, m)] = m
                claim(word(e, m + 4) == 1 and all(abs(v) < 100 for v in struct.unpack_from("<6f", e, m + 0x10)), "a mount is 128 bytes: a name, 1, a bone, a position and angles")
                if near:
                    claim(word(e, m + 0xC) in own.bones, "its bone is a node of a model")
                    wrong["a mount's word 10 as its bone"] += word(e, m + 0x10) in own.bones
                wrong["120 bytes"] += word(e, mounts + 0x120 * i + 4) == 1
            totals["mounts"] += count
            for g in gear:
                claim(word(e, g + 0x20) == g, "a piece of gear is 24 bytes that end with its place")
                claim(word(e, g + 0x14) in names, "its mount is one of the entry's")
                if near:
                    totals["pieces of gear of files that have a VCOMMON_"] += 1
                    if word(e, g + 0x10) not in own.nodes and word(e, g + 0x10) not in common.nodes:
                        missing.append((f"{path.parent.name}/{path.name}", f"{word(e, g + 0xC):08X}", f"{word(e, g + 0x10):08X}"))
            totals["gear"] += len(gear)
            for number, c in enumerate(characters):
                lists = {at: vector(e, c + at) for at in (0x2D8, 0x2EC, 0x300, 0x32C)}
                claim(None not in lists.values(), "a character has vectors at 2D8, 2EC, 300 and 32C")
                if None in lists.values():
                    continue
                claim(all(i < len(gear) for i in lists[0x32C]), "32C: numbers of gear")
                claim(len(lists[0x2D8]) % 2 == 0, "2D8: textures in pairs")
                claim(all(h in weapons or h == NOTHING for h in lists[0x300]), "300: weapons and attachments by their names, or the one for nothing")
                wrong["2EC as weapons"] += bool(lists[0x2EC]) and all(h in weapons for h in lists[0x2EC])
                model = word(e, c + 4)
                if model and near:
                    claim(model in own.nodes, "word 4: a model of the same file, or 0")
                if path.stem.upper() in ("SP", "SP1", "SP2") and number == 0:
                    claim(lists[0x2EC] == (SEAL,) and RIFLE in lists[0x300], "the first character of a mission is a SEAL with the player's rifle")
                totals["characters"] += 1
    for tag, e in ((t, x) for p in paths if p.name.upper().startswith("AUX_") for t, x in every_entry(p.read_bytes()) if t == "BONE"):
        for clip in range(word(e, 0x10), word(e, 0x14), 0x60):
            tracks = [word(e, t) for t in range(word(e, clip), word(e, clip + 4), 16)]
            if tracks:
                totals["clips"] += 1
                totals["clips with a track for the weapon"] += WEAPON_TRACK in tracks
                if WEAPON_TRACK in tracks:
                    claim(HAND in tracks, "a clip that moves the weapon moves the right hand")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        print(f"  control, {what}: {n}")
    for what, n in totals.items():
        print(f"  {n} {what}")
    for piece in missing:
        print("  gear whose model was not found", *piece)
    for file, found in sorted(starts.items()):
        print("  start", file, found)
    claim_starts = len(starts) >= 12 and all(sorted(n for n, *_ in f) == [0x15, 0x16] for f in starts.values())
    print(f"  {'ok ' if claim_starts else 'BAD'} an insertion script that places the player does so once, with a position and a rotation: {len(starts)} files")
    claim_models = len(missing) <= 4
    print(f"  {'ok ' if claim_models else 'BAD'} a piece's model is in the file VCOMMON_ of the same name, or in GLOBAL, for all but 4 at most: {len(missing)} not")
    return 1 if any(bad.values()) or not claim_starts or not claim_models else 0


if __name__ == "__main__":
    sys.exit(main())
