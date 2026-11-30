#!/usr/bin/env python3
"""Compare our lighting with PPSSPP's graphics unit. Takes an FTB2 ISO and the light_vertices program.

As compare_vertices.py: 256 small quads, each with one random normal, lit by two directional lights as the game sets
them. Needs no game data.
"""
import pathlib
import random
import struct
import subprocess
import sys

from compare_pixels import ENQUEUE, LIST, STRIDE, VERTICES
from compare_vertices import CELL, GRID, ge_float
from psp import ROOT, launch

TARGET, VTYPE = 0x04100000, 0x1A0  # 8-bit normals, float positions


def commands(directions, colors, ambient, material, brightness):
    def rgb(c):
        return c[2] << 16 | c[1] << 8 | c[0]

    out = [0x13000000]
    out += [n << 24 for n in (0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x27, 0x28, 0xD3, 0xE8, 0xE9, 0x1A, 0x1B, 0x51, 0x53, 0x54, 0x5E)]
    out += [0xE7000001, 0xD2000003, 0x15000000, 0x16000000 | 271 << 10 | 479, 0xD4000000, 0xD5000000 | 271 << 10 | 479]
    identity = [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0]
    for start, data in ((0x3A, 0x3B), (0x3C, 0x3D)):
        out += [start << 24] + [data << 24 | ge_float(x) for x in identity]
    out += [0x3E000000] + [0x3F000000 | ge_float(float(i % 5 == 0)) for i in range(16)]
    out += [c << 24 | ge_float(x) for c, x in ((0x42, 256.0), (0x43, 128.0), (0x44, 1.0), (0x45, 2048.0), (0x46, 2048.0), (0x47, 0.0))]
    out += [0x4C000000 | (2048 - 256) * 16, 0x4D000000 | (2048 - 128) * 16, 0xD6000000, 0xD700FFFF, 0x50000001]
    out += [0x17000001, 0x18000001, 0x19000001, 0x5C000000 | rgb(ambient), 0x5D0000FF, 0x55000000 | rgb(material), 0x580000FF,
            0x56000000 | round(brightness * 255) * 0x10101, 0x57000000]
    for i in (0, 1):
        out += [(0x5F + i) << 24] + [(0x63 + 3 * i + k) << 24 | ge_float(directions[i][k]) for k in range(3)]
        out += [(0x7B + 3 * i) << 24 | ge_float(1.0), (0x7C + 3 * i) << 24, (0x7D + 3 * i) << 24]
        out += [(0x8F + 3 * i) << 24, (0x90 + 3 * i) << 24 | rgb(colors[i]), (0x91 + 3 * i) << 24]
    out += [0x9C000000 | TARGET & 0xFFFFFF, 0x9D000000 | TARGET >> 24 << 16 | STRIDE, 0x10000000 | VERTICES >> 24 << 16,
            0x12000000 | VTYPE, 0x01000000 | VERTICES & 0xFFFFFF]
    out += [0x04040004] * (GRID * GRID)
    return struct.pack(f"<{len(out) + 2}I", *out, 0x0F000000, 0x0C000000)


def main(disc, program):
    rnd, failed, cases = random.Random(3), 0, 8
    with launch(disc, stopped=True, graphics="software") as psp:
        psp.run_to(ENQUEUE)
        state = ROOT / ".harness" / "compare_lighting.ppst"
        psp.save(state)
        for case in range(cases):
            directions = [[rnd.uniform(-300, 300) for _ in range(3)] for _ in (0, 1)]
            colors = [[rnd.randrange(256) for _ in range(3)] for _ in (0, 1)]
            ambient, material = [rnd.randrange(256) for _ in range(3)], [rnd.randrange(256) for _ in range(3)]
            brightness = rnd.randrange(256) / 255
            normals = [[rnd.randrange(-128, 128) for _ in range(3)] for _ in range(GRID * GRID)]
            data = bytearray()
            for quad, normal in enumerate(normals):
                x, y = quad % GRID * CELL, quad // GRID * CELL
                for dx, dy in ((0, 0), (CELL, 0), (0, CELL), (CELL, CELL)):
                    data += struct.pack("<3bx3f", *normal, (x + dx - 256) / 256, (y + dy - 128) / 128, 0)
            numbers = [*directions[0], *directions[1], *(c / 255 for c in colors[0] + colors[1] + ambient), *material, brightness]
            text = " ".join(map(repr, numbers)) + "\n" + "\n".join(" ".join(map(str, n)) for n in normals) + "\n"
            ours = subprocess.run(["flatpak", "run", f"--filesystem={ROOT}", f"--command={program}", "org.freedesktop.Sdk"],
                                  input=text, check=True, capture_output=True, text=True).stdout.split()
            psp.write(VERTICES, bytes(data))
            psp.write(LIST, commands(directions, colors, ambient, material, brightness))
            psp.write(TARGET, b"\x55" * (STRIDE * 4 * GRID * CELL))
            psp.set_register("a0", LIST)
            psp.set_register("a1", 0)
            psp.run_for(50_000)
            theirs = psp.read(TARGET, STRIDE * 4 * GRID * CELL)
            worst = off = 0
            for quad in range(GRID * GRID):
                at = ((quad // GRID * CELL + CELL // 2) * STRIDE + quad % GRID * CELL + CELL // 2) * 4
                for k in range(3):
                    difference = abs(int(ours[3 * quad + k]) - theirs[at + k])
                    worst, off = max(worst, difference), off + (difference > 0)
            ok = worst <= 2
            failed += not ok
            print(f"  {'ok ' if ok else 'BAD'} case {case}: {off} of {3 * GRID * GRID} values differ, by at most {worst}", flush=True)
            psp.load(state)
        state.unlink()
    print(f"{cases - failed} of {cases} within 2")
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: compare_lighting.py ISO LIGHT_VERTICES")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]).resolve()))
