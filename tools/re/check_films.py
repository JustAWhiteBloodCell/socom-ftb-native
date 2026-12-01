#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/films.md against all PMF files under a directory."""
import collections
import pathlib
import struct
import sys

PACK, END, SYSTEM, PADDING, PRIVATE2, VIDEO, SOUND = 0x1BA, 0x1B9, 0x1BB, 0x1BE, 0x1BF, 0x1E0, 0x1BD
UNIT = b"\0\0\0\1\x09"
TICKS, FRAME, SAMPLES = 90000, 3003, 2048


def check(data, claim):
    claim(data[:4] == b"PSMF" and data[4:8] in (b"0012", b"0014"), "PSMF, version 0012 or 0014")
    offset, size = struct.unpack_from(">II", data, 8)
    claim(offset == 0x800 and offset + size == len(data), "the stream starts at 800 and is the rest of the file")
    begin, end = (int.from_bytes(data[at:at + 6], "big") for at in (0x54, 0x5A))
    at, video, sound = offset, bytearray(), bytearray()
    while at + 4 <= len(data):
        code, = struct.unpack_from(">I", data, at)
        if code == PACK:
            at += 14 + (data[at + 13] & 7)
            continue
        if code == END:
            break
        if code not in (SYSTEM, PADDING, PRIVATE2, VIDEO, SOUND):
            claim(False, "only packets of known kinds")
            return
        length, = struct.unpack_from(">H", data, at + 4)
        body = at + 9 + data[at + 8]
        stop = at + 6 + length
        if code in (VIDEO, SOUND):
            claim(at + 9 <= body <= stop <= len(data), "a packet and its header are inside")
        if code == VIDEO:
            video += data[body:stop]
        elif code == SOUND:
            claim(data[body:body + 2] == b"\0\0", "sound is of one stream, and its packets have 4 bytes before it")
            sound += data[body + 4:stop]
        at = stop
    claim(True, "only packets of known kinds")
    units = bytes(video).count(UNIT)
    claim(video.startswith(UNIT), "the picture begins with the mark of a unit")
    claim(abs(units * FRAME - (end - begin)) <= 2 * FRAME, "as many units as the times at 54 and 5A have at 30000/1001 a second, give or take two")
    frames, at = 0, 0
    while at + 8 <= len(sound) and sound[at:at + 2] == b"\x0f\xd0":
        code, = struct.unpack_from(">H", sound, at + 2)
        claim(code == 0x2845 and sound[at + 4:at + 8] == bytes(4), "a frame of sound has 8 bytes before it: 0FD0, 2845 and zeros")
        at += 8 + (code & 0x3FF) * 8 + 8
        frames += 1
    claim(at == len(sound), "sound is frames of 560 bytes, to its end")
    if sound:
        claim(abs(frames * SAMPLES / 44100 - units * FRAME / TICKS) < 0.2, "sound is as long as the picture, to 0.2 s")


def main():
    files = [p for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.suffix.lower() == ".pmf"]
    seen, broken = collections.Counter(), collections.Counter()
    for path in files:
        def claim(ok, what):
            seen[what] += 1
            broken[what] += not ok
        check(path.read_bytes(), claim)
    print(f"{len(files)} files")
    for what, n in seen.items():
        print(f"  {'BAD' if broken[what] else 'ok '} {what}: {n - broken[what]} of {n}")
    return 1 if broken or not files else 0


if __name__ == "__main__":
    sys.exit(main())
