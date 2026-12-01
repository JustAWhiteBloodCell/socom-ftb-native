#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/sound-list.md. Takes the directory of an extracted disc (FTB2)."""
import collections
import pathlib
import struct
import sys
import zlib

SETTINGS, ALIGN = 20, 0x800


def entry(zdb, kind):
    count, = struct.unpack_from("<I", zdb, 0xC4)
    start, = struct.unpack_from("<I", zdb, 0x10)
    for i in range(count):
        row = zdb[0xC8 + 88 * i:0xC8 + 88 * (i + 1)]
        if row[64:68] == kind:
            offset, size = struct.unpack_from("<II", row, 0x48)
            return zdb[start + offset:start + offset + size]
    return b""


def archive(path):
    with path.open("rb") as file:
        head = file.read(0x64)
        count, text, pointer = struct.unpack_from("<3I", head, 4)
        rest = file.read(text + count * 16)
        base = (0x64 + len(rest) + ALIGN - 1) // ALIGN * ALIGN
        for i in range(1, count):
            name, offset, size, _ = struct.unpack_from("<4I", rest, text + 16 * i)
            name = rest[name - pointer:rest.index(b"\0", name - pointer)]
            if name != b"padding":
                file.seek(base + offset)
                yield name, file.read(min(size, 256))


def bank_names(path):
    data = path.read_bytes()
    at, size = struct.unpack_from("<II", data, 8)
    block = data[at:at + size]
    names, = struct.unpack_from("<I", block, 0x38)
    for place in range(names + 0x98 if names else len(block), len(block) - 19, 20):
        name = block[place:place + 16].split(b"\0")[0]
        if name:
            yield name


