#!/usr/bin/env python3
"""usage: check_animations.py DIRECTORY

Check every claim marked confirmed and static in docs/re/animations.md on all BONE entries of FTB2.
"""
import collections
import math
import pathlib
import struct
import sys

from check_actions import raw

CLIP, TRACK = 0x60, 16


def clips(entry):
    """(offset, words, floats) of each clip."""
    begin, end = struct.unpack_from("<2I", entry, 0x10)
    for at in range(begin, end, CLIP):
        yield at, struct.unpack_from("<24I", entry, at), struct.unpack_from("<24f", entry, at)


def blends(entry):
    """{place in the entry of an empty clip: [(offset of a clip, lowest speed, highest speed)]}"""
    out = {}
    for at, w, _ in clips(entry):
        if w[7] and not w[8] & 255:
            count, = struct.unpack_from("<I", entry, w[7] + 4)
            out[at] = [struct.unpack_from("<I2f", entry, w[7] + 16 + 12 * k) for k in range(count)]
    return out


def check_blends(entry, claim, totals):
    begin, end = struct.unpack_from("<2I", entry, 0x20)
    empty = [(at, w) for at, w, _ in clips(entry) if not w[8] & 255]
    claim([w[7] for _, w in empty] == list(range(begin, end, 64)), "an empty clip has a blend, 64 bytes, and they fill the list at 20")
    claim(all(not w[7] for _, w, _ in clips(entry) if w[8] & 255), "a clip that is not empty has none")
    inner = set()
    for at, parts in blends(entry).items():
        head = struct.unpack_from("<16I", entry, struct.unpack_from("<I", entry, at + 0x1C)[0])
        floats = struct.unpack("<16f", struct.pack("<16I", *head))
        claim(1 <= len(parts) <= 3 and not any(head[4 + 3 * len(parts):]), "a blend has one to three clips and is zero after them")
        claim(head[0] == 0xD1D1D1D1, "a blend starts with a marker")
        claim(parts[0][1] <= floats[2] < floats[3] == parts[-1][2], "a blend ends at its last clip's highest speed, and starts at its first's lowest or above")
        totals["blends that start above"] += floats[2] > parts[0][1]
        lows, highs = [p[1] for p in parts], [p[2] for p in parts]
        claim(all(a < b for a, b in zip(lows, highs)) and lows == sorted(lows) and highs == sorted(highs), "speeds go up")
        claim(all(low <= high for low, high in zip(lows[1:], highs)), "neighbours overlap or touch")
        claim(all(a <= b for a, b in zip(highs, lows[2:])), "never three at once")
        for clip, _, _ in parts:
            inner.add(clip)
            w, f = struct.unpack_from("<24I", entry, clip), struct.unpack_from("<24f", entry, clip)
            claim(w[8] & 255 > 0 and f[13] >= 0 and not w[7], "a blend's clip is not empty")
            claim(bool(w[22] >> 20 & 1), "a clip of a blend repeats")
            totals["clips of blends that stay in place"] += f[13] == 0
            claim(abs(f[12] * f[13] - 100 * f[11]) < 0.02 * 100 * f[11] if f[13] else True, "30 is a hundred times the length by what is at 34")
        totals["blends"] += 1
        totals["clips in blends, counted each time"] += len(parts)
    listed = sorted(inner)
    claim(not listed or listed == list(range(end + 16, end + 16 + CLIP * len(listed), CLIP)), "the clips of blends follow the blends after 16 bytes")
    totals["clips of blends"] += len(inner)
    return listed


def main():
    seen, bad, totals = collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for entry in raw(path.read_bytes(), b"BONE"):
            begin, end = struct.unpack_from("<2I", entry, 0x10)
            claim(begin <= end <= len(entry) and (end - begin) % CLIP == 0, "the list at 10 is of clips of 60 bytes")
            hashes = set()
            inner = check_blends(entry, claim, totals)
            for _, w, f in list(clips(entry)) + [(at, struct.unpack_from("<24I", entry, at), struct.unpack_from("<24f", entry, at)) for at in inner]:
                totals["clips"] += 1
                count = (w[1] - w[0]) // TRACK
                claim(w[0] <= w[1] <= len(entry) and (w[1] - w[0]) % TRACK == 0 and count == w[8] >> 16 & 255,
                      "tracks of 16 bytes, as many as byte 22")
                frames = w[8] & 255
                claim(frames > 0 and 0 < f[11] < 100 or frames == count == f[11] == 0, "frames in byte 20 and a length at 2C, or an empty clip")
                totals["empty clips"] += frames == 0
                claim(frames == 0 or 0 < f[15] < 1, "a clip has a time of fading, below a second")
                totals["clips that repeat"] += bool(w[22] >> 20 & 1)
                claim((w[9], frames) not in hashes, "hashes at 24 differ, but for an empty clip and one of its blend")
                hashes.add((w[9], frames))
                bones = set()
                for k in range(count):
                    bone, positions, rotations, counts = struct.unpack_from("<4I", entry, w[0] + TRACK * k)
                    low, high = counts & 0xFFFF, counts >> 16
                    claim(low in (3, 3 * frames) and high in (4, 4 * frames), "one key, or one for each frame")
                    claim(positions + 2 * low <= len(entry) and rotations + 2 * high <= len(entry), "keys are in the entry")
                    claim(bone not in bones, "a clip has one track for a bone")
                    bones.add(bone)
                    values = struct.unpack_from(f"<{high}h", entry, rotations)
                    claim(all(abs(math.hypot(*values[i:i + 4]) - 32767) < 4 for i in range(0, high, 4)), "rotations have length 32767")
                    totals["tracks"] += 1
                    totals["tracks with many positions"] += low > 3
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
