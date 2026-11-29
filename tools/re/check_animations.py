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
            for _, w, f in clips(entry):
                totals["clips"] += 1
                count = (w[1] - w[0]) // TRACK
                claim(w[0] <= w[1] <= len(entry) and (w[1] - w[0]) % TRACK == 0 and count == w[8] >> 16 & 255,
                      "tracks of 16 bytes, as many as byte 22")
                frames = w[8] & 255
                claim(frames > 0 and 0 < f[11] < 100 or frames == count == f[11] == 0, "frames in byte 20 and a length at 2C, or an empty clip")
                totals["empty clips"] += frames == 0
                claim(w[9] not in hashes, "hashes at 24 differ")
                hashes.add(w[9])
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