def main():
    root = pathlib.Path(sys.argv[1])
    sounds = next(root.rglob("SOUNDS/VAGSTORE.ZAR")).parent
    data = entry(next(root.rglob("GLOBAL.ZDB")).read_bytes(), b"ZSND")
    failed = 0

    def claim(ok, what):
        nonlocal failed
        failed += not ok
        print(f"  {'ok ' if ok else 'BAD'} {what}")

    head = struct.unpack_from("<20I", data, 0)
    count, (settings, number, table) = head[0], head[17:20]
    claim(count == 7413, "7,413 sounds")
    claim(all(0x60 < at < len(data) for at in head[1:17]), "16 tables inside")
    claim(settings == 0x60 and settings + SETTINGS * number == table, "settings of 20 bytes lie before the table of sounds")
    at = struct.unpack_from(f"<{count}I", data, table)
    claim(all(a + 32 <= b for a, b in zip(at, at[1:])) and at[0] >= table + 4 * count, "offsets ascend, 32 bytes apart or more, and begin after the table")
    rows = [struct.unpack_from("<5I", data, a) for a in at]
    claim(all(a[1] < b[1] for a, b in zip(rows, rows[1:])), "hashes ascend")
    kinds = collections.Counter(row[0] for row in rows)
    claim(sorted(kinds.values()) == [6, 29, 99, 730, 771, 5778], "six kinds")
    claim(all((row[4] - settings) % SETTINGS == 0 and settings <= row[4] < table for row in rows), "every sound has settings")
    names = {zlib.crc32(n) for p in sorted(sounds.glob("*.BNK")) for n in bank_names(p)}
    bank = {kind for kind, n in kinds.items() if n == 771}
    known = [row for row in rows if row[1] in names]
    claim(len(names) == 608 and len(known) == 524 and {row[0] for row in known} == bank, "524 of 608 names of banks are sounds, all of one kind")
    streams = {kind for kind, n in kinds.items() if n in (5778, 6)}
    used = [row[2] for row in rows if row[0] in streams]
    claim(all(row[2] == 0 for row in rows if row[0] not in streams), "only streams have a file")
    files, formats = {}, collections.Counter()
    for name in ("VAGSTORE.ZAR", "VAGS_ENG.ZAR"):
        for file, start in archive(sounds / name):
            files[zlib.crc32(file)] = file
            if start[:4] == b"RIFF":
                form, channels, rate, _, frame = struct.unpack_from("<HHIIH", start, 20)
                formats[form, rate, frame] += 1
    found = sum(h in files for h in used)
    claim(len(used) == 5784 and found == 5162, f"{found} of {len(used)} streams name a file of the archives")
    claim(sum(formats.values()) == 5633 and formats[0xFFFE, 44100, 376] == 5628 and all(f[:2] == (0xFFFE, 44100) for f in formats),
          "5,633 files are ATRAC3plus at 44,100 Hz, 5,628 of them with frames of 376 bytes")
    listed = {row[1] for row in rows}
    zdb = next(root.rglob("GLOBAL.ZDB")).read_bytes()
    weapons, floors = entry(zdb, b"WEAP"), entry(zdb, b"MATL")
    begin, end = struct.unpack_from("<II", weapons, 0xB4)
    sorts = collections.defaultdict(list)
    for at in struct.unpack_from(f"<{(end - begin) // 4}I", weapons, begin):
        sort, name = struct.unpack_from("<I", weapons, at + 0x18)[0] & 0x3FF, struct.unpack_from("<I", weapons, at + 0x20)[0]
        sorts[sort].append(name in listed)
    claim(all(sorts[0x149]) and all(sorts[0x14A]) and (len(sorts[0x149]), len(sorts[0x14A])) == (38, 110),
          "148 effects of weapons with the sorts 149 and 14A name sounds")
    claim(sum(sorts[0x144]) == 24 and len(sorts[0x144]) == 25 and sum(sorts[0x200]) == 25 and len(sorts[0x200]) == 27, "49 of 52 with 144 and 200 do")
    claim(not any(any(sorts[sort]) for sort in (0x14, 0x18, 0x80, 0xC0)), "none of those that are known to be seen does")
    begin, end = struct.unpack_from("<II", weapons, 0x64)
    reloads = [struct.unpack_from("<I", weapons, struct.unpack_from("<I", weapons, at + 0x19C)[0] + 0x3C)[0] for at in struct.unpack_from(f"<{(end - begin) // 4}I", weapons, begin)]
    claim(len(reloads) == 53 and all(name in listed for name in reloads if name in names) and sum(name in listed for name in reloads) >= 30,
          f"{sum(name in listed for name in reloads)} of 53 weapons name a sound at 3C of their parameters")
    start, = struct.unpack_from("<I", floors, 0x1C)
    steps = collections.Counter()
    for i in range(51):
        for k in range(4, 92, 4):
            steps[k] += struct.unpack_from("<I", floors, start + 92 * i + k)[0] in listed
    claim({k for k, n in steps.items() if n} == {4, 8, 12, 16, 20} and sum(steps.values()) == 109, "109 sounds of materials, all at 4 to 14")
    said = [row for row in rows if row[3]]
    locz = entry(next(root.rglob("STATES.ZDB")).read_bytes(), b"LOCZ")
    texts = set(struct.unpack_from(f"<{(len(locz) - struct.unpack_from('<I', locz, 0x28)[0]) // 8 * 2}I", locz, struct.unpack_from("<I", locz, 0x28)[0])[::2])
    claim(len(said) == 321 and all(row[3] in texts and kinds[row[0]] == 5778 for row in said), "321 streams name a text of the table, and nothing else does")
    claim({data[row[4] + 7] for row in rows if kinds[row[0]] == 5778 and not row[3]} == {3} and {data[row[4] + 7] for row in said} == {*range(1, 13), 14},
          "byte 7 of the settings is 3 for other streams, and 1 to 14 for those")
    banks = 0
    for path in sorted(root.rglob("*.ZDB")):
        bank = entry(path.read_bytes(), b"BANK")
        number = struct.unpack_from("<I", bank, 0x10)[0] if bank else 0
        banks += number
        if number > 4 or any(not bank[0x14 + 28 * i:0x24 + 28 * i].split(b"\0")[0].replace(b"_", b"").isalnum() for i in range(number)):
            claim(False, f"{path.name}: banks of a mission")
    claim(banks > 500, f"{banks} names of banks, up to four a mission")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
