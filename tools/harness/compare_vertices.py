#!/usr/bin/env python3
"""Compare our vertex decoder with PPSSPP's graphics unit. Takes an FTB2 ISO and the vertex_decode program.

As compare_pixels.py, but draws through the 3D pipeline: 256 small quads, each with one random texture coordinate
and color at all corners, for every vertex format on the disc. The texture is a map of itself, so the picture
tells which texel each quad used, and a second picture which color. Needs no game data.
"""
import pathlib
import random
import struct
import subprocess
import sys
import tempfile

from compare_pixels import ENQUEUE, LIST, STRIDE, TEXTURE, VERTICES
from psp import ROOT, launch

FORMATS = (0x1BE, 0x1A2, 0x103A2, 0x83A2, 0xC3BA, 0x103BA, 0x183BA, 0x3BA, 0x143BA, 0x43BA, 0xC3A2, 0x183A2, 0x1C3BA,
           0x83BA, 0x43A2, 0x143A2)
TEXEL, COLOR, GRID, CELL = 0x04100000, 0x04180000, 16, 8
SCALE, OFFSET = (1.7109375, 0.6875), (0.30078125, -0.4453125)


def ge_float(value):
    return struct.unpack("<I", struct.pack("<f", value))[0] >> 8


def vertices(vtype, rnd):
    weights, color = (vtype >> 14 & 7) + 1 if vtype >> 9 & 3 else 0, vtype >> 2 & 7
    out = bytearray()
    for quad in range(GRID * GRID):
        x, y = quad % GRID * CELL, quad // GRID * CELL
        uv, tint = struct.pack("<2H", rnd.randrange(65536), rnd.randrange(65536)), rnd.randbytes(4)
        for dx, dy in ((0, 0), (CELL, 0), (0, CELL), (CELL, CELL)):
            v = bytearray(([128] + [0] * 7)[:weights])
            v += bytes(len(v) % 2) + uv
            if color:
                v += bytes(-len(v) % (4 if color == 7 else 2)) + tint[:4 if color == 7 else 2]
            v += bytes(3)
            v += bytes(-len(v) % 4) + struct.pack("<3f", (x + dx - 256) / 256, (y + dy - 128) / 128, 0)
            out += v
    return bytes(out)


def commands(vtype):
    out = [0x13000000]
    out += [n << 24 for n in (0x17, 0x1C, 0x1D, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x27, 0x28, 0xD3, 0xE8, 0xE9)]
    out += [0xE7000001, 0xD2000003, 0x15000000, 0x16000000 | 271 << 10 | 479, 0xD4000000, 0xD5000000 | 271 << 10 | 479]
    identity = [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0]
    for start, data in ((0x3A, 0x3B), (0x3C, 0x3D)):
        out += [start << 24] + [data << 24 | ge_float(x) for x in identity]
    out += [0x2A000000] + [0x2B000000 | ge_float(x) for x in identity * 8]
    out += [0x3E000000] + [0x3F000000 | ge_float(float(i % 5 == 0)) for i in range(16)]
    # Screen position is 256 x + 256 by 128 y + 128, around the middle of the hardware's space.
    out += [c << 24 | ge_float(x) for c, x in ((0x42, 256.0), (0x43, 128.0), (0x44, 1.0), (0x45, 2048.0), (0x46, 2048.0), (0x47, 0.0))]
    out += [0x4C000000 | (2048 - 256) * 16, 0x4D000000 | (2048 - 128) * 16, 0xD6000000, 0xD700FFFF]
    out += [0xC2000000, 0xC3000003, 0xA0000000 | TEXTURE & 0xFFFFFF, 0xA8000000 | TEXTURE >> 24 << 16 | 256, 0xB8000808,
            0xC6000000, 0xC7000000, 0xC8000000, 0xC9000103, 0xC0000000, 0xCB000000, 0x50000001, 0x55000000, 0x580000FF]
    out += [c << 24 | ge_float(x) for c, x in ((0x48, SCALE[0]), (0x49, SCALE[1]), (0x4A, OFFSET[0]), (0x4B, OFFSET[1]))]
    for target, textured in ((TEXEL, 1), (COLOR, 0)):
        out += [0x9C000000 | target & 0xFFFFFF, 0x9D000000 | target >> 24 << 16 | STRIDE, 0x1E000000 | textured,
                0x10000000 | VERTICES >> 24 << 16, 0x12000000 | vtype, 0x01000000 | VERTICES & 0xFFFFFF]
        out += [0x04040004] * (GRID * GRID)
    return struct.pack(f"<{len(out) + 2}I", *out, 0x0F000000, 0x0C000000)


