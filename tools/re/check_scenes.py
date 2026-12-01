#!/usr/bin/env python3
"""usage: check_scenes.py DIRECTORY (the extracted files of FTB2)

Check the motion tracks of ZANM entries, which scenes and moving objects have (docs/re/scenes.md)."""
import collections
import math
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
from check_gameplay_script import animations, blocks, commands, entries, header  # noqa: E402

HEAD, KEY, MOVES, TURNS = 0x28, 12, 1, 2
SMALL, LARGE = (24, 32), (72, 80)
SI_SCRIPT, PARTS = 0x1D, 15


def tracks(entry):
    word = header(entry)
    begin, end = word(9), word(10)
    return struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin) if begin < end <= len(entry) and (end - begin) % 4 == 0 else ()


def keys(entry, at):
    """[(flags, begin, end, position or None, rotation or None)], or None if they are not used up."""
    head = struct.unpack_from("<10I", entry, at)
    moves, turns, count, size, place = head[4], head[5], head[7], head[8], head[9]
    end, out = place + size, []
    if not at + HEAD <= place < at + HEAD + 16 or end > len(entry):
        return None
    while place < end and len(out) < count:
        flags, begin, until = struct.unpack_from("<I2f", entry, place)
        place += KEY
        if flags > 3 or not 0 <= begin <= until < 600:
            return None
        parts = []
        for bit, length in ((MOVES, moves), (TURNS, turns)):
            parts.append(struct.unpack_from(f"<{length // 4}f", entry, place) if flags & bit else None)
            place += length if flags & bit else 0
        out.append((flags, begin, until, *parts))
    return out if place == end and len(out) == count else None


def moved(key, after):
    if len(key) == 6:
        return [key[i] + key[3 + i] * after for i in range(3)]
    return [sum(key[6 + 4 * i + k] * after ** k for k in range(4)) for i in range(3)]


def turned(key, after):
    if len(key) == 8:
        v = [c * after for c in key[4:7]]
    else:
        v = [sum(key[8 + 4 * i + k] * after ** k for k in range(4)) for i in range(3)]
    n = math.hypot(*v)
    s = math.sin(n) / n if n > 1e-9 else 1.0
    x1, y1, z1, w1 = *(c * s for c in v), math.cos(n)
    x2, y2, z2, w2 = key[:4]
    return w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2, w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2, w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2, w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2


def main():
    seen, bad, reported = (collections.Counter() for _ in range(3))

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.upper() != ".ZDB":
            continue
        for _, entry in entries(path.read_bytes(), b"ZANM"):
            found = tracks(entry)
            reported["entries with tracks"] += bool(found)
            for at in found:
                read = keys(entry, at)
                claim(read is not None, "a track: its keys, of the sizes in its head, are used up, as many as it says")
                if read is None:
                    continue
                sizes = struct.unpack_from("<10I", entry, at)[3:6]
                claim(sizes in ((24, *SMALL), (72, *LARGE)), "keys have 24 and 32 bytes, or 72 and 80")
                last = {}
                for _, begin, until, position, rotation in read:
                    for name, part, at_, scale in (("position", position, moved, None), ("rotation", rotation, turned, 1)):
                        if part is None:
                            continue
                        if name == "rotation":
                            claim(abs(math.hypot(*part[:4]) - 1) < 1e-5, "a rotation is a unit quaternion")
                        if name in last and abs(last[name][1] - begin) < 1e-3:
                            was = last[name][2]
                            now = at_(was, last[name][1] - last[name][0])
                            if name == "position":
                                size = math.dist(was[:3], part[:3])
                                if size > 0.5:
                                    claim(math.dist(now, part[:3]) < 0.02 * size, f"a position key of {4 * len(part)} bytes goes to the next one")
                            else:
                                turn = 2 * math.acos(min(1, abs(sum(a * b for a, b in zip(was[:4], part[:4])))))
                                if turn > 0.02:
                                    claim(2 * math.acos(min(1, abs(sum(a * b for a, b in zip(now, part[:4]))))) < 0.05 * turn, f"a rotation key of {4 * len(part)} bytes goes to the next one")
                        last[name] = begin, until, part
                reported["tracks"] += 1
                reported["keys"] += len(read)
            for animation in animations(entry):
                for at, length in blocks(entry, animation):
                    for c, number, words, _ in commands(entry, at + 0x1C, at + length):
                        if number == SI_SCRIPT:
                            operands = struct.unpack_from(f"<{words - 1}I", entry, c + 4)
                            parts = operands[0]
                            claim(len(operands) == 1 + PARTS * parts and operands[1] == 0xF00000, "SI_SCRIPT: a number of parts, then 15 words each, the first F00000")
                            claim(all(operands[2 + PARTS * i] >> 16 < len(found) for i in range(parts)), "each names a track of its entry")
    for what, n in sorted(seen.items()):
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in reported.items():
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_scenes.py DIRECTORY")
    sys.exit(main())
