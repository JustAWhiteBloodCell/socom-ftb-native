#!/usr/bin/env python3
"""Check docs/re/order.md against a mission. Takes as watch_levels.py: an FTB2 ISO, its extracted files and a save state
made in a mission. Looks at frames while the player turns. Compares numbers only.
"""
import bisect
import collections
import pathlib
import struct
import sys

import numpy as np

from compare_pixels import ENQUEUE
from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_levels import draws, level_in, without_camera

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_levels import PLACEMENT, cells, regions, tree, walk, word, words  # noqa: E402
from check_meshes import BLOCK  # noqa: E402
from check_textures import records  # noqa: E402

STICK = ((0, 0), (1, 0), (1, 0), (-1, 0), (0, -1))


def main(disc, directory, state):
    seen, wrong = collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        wrong[what] += not ok

    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        psp.run_for(100_000)
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
        name, entry, meshes, at, base = level_in(ram, directory)
        frames = []
        for x, y in STICK:
            psp.client.call("input.analog.send", stick="left", x=x, y=y)
            psp.run_for(700_000)
            psp.client.call("input.analog.send", stick="left", x=0, y=0)
            psp.run_for(150_000)
            psp.run_to(ENQUEUE)
            start = psp.register("a0")
            psp.run_for(60_000)
            frames.append(list(draws(psp, start)))
        image = b"".join(psp.read(base + a, min(0x100000, len(entry) - a)) for a in range(0, len(entry), 0x100000))
    listed, placed, number, textures = {}, collections.defaultdict(list), 0, {}
    for where, _ in records(entry):
        textures[word(entry, where + 8)] = (entry[where + 0x27], entry[where + 0x2A])
    for index, region in enumerate(regions(entry, at)):
        own, mesh_at, placement_at = cells(entry, region), word(entry, region + 0x24), word(entry, region + 0x28)
        for i, left in walk(own):
            if left:
                for k in range(own[i][6]):
                    where = region + placement_at + PLACEMENT * (own[i][8] + k)
                    placed[word(entry, where + 0x40)].append((number, struct.unpack_from("<3f", entry, where + 0x30)))
            else:
                for mesh in words(entry, region + mesh_at + 4 * own[i][0], region + mesh_at + 4 * (own[i][0] + (own[i][10] & 255))):
                    listed[mesh] = (number, bool(word(entry, region) & 4))
            number += 1
    early_nodes = set()
    nodes = tree(entry, at)
    for node in words(entry, *struct.unpack_from("<2I", entry, at + 0x110)):
        early_nodes |= {n for n in nodes if n == node or nodes[n] == node}
    early_meshes = {m for n in early_nodes for m in words(entry, *struct.unpack_from("<2I", entry, n + 0x9C))}
    order = sorted(meshes)

    def part_of(block):
        mesh = order[bisect.bisect_right(order, block - base) - 1] if 0 <= block - base < len(entry) else None
        return (mesh, (block - base - mesh - 0x80) // BLOCK) if mesh is not None else (None, None)

    def translucent(mesh, i):
        block = struct.unpack_from("<80I", entry, mesh + 0x80 + BLOCK * i)
        texture = textures.get(block[29])
        return i < word(entry, mesh + 0x70) & 0xFFFF and bool(block[70] >> 24 & 1 or block[27] & 255 < 255 or texture and (texture[1] & 4 or texture[0] < 2))

    for mesh in order:
        low, high = struct.unpack_from("<2H", entry, mesh + 0x70)
        for i in range(low + high):
            bit = word(image, mesh + 0x80 + BLOCK * i + 0x118) >> 25 & 1
            if word(entry, mesh + 0x80 + BLOCK * i + 0x74) in textures or not word(entry, mesh + 0x80 + BLOCK * i + 0x74):
                claim(bit == translucent(mesh, i), "the run-time bit 25 of a block's word 118 is what is computed from disc")
    for frame in frames:
        camera = collections.Counter(view for block, view, _ in frame if part_of(block)[0] in listed).most_common(1)[0][0]
        eye = np.array([-sum(camera[3 * i + k] * camera[9 + k] for k in range(3)) for i in range(3)])
        steps, late, main_pass = [], [], []
        for block, view, _ in frame:
            mesh, i = part_of(block)
            if not steps or steps[-1][:2] != (mesh, i) or steps[-1][2] != view:
                steps.append((mesh, i, view))
        for mesh, i, view in steps:
            if mesh in listed and translucent(mesh, i):
                late.append((mesh, i))
                continue
            if mesh in listed:
                main_pass.append((listed[mesh][0], mesh, i))
                claim(not late, "no other listed mesh is drawn after a translucent one")
            elif mesh in placed:
                _, position = without_camera(view, camera)
                nearest = min(placed[mesh], key=lambda p: sum((a - b) ** 2 for a, b in zip(p[1], position)))
                main_pass.append((nearest[0], None, None))
                claim(not late, "no placement is drawn after a translucent one")
            elif mesh in early_meshes:
                main_pass.append((max(n for n, sky in listed.values() if sky), None, None))
        for a, b in zip(main_pass, main_pass[1:]):
            claim(a[0] <= b[0], "cells are entered for their meshes and left for their placements, in order, and the second list's nodes follow the first regions")
            if a[1] is not None and a[1] == b[1]:
                claim(a[2] <= b[2], "blocks of a mesh are in order")
        far = [np.linalg.norm(np.array(struct.unpack_from("<24f", entry, m + 0x80 + BLOCK * i + 0x80)).reshape(8, 3).mean(0) - eye) for m, i in late]
        for a, b in zip(far, far[1:]):
            claim(b <= a + 0.05, "translucent blocks are drawn from far to near, by the middle of their box")
    for what, n in seen.items():
        print(f"  {'BAD' if wrong[what] else 'ok '} {what}: {n - wrong[what]} of {n}")
    return 1 if sum(wrong.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_order.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
