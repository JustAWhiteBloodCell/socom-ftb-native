#!/usr/bin/env python3
"""Check docs/re/fog.md. Takes as watch_levels.py: an FTB2 ISO, its extracted files and a save state in a mission.

In one frame: the fog commands must be what the level's UNIV entry says, and be on for exactly the state blocks that
say so on disc. Then PPSSPP's graphics unit draws quads at many distances in that fog, which must be seen as the
formula says. Compares numbers only.
"""
import collections
import pathlib
import struct
import sys

from compare_pixels import ENQUEUE, LIST, STRIDE, VERTICES
from compare_vertices import CELL, GRID, ge_float
from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_levels import draws, float24, level_in

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_levels import word  # noqa: E402
from check_lighting import fog_of, universes  # noqa: E402

ON, COLOR, END, SLOPE, TARGET = 0x1F, 0xCF, 0xCD, 0xCE, 0x04100000


def fogged_quads(psp, color, start, end):
    """Draws red quads, each farther away than the one before. Yields (distance, seen color)."""
    out = [0x13000000]
    out += [n << 24 for n in (0x17, 0x1C, 0x1D, 0x1E, 0x20, 0x21, 0x22, 0x23, 0x24, 0x27, 0x28, 0xD3, 0xE8, 0xE9)]
    out += [0xE7000001, 0xD2000003, 0x15000000, 0x16000000 | 271 << 10 | 479, 0xD4000000, 0xD5000000 | 271 << 10 | 479, 0x1F000001]
    identity = [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0]
    for begin, data in ((0x3A, 0x3B), (0x3C, 0x3D)):
        out += [begin << 24] + [data << 24 | ge_float(x) for x in identity]
    # The projection takes x and y as they are, so that w is 1 at every distance.
    out += [0x3E000000] + [0x3F000000 | ge_float(x) for x in (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 / 4096, 0, 0, 0, 0, 1)]
    out += [c << 24 | ge_float(x) for c, x in ((0x42, 256.0), (0x43, 128.0), (0x44, -30000.0), (0x45, 2048.0), (0x46, 2048.0), (0x47, 0.0))]
    out += [0x4C000000 | (2048 - 256) * 16, 0x4D000000 | (2048 - 128) * 16, 0xD6000000, 0xD700FFFF, 0x50000001]
    out += [COLOR << 24 | color, END << 24 | ge_float(end), SLOPE << 24 | ge_float(1 / (end - start))]
    out += [0x9C000000 | TARGET & 0xFFFFFF, 0x9D000000 | TARGET >> 24 << 16 | STRIDE, 0x10000000 | VERTICES >> 24 << 16,
            0x1200019C, 0x01000000 | VERTICES & 0xFFFFFF] + [0x04040004] * (GRID * GRID)
    data, distances = bytearray(), [4.0 * n for n in range(GRID * GRID)]
    for quad, distance in enumerate(distances):
        x, y = quad % GRID * CELL, quad // GRID * CELL
        for dx, dy in ((0, 0), (CELL, 0), (0, CELL), (CELL, CELL)):
            data += struct.pack("<I3f", 0xFF0000FF, (x + dx - 256) / 256, (y + dy - 128) / 128, -distance)
    psp.write(VERTICES, bytes(data))
    psp.write(LIST, struct.pack(f"<{len(out) + 2}I", *out, 0x0F000000, 0x0C000000))
    psp.set_register("a0", LIST)
    psp.set_register("a1", 0)
    psp.run_for(50_000)
    seen = psp.read(TARGET, STRIDE * 4 * GRID * CELL)
    for quad, distance in enumerate(distances):
        at = ((quad // GRID * CELL + CELL // 2) * STRIDE + quad % GRID * CELL + CELL // 2) * 4
        yield distance, tuple(seen[at:at + 3])


def main(disc, directory, state):
    seen, wrong = collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        wrong[what] += not ok

    with launch(disc, stopped=True, graphics="software") as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        psp.run_for(100_000)
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
        name, entry, meshes, at, base = level_in(ram, directory)
        psp.run_to(ENQUEUE)
        start_list = psp.register("a0")
        psp.run_for(60_000)
        found = list(draws(psp, start_list, with_state=True))
        folder = [p.parent for p in directory.rglob("*") if p.parent.name == name][0]
        universe, = [u for p in sorted(folder.iterdir()) if p.suffix.lower() == ".zdb" for u in universes(p.read_bytes())]
        color, start, end, _, _ = fog_of(universe)
        packed = sum(round(c * 255) << 8 * i for i, c in enumerate(color))
    with launch(disc, stopped=True, graphics="software") as psp:  # anew: a mission uses the memory that this draws into
        psp.run_to(ENQUEUE)
        quads = list(fogged_quads(psp, packed, start, end))
    for block, _, _, last in found:
        claim(last.get(COLOR) == packed, "the fog color is the entry's")
        claim(abs(float24(last.get(END, 0)) - end) < 0.1 and abs(float24(last.get(SLOPE, 0)) * (end - start) - 1) < 0.01, "start and end are the entry's")
        if 0 <= block - base < len(entry):
            claim(last.get(ON) == word(entry, block - base + 4) & 1, "fog is on for the blocks of the level that say so")
    worst = 0
    for distance, got in quads:
        part = min(max((end - distance) / (end - start), 0), 1)
        want = [part * c + (1 - part) * 255 * f for c, f in zip((255, 0, 0), color)]
        worst = max(worst, max(abs(a - b) for a, b in zip(want, got)))
    claim(worst <= 3, f"{len(quads)} quads are seen as the formula says, within {worst:.1f} of 255")
    for what, n in seen.items():
        print(f"  {'BAD' if wrong[what] else 'ok '} {what}: {n - wrong[what]} of {n}")
    return 1 if sum(wrong.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_fog.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