def mesh(vtype, data):
    """The vertices as a mesh object, for our parser."""
    weights = (vtype >> 14 & 7) + 1 if vtype >> 9 & 3 else 0
    head = bytearray(0x1C0)
    struct.pack_into("<5I", head, 0x6C, 0x80, 1, 0, 0xFFFFFFFF, 4)
    struct.pack_into("<I", head, 0x80, 0x20000000)
    words = [0x12000000 | vtype] + [0x04040004] * (GRID * GRID) + [0x0B000000]
    head += struct.pack(f"<{len(words)}I", *words)
    head += bytes(-len(head) % 64) + bytes(range(weights))
    return bytes(head + bytes(-len(head) % 4)) + data


def main(disc, program):
    rnd, failed = random.Random(2), 0
    texture = b"".join(struct.pack("<4B", x, y, 0, 255) for y in range(256) for x in range(256))
    with tempfile.TemporaryDirectory(dir=ROOT / ".harness") as work, launch(disc, stopped=True, graphics="software") as psp:
        psp.run_to(ENQUEUE)
        state = pathlib.Path(work) / "enqueue.ppst"
        psp.save(state)
        for vtype in FORMATS:
            data = vertices(vtype, rnd)
            source = pathlib.Path(work) / "mesh"
            source.write_bytes(mesh(vtype, data))
            text = subprocess.run(["flatpak", "run", f"--filesystem={ROOT}", f"--command={program}", "org.freedesktop.Sdk",
                                   str(source)], check=True, capture_output=True, text=True).stdout
            ours = [[float(x) for x in line.split()] for line in text.splitlines()]
            psp.write(TEXTURE, texture)
            psp.write(VERTICES, data)
            psp.write(LIST, commands(vtype))
            for target in (TEXEL, COLOR):
                psp.write(target, b"\x55" * (STRIDE * 4 * GRID * CELL))
            psp.set_register("a0", LIST)
            psp.set_register("a1", 0)
            psp.run_for(50_000)
            texels = psp.read(TEXEL, STRIDE * 4 * GRID * CELL)
            colors = psp.read(COLOR, STRIDE * 4 * GRID * CELL)
            compared = wrong_uv = wrong_color = wrong_place = 0
            for quad in range(GRID * GRID):
                v = ours[4 * quad]
                want = [(v[3 + i] * SCALE[i] + OFFSET[i]) * 256 for i in (0, 1)]
                # Our decoder says where the quad is, too.
                px, py = int(v[0] * 256 + 256 + CELL // 2), int(v[1] * 128 + 128 + CELL // 2)
                at = (py * STRIDE + px) * 4
                wrong_place += (px, py) != (quad % GRID * CELL + CELL // 2, quad // GRID * CELL + CELL // 2)
                if vtype >> 2 & 7:
                    wrong_color += [int(x) for x in v[5:8]] != list(colors[at:at + 3])
                # Within 1/16 of the border between two texels the graphics unit's own rounding decides.
                if all(1 / 16 < t % 1 < 15 / 16 for t in want):
                    compared += 1
                    wrong_uv += [int(t // 1) % 256 for t in want] != list(texels[at:at + 2])
            ok = compared > 150 and not wrong_uv and not wrong_color and not wrong_place
            failed += not ok
            print(f"  {'ok ' if ok else 'BAD'} format {vtype:05X}: {compared - wrong_uv} of {compared} texture coordinates, "
                  + (f"{GRID * GRID - wrong_color} of {GRID * GRID} colors" if vtype >> 2 & 7 else "no colors"), flush=True)
            psp.load(state)
    print(f"{len(FORMATS) - failed} of {len(FORMATS)} formats equal")
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: compare_vertices.py ISO VERTEX_DECODE")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]).resolve()))
