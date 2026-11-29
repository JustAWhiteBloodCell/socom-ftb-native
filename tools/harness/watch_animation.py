#!/usr/bin/env python3
"""Check docs/re/skeletons.md and animations.md against characters in one frame of a mission. Takes an FTB2 ISO, its
extracted files and a save state made in a mission with characters in view. Needs numpy. Compares numbers only.

Takes the bone matrices the game gives the graphics unit, and undoes the rest pose. Then every bone must be as far from
its parent as at rest, and the rotations are looked for in the disc's clips.
"""
import collections
import pathlib
import struct
import sys

import numpy as np

from compare_pixels import ENQUEUE
from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_levels import draws, float24

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_actions import raw  # noqa: E402
from check_animations import clips  # noqa: E402
from check_meshes import BLOCK, draw_lists, objects, up  # noqa: E402
from check_parts import entries  # noqa: E402
from check_skeletons import bones, skeletons  # noqa: E402


def rotation(q):
    x, y, z, w = np.moveaxis(q, -1, 0)
    return np.stack([np.stack([1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)], -1),
                     np.stack([2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)], -1),
                     np.stack([2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)], -1)], -2)


def between(keys, steps=20):
    """Keys every 1/steps of a frame. The last frame leads to the first."""
    if len(keys) == 1:
        return keys
    following = np.roll(keys, -1, axis=0)
    following = np.where((keys * following).sum(1, keepdims=True) < 0, -following, following)
    t = (np.arange(steps) / steps)[None, :, None]
    out = (keys[:, None] * (1 - t) + following[:, None] * t).reshape(-1, 4)
    return out / np.linalg.norm(out, axis=1, keepdims=True)


def meshes_in(ram, directory):
    """{address of a draw list: (mesh address, its bone numbers)} and {mesh address: (entry, offset)} of weighted meshes."""
    lists, where = {}, {}
    for path in sorted(directory.rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for _, _, entry in entries(path.read_bytes()):
            for begin, end, _ in objects(entry):
                data = entry[begin:end]
                own = bones(data)
                if not any(own):
                    continue
                total = sum(struct.unpack_from("<2H", data, 0x70))
                commands, finish = draw_lists(data, 0x80 + BLOCK * total, total)
                tail = data[up(finish):up(finish) + 64]
                found = ram.find(data[8:0x6C])
                while found >= 0:
                    at = found - 8
                    if ram[at + up(finish):at + up(finish) + 64] == tail and USER_RAM + at not in where:
                        where[USER_RAM + at] = (entry, begin)
                        position = 0x80 + BLOCK * total
                        for words, numbers in zip(commands, own):
                            position = up(position)
                            lists[USER_RAM + at + position] = (USER_RAM + at, numbers)
                            position += 4 * len(words)
                    found = ram.find(data[8:0x6C], found + 1)
    return lists, where


def matrix(entry, at):
    return np.array(struct.unpack_from("<16f", entry, at + 0x10)).reshape(4, 4)


def characters(psp, directory):
    """Of the frame being made: how many bones had two matrices, and for each character how many bones it has, how far at
    most their offsets differ from rest, and the rotation of each from its parent, by the hash of its node."""
    ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
    psp.run_to(ENQUEUE)
    start = psp.register("a0")
    psp.run_for(60_000)
    found = list(draws(psp, start, with_state=True))
    lists, where = meshes_in(ram, directory)
    people, unequal = collections.defaultdict(dict), 0
    for _, view, _, last in found:
        if last.get("list") not in lists:
            continue
        mesh, numbers = lists[last["list"]]
        for i, bone in enumerate(numbers):
            values = np.array([float24(v) for v in last["bones"][12 * i:12 * i + 12]]).reshape(4, 3)
            unequal += not np.array_equal(people[mesh, view].setdefault(bone, values), values)
    out = []
    for (mesh, _), own in people.items():
        worst = 0.0
        entry, begin = where[mesh]
        nodes, = skeletons(entry)[begin]
        rest = []
        for at, parent in nodes:
            rest.append(matrix(entry, at) if parent is None else matrix(entry, at) @ rest[parent])
        posed = {b + 2: rest[b + 2] @ np.hstack([m, [[0], [0], [0], [1]]]) for b, m in own.items()}
        local = {}
        for k, m in posed.items():
            parent = nodes[k][1]
            if parent in posed:
                step = m @ np.linalg.inv(posed[parent])
                worst = max(worst, np.abs(step[3, :3] - matrix(entry, nodes[k][0])[3, :3]).max())
                local[struct.unpack_from("<I", entry, nodes[k][0] + 4)[0]] = step[:3, :3]
        out.append((len(own), worst, local))
    return unequal, out


def main(disc, directory, state):
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        psp.run_for(100_000)
        unequal, people = characters(psp, directory)
    library = [(p.name, e, at, w) for p in sorted(directory.rglob("*")) if p.suffix.lower() == ".zdb"
               for e in raw(p.read_bytes(), b"BONE") for at, w, _ in clips(e) if w[8] & 255]
    worst, matched = 0.0, 0
    for count, off, local in people:
        worst = max(worst, off)
        best = (9.0,)
        for name, bone_entry, at, w in library:
            tracks = {h: (r, c >> 16) for h, _, r, c in struct.iter_unpack("<4I", bone_entry[w[0]:w[1]]) if h in local}
            if len(tracks) < 12:
                continue
            errors = []
            for h, (r, n) in tracks.items():
                keys = between(np.frombuffer(bone_entry, "<i2", n, r).reshape(-1, 4) / 32767)
                errors.append(np.abs(rotation(keys) - local[h]).max((1, 2)))
            length = max(map(len, errors))
            errors = np.sort(np.stack([np.broadcast_to(e, length) if len(e) == 1 else e for e in errors]), axis=0)
            middle = errors[len(errors) // 2]
            if middle.min() < best[0]:
                best = (float(middle.min()), name, f"{w[9]:08x}", int(middle.argmin()) / 20)
        matched += best[0] < 0.01
        print(f"  a character: {count} bones, nearest clip {best[1:]}, half of the bones within {best[0]:.4f}")
    print(f"{len(people)} characters; {unequal} bones had two matrices in a frame; offsets from parents differ from rest by at most "
          f"{worst:.4f}; {matched} characters are in a clip's pose")
    return 0 if people and not unequal and worst < 0.01 and matched else 1


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_animation.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
