#!/usr/bin/env python3
"""Check docs/re/lighting.md against one frame of a mission. Takes as watch_levels.py: an FTB2 ISO, its extracted
files and a save state made in a mission with characters in view. Compares numbers only.
"""
import collections
import pathlib
import struct
import sys

from compare_pixels import ENQUEUE
from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_levels import draws, float24, level_in, without_camera

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_levels import cells, regions, word, words  # noqa: E402
from check_lighting import universes  # noqa: E402

LIGHTING, LIGHT, KIND, POSITION, DIFFUSE = 0x17, 0x18, 0x5F, 0x63, 0x90


def rgb(values):
    return round(values[2] * 255) << 16 | round(values[1] * 255) << 8 | round(values[0] * 255)


def main(disc, directory, state):
    seen, wrong, scales = collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        wrong[what] += not ok

    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        psp.run_for(100_000)
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
        name, entry, meshes, at, base = level_in(ram, directory)
        psp.run_to(ENQUEUE)
        start = psp.register("a0")
        psp.run_for(60_000)
        found = list(draws(psp, start, with_state=True))
    folder = [p.parent for p in directory.rglob("*") if p.parent.name == name][0]
    universe, = [u for p in sorted(folder.iterdir()) if p.suffix.lower() == ".zdb" for u in universes(p.read_bytes())]
    vectors = [struct.unpack_from("<3f", universe, 0x40 + 16 * i) for i in range(7)]
    listed = set()
    for region in regions(entry, at):
        mesh_at = word(entry, region + 0x24)
        listed |= set(words(entry, region + mesh_at, region + mesh_at + 4 * sum(c[10] & 255 for c in cells(entry, region))))
    spans = [(m + base, m + base + 0x400) for m in listed]
    camera = collections.Counter(view for block, view, _, _ in found if any(a <= block < b for a, b in spans)).most_common(1)[0][0]
    for block, view, ambient, last in found:
        if not (last.get(LIGHTING) and last.get(LIGHT)):
            color = word(ram, block - USER_RAM + 0x70)
            if color is not None and not last.get(0x12, 0) >> 2 & 7:
                claim(last.get(0x55) == color & 0xFFFFFF, "without light or vertex colors the block's color is used")
            continue
        claim(last.get(LIGHT + 1) == 1 and not last.get(LIGHT + 2) and not last.get(LIGHT + 3), "two lights are on")
        claim(last.get(0x53) == 0 and not last.get(0x54), "vertex colors are not used, nothing glows")
        claim(ambient == rgb(vectors[6]), "ambient is the color at A0")
        rows, _ = without_camera(view, camera)
        for i, stored in ((0, 1), (1, 0)):
            claim(not last.get(KIND + i), "lights are directional and diffuse")
            claim(last.get(DIFFUSE + 3 * i) == rgb(vectors[3 + stored]), "light colors are those at 80 and 70")
            claim(not last.get(DIFFUSE + 3 * i - 1) and not last.get(DIFFUSE + 3 * i + 1), "lights have no ambient or specular part")
            if last.get(0x12, 0) >> 9 & 3:  # rigid pieces keep their character's lights, but not its matrix
                local = [float24(last[POSITION + 3 * i + k]) for k in range(3)]
                turned = [sum(local[j] * rows[j][k] for j in range(3)) for k in range(3)]
                claim(all(abs(a + b) < 0.02 for a, b in zip(turned, vectors[stored])), "light directions are those at 50 and 40, negated")
        claim(last.get(0x56, 0) >> 16 == last.get(0x56, 0) >> 8 & 255 == last.get(0x56, 0) & 255, "the diffuse scale is gray")
        scales[last.get(0x56, 0) & 255] += 1
        claim(last.get(0x55) == 0xFFFFFF, "material ambient is white")
    for what, n in seen.items():
        print(f"  {'BAD' if wrong[what] else 'ok '} {what}: {n - wrong[what]} of {n}")
    print(f"  reported: diffuse scales {dict(scales)}")
    return 1 if sum(wrong.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_lighting.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
