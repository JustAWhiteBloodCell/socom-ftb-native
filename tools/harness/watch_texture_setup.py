#!/usr/bin/env python3
"""Check how the game turns a texture record into graphics commands. Takes an FTB2 ISO and its extracted files.

Stops the game where it first does so, then makes it do the same for every distinct record header on the disc
and compares the commands with docs/re/textures.md. Compares numbers only and reads no image.
"""
import collections
import pathlib
import struct
import sys

from psp import launch

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_parts import entries  # noqa: E402
from check_textures import BITS, records  # noqa: E402

ROUTINE = 0x08B33FA8
# Unused video memory, past the frame buffers. The routine only reads and writes there.
BLOCK, RECORD = 0x04180000, 0x04180200


def headers(directory):
    """Record headers without what differs for every record (class, name, and the words 04 and 1B)."""
    found = collections.Counter()
    for path in sorted(directory.rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for _, _, entry in entries(path.read_bytes()):
            for at, _ in records(entry):
                header = bytearray(entry[at:at + 0x30])
                header[0:12] = bytes(12)
                header[0x1B] = 0
                found[bytes(header)] += 1
    return found


def check(header, block):
    """The names of the expectations that fail, and the blend commands."""
    words = struct.unpack("<12I", header)
    out = struct.unpack("<27I", block)
    form, width, height = words[4], words[5] & 0xFFFF, words[5] >> 16
    image, row = RECORD + 0x30, words[6] & 0xFFFF
    want = {"swizzle (byte 26)": (12, 0xC2000000 | header[0x26]),
            "format (10)": (13, 0xC3000000 | form),
            "address": (14, 0xA0000000 | image & 0xFFFFFF),
            "row width (18)": (15, 0xA8000000 | image >> 24 << 16 | row),
            "size (14)": (16, 0xB8000000 | (height.bit_length() - 1) << 8 | (width.bit_length() - 1)),
            "wrap (28, 29)": (7, 0xC7000000 | header[0x29] << 8 | header[0x28]),
            "dither (bit 4 of 2A)": (0, 0x20000000 | header[0x2A] >> 4 & 1)}
    if words[7]:
        palette = RECORD + words[7]
        want |= {"palette format (20)": (17, 0xC500FF00 | words[8]),
                 "palette address (1C)": (18, 0xB0000000 | palette & 0xFFFFFF),
                 "palette address, high": (19, 0xB1000000 | palette >> 24 << 16),
                 "palette size (24)": (20, 0xC4000000 | header[0x24])}
    bad = [name for name, (at, value) in want.items() if out[at] != value]
    if row != max(width, 128 // BITS[form]):
        bad.append("row width is the width, at least 16 bytes")
    return bad, want.keys(), out[22:26]


def main(disc, directory):
    found = headers(directory)
    seen, bad, blends = collections.Counter(), collections.Counter(), collections.defaultdict(set)
    with launch(disc, stopped=True) as psp:
        psp.run_to(ROUTINE)
        back = psp.register("ra")
        for header, count in found.items():
            words = list(struct.unpack("<12I", header))
            words[3] = RECORD + 0x30
            words[7] = RECORD + words[7] if words[7] else 0
            psp.write(RECORD, struct.pack("<12I", *words))
            psp.write(BLOCK, bytes(0x140))
            for name, value in (("a0", BLOCK), ("a1", RECORD), ("ra", back), ("pc", ROUTINE)):
                psp.set_register(name, value)
            psp.run_to(back)
            wrong, names, blend = check(header, psp.read(BLOCK, 0x6C))
            blends[header[0x27]].add(blend)
            for name in names:
                seen[name] += 1
            for name in wrong:
                bad[name] += 1
    print(f"{len(found)} distinct headers, for {sum(found.values())} records")
    for name in seen:
        print(f"  {'BAD' if bad[name] else 'ok '} {name}: {seen[name] - bad[name]} of {seen[name]}")
    for mode, values in sorted(blends.items()):
        print(f"  reported: byte 27 = {mode} gives", *(" ".join(f"{w:08x}" for w in v) for v in values))
    return 1 if bad or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_texture_setup.py ISO DIRECTORY")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])))
