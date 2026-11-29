#!/usr/bin/env python3
"""Check docs/re/scrolls.md against a mission. Takes as watch_levels.py: an FTB2 ISO, its extracted files and a save
state made in a mission that is running. Compares numbers only.
"""
import pathlib
import struct
import sys

from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_levels import level_in

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_meshes import BLOCK, objects  # noqa: E402
from check_scrolls import scrolls  # noqa: E402


def main(disc, directory, state, steps=8):
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        psp.run_for(100_000)
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
        name, entry, _, _, base = level_in(ram, directory)
        wanted, blocks, by_hash = {}, {}, {}
        for begin, _, _ in objects(entry):
            by_hash.setdefault(struct.unpack_from("<I", entry, begin + 8)[0], begin)
            low, high = struct.unpack_from("<2H", entry, begin + 0x70)
            for i in range(low + high):
                blocks[begin, i] = base + begin + 0x80 + BLOCK * i
        count, = struct.unpack_from("<I", entry, 0)
        for part in struct.unpack_from(f"<{count}I", entry, 8):
            for mesh, block, _, u, v, _, _ in scrolls(entry, part):
                wanted[by_hash[mesh], block] = (u, v)
        taken = []
        for _ in range(steps):
            data = b"".join(psp.read(base + at, min(0x100000, len(entry) - at)) for at in range(0, len(entry), 0x100000))
            taken.append((psp.status()["us"], {k: struct.unpack_from("<2f", data, a - base + 0x110) for k, a in blocks.items()}))
            psp.run_for(150_000)
    moved = {k for k in blocks if any(t[1][k] != taken[0][1][k] for t in taken)}
    off, worst, named = 0, 0.0, 0
    for k in moved & set(wanted):
        for axis in (0, 1):
            for (t0, a), (t1, b) in zip(taken, taken[1:]):
                step = b[k][axis] - a[k][axis]
                away = step - wanted[k][axis] * (t1 - t0) / 1e6
                away -= round(away)  # positions wrap at 1
                worst = max(worst, abs(away))
        named += 1
    print(f"{name}: {len(wanted)} blocks have a record, {len(moved)} moved, {len(moved & set(wanted))} of those with a record")
    still = sum(any(abs(x) > 0 for x in taken[0][1][k]) for k in set(blocks) - set(wanted))
    print(f"  steps differ from speed times time by at most {worst:.4f} of a texture; {still} blocks without a record are scrolled")
    return 0 if moved and moved <= set(wanted) and worst < 0.02 and not still else 1


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_scrolls.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
