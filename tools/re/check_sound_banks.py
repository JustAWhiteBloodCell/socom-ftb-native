#!/usr/bin/env python3
"""Check every claim marked confirmed static in docs/re/sound-banks.md against all sound banks under a directory."""
import collections
import pathlib
import re
import struct
import sys

SOUND, GRAIN, TONE, NAME, NAMES_AT, VAG_LINE = 12, 8, 24, 20, 0x98, 16
PARTS = {1: TONE, 9: TONE, 4: 16, 5: 32, 6: 32}  # grains whose low 24 bits are an offset, and what is there
PLAYED = re.compile(rb"0(40+|0+)17?")  # flags of a sample's lines: 1 ends it, and 7 is a line that is not heard
LOOPED = re.compile(rb"02*62+3")  # 4 is where a loop starts, 3 where it goes back
PLAIN = {20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 43, 44}


def check(data, claim):
    version, sections, at, size, samples_at, samples = struct.unpack_from("<6I", data, 0)
    claim(version == 3 and sections == 2, "the file has version 3 and two parts")
    claim(at + size <= samples_at and samples_at + samples <= len(data), "the parts are in the file, in order")
    claim(samples_at + samples == len(data), "samples are the end of the file")
    block = data[at:at + size]
    magic, block_version, flags = struct.unpack_from("<4sII", block, 0)
    claim(magic == b"SBlk" and block_version == 3, "the block has its magic and version 3")
    claim(flags in (4, 0x104), "flags are 4 or 104")
    sounds, grains, count = struct.unpack_from("<3H", block, 0x16)
    first_sound, first_grain, _, sample_size, again, zero, parts, names, zero2 = struct.unpack_from("<9I", block, 0x1C)
    claim(first_sound == 0x40, "sounds start at 40")
    claim(first_grain == first_sound + SOUND * sounds, "grains follow the sounds")
    claim(parts == first_grain + GRAIN * grains, "parts follow the grains")
    claim(sample_size == again == samples, "the block knows the size of the samples, twice")
    claim(zero == zero2 == 0, "words 30 and 3C are zero")
    claim((names != 0) == (flags == 0x104), "names are there with flag 100")
    if parts > len(block):
        return
    used, tones, offsets = 0, set(), set()
    end = names or len(block)
    for i in range(sounds):
        volume, group, pan, n, limit, sound_flags, first = struct.unpack_from("<BBhBBHI", block, first_sound + SOUND * i)
        claim(20 <= volume <= 127, "a sound's volume is 20 to 127")
        claim(pan == 0, "a sound's pan is 0")
        claim(group in (0, 1, 2, 3, 4, 5, 8, 14), "a sound's group is one of eight")
        claim(first == GRAIN * used or n == 0, "grains of sounds follow each other, with none between them")
        claim(n == 0 or first + GRAIN * n <= GRAIN * grains, "a sound's grains are in the table")
        used += n
        depth = 0
        for k in range(n):
            word, delay = struct.unpack_from("<Ii", block, first_grain + first + GRAIN * k)
            kind, value = word >> 24, word & 0xFFFFFF
            claim(kind in PARTS or kind in PLAIN, "a grain's kind is known")
            claim(0 <= delay < 20000, "a delay is 0 to 20000")
            depth += (kind == 21) - (kind == 22)
            claim(depth in (0, 1), "loops end and are not nested")
            if kind in PARTS:
                claim(parts + value + PARTS[kind] <= end, "a grain's part is in the block")
                offsets.add((value, PARTS[kind]))
            if kind in (1, 9):
                tone = struct.unpack_from("<BBbbhBBBBHHHII", block, parts + value)
                claim(tone[12] % VAG_LINE == 0 and tone[13] % VAG_LINE == 0 and tone[13] > 0, "samples are lines of 16 bytes")
                claim(tone[12] + tone[13] <= samples, "a tone's samples are in the file")
                claim(tone[2] < 0, "a tone's center note is negative")
                claim(tone[5] == tone[6] == 0, "a tone has no range of notes")
                tones.add((tone[12], tone[13]))
        claim(depth == 0, "loops end")
    claim(used == grains, "every grain is of one sound")
    claim(len(tones) <= count, "the number of samples is at least what tones use")
    position = 0
    for offset, length in sorted(offsets):
        claim(offset == position, "parts follow each other")
        position = offset + length
    claim(parts + position == end, "parts end where names start, or the block ends")
    for offset, length in sorted(tones):
        sample = data[samples_at + offset:samples_at + offset + length]
        lines = [sample[i:i + 2] for i in range(0, length, VAG_LINE)]
        claim(all(line[0] >> 4 < 5 and line[0] & 15 < 13 for line in lines), "a line's filter is below 5 and its shift below 13")
        marks = bytes(line[1] + 48 for line in lines)
        claim(PLAYED.fullmatch(marks) or LOOPED.fullmatch(marks), "a sample's flags are of one played once or of a loop")
    if names:
        table = names + NAMES_AT
        claim(table <= len(block), "names fit")
        seen = {}
        for place in range(table, len(block) - NAME + 1, NAME):
            text, index = struct.unpack_from("<16sI", block, place)
            name = text.split(b"\0")[0]
            if name:
                claim(index < sounds, "a name is of a sound of the block")
                seen[index] = name
        claim(set(seen) == set(range(sounds)), "every sound has a name")


def main():
    files = [p for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.suffix.lower() == ".bnk"]
    seen, broken, where, failed = collections.Counter(), collections.Counter(), {}, 0
    for path in files:
        bad = set()

        def claim(ok, what):
            seen[what] += 1
            if not ok:
                broken[what] += 1
                bad.add(what)
                where.setdefault(what, path.name)

        check(path.read_bytes(), claim)
        failed += bool(bad)
    print(f"{len(files)} files, {failed} break a claim")
    for what, n in seen.items():
        print(f"  {'ok ' if not broken[what] else 'BAD'} {what}: {n - broken[what]} of {n} {where.get(what, '')}")
    return 1 if failed or not files else 0


if __name__ == "__main__":
    sys.exit(main())
