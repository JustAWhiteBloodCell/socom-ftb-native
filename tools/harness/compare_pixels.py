#!/usr/bin/env python3
"""Compare our texture decoder with PPSSPP's graphics unit. Takes an ISO and the texture_decode program.

Waits for the game's first display list and replaces it with one that draws a texture of random bytes, pixel for
pixel, into unused video memory: once for the colors, and once blended with white so that alpha can be read.
Needs no game data: the game only starts the graphics unit for us.
"""
import itertools
import pathlib
import random
import struct
import subprocess
import sys
import tempfile

from psp import ROOT, launch

ENQUEUE = 0x08C8A038  # FTB2's import of the call that starts a display list
LIST, VERTICES, TEXTURE = 0x09F00000, 0x09F01000, 0x09F10000
COLOR, ALPHA, STRIDE = 0x04180000, 0x041A0000, 512
BITS = {0: 16, 1: 16, 2: 16, 3: 32, 4: 4, 5: 8, 8: 4, 9: 8, 10: 8}
COLORS = {4: 16, 5: 256}
NAMES = {0: "565", 1: "5551", 2: "4444", 3: "8888", 4: "4-bit", 5: "8-bit", 8: "DXT1", 9: "DXT3", 10: "DXT5"}


def row_width(form, width):
    return width if form >= 8 and width == 8 else max(width, 128 // BITS[form])


def record(form, swizzled, width, height, palette_format, rnd):
    row = row_width(form, width)
    image = rnd.randbytes(row * BITS[form] // 8 * height)
    colors = COLORS.get(form, 0)
    palette = rnd.randbytes(colors * (4 if palette_format == 3 else 2))
    header = struct.pack("<12I", 0, 0, 0, 0x30, form, width | height << 16, row, 0x30 + len(image) if colors else 0,
                         palette_format, swizzled << 16 | len(palette) // 32, 0, 0)
    return header + image + palette


def commands(form, swizzled, width, height, palette_format, offset):
    def address(low, high, value, extra=0):
        return [low << 24 | value & 0xFFFFFF, high << 24 | value >> 24 << 16 | extra]

    row = row_width(form, width)
    out = [0x13000000]
    # Lighting, clipping, culling, fog, dither, blend, alpha, depth, stencil, color and logic tests, masks off.
    out += [n << 24 for n in (0x17, 0x1C, 0x1D, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x27, 0x28, 0xD3, 0xE8, 0xE9, 0xE7)]
    out += [0x1E000001, 0xD2000003, 0x15000000, 0x16000000 | (height - 1) << 10 | (width - 1),
            0xD4000000, 0xD5000000 | (height - 1) << 10 | (width - 1), 0xC2000000 | swizzled, 0xC3000000 | form]
    out += address(0xA0, 0xA8, TEXTURE + 0x30, row)
    out += [0xB8000000 | (height.bit_length() - 1) << 8 | (width.bit_length() - 1), 0xC6000000, 0xC7000000, 0xC8000000,
            0xC9000103, 0xCB000000]
    if offset:
        out += [0xC5000000 | 0xFF00 | palette_format] + address(0xB0, 0xB1, TEXTURE + offset)
        out += [0xC4000000 | COLORS[form] * (4 if palette_format == 3 else 2) // 32]
    for target, blend in ((COLOR, []), (ALPHA, [0x21000001, 0xDF00002A, 0xE0000000, 0xE1000000])):
        out += address(0x9C, 0x9D, target, STRIDE) + blend
        out += [0x10000000 | VERTICES >> 24 << 16, 0x12800102, 0x01000000 | VERTICES & 0xFFFFFF, 0x04060002]
    return struct.pack(f"<{len(out) + 2}I", *out, 0x0F000000, 0x0C000000)


def draw(psp, data, case):
    form, swizzled, width, height, palette_format = case
    offset, = struct.unpack_from("<I", data, 0x1C)
    psp.write(TEXTURE, data)
    psp.write(VERTICES, struct.pack("<10h", 0, 0, 0, 0, 0, width, height, width, height, 0))
    psp.write(LIST, commands(form, swizzled, width, height, palette_format, offset))
    psp.write(COLOR, bytes(STRIDE * 4 * height))
    psp.write(ALPHA, b"\xff" * (STRIDE * 4 * height))
    psp.set_register("a0", LIST)
    psp.set_register("a1", 0)
    psp.run_for(50_000)
    out = bytearray()
    for y in range(height):
        color = psp.read(COLOR + y * STRIDE * 4, width * 4)
        alpha = psp.read(ALPHA + y * STRIDE * 4, width * 4)
        for x in range(0, width * 4, 4):
            out += color[x:x + 3] + alpha[x:x + 1]
    return bytes(out)


def main(disc, program):
    rnd, failed = random.Random(1), 0
    cases = [(form, swizzled, width, height, palette_format)
             for form, swizzled, (width, height) in itertools.product(BITS, (0, 1), ((128, 64), (16, 16), (32, 8)))
             for palette_format in (range(4) if form in COLORS else (0,))
             if not (form >= 8 and swizzled)]
    # As small as the interface's smallest, with rows that are not padded.
    cases += [(form, 0, 8, 8, 0) for form in (8, 9, 10)]
    (ROOT / ".harness").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / ".harness") as work, launch(disc, stopped=True, graphics="software") as psp:
        psp.run_to(ENQUEUE)
        state = pathlib.Path(work) / "enqueue.ppst"
        psp.save(state)
        for case in cases:
            data = record(*case, rnd)
            source, target = pathlib.Path(work) / "record", pathlib.Path(work) / "rgba"
            source.write_bytes(data)
            subprocess.run(["flatpak", "run", f"--filesystem={ROOT}", f"--command={program}", "org.freedesktop.Sdk",
                            str(source), str(target)], check=True)
            ours, theirs = target.read_bytes(), draw(psp, data, case)
            wrong = sum(a != b for a, b in zip(ours, theirs))
            worst = max((abs(a - b) for a, b in zip(ours, theirs)), default=0)
            same = len(ours) == len(theirs) and not wrong and any(theirs)
            failed += not same
            form, swizzled, width, height, palette_format = case
            print(f"  {'ok ' if same else 'BAD'} {NAMES[form]}{' ' + NAMES[palette_format] if form in COLORS else ''} "
                  f"{width}x{height} {'swizzled' if swizzled else 'plain'}" + ("" if same else f": {wrong} of {len(ours)} bytes differ, by up to {worst}"),
                  flush=True)
            psp.load(state)
    print(f"{len(cases) - failed} of {len(cases)} equal")
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: compare_pixels.py ISO TEXTURE_DECODE")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]).resolve()))
