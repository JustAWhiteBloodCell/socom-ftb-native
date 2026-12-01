#!/usr/bin/env python3
"""Check docs/re/levels.md against one frame of a mission. Takes an FTB2 ISO, its extracted files and a save state
made in a mission, with the CPU running the game's own frames.

Walks the frame's display list. For every draw of a mesh that the loaded level places, the matrix it is drawn with,
with the camera's taken out, must be one of that mesh's placements, and the light color that placement's. Draws of
listed meshes must have the camera's matrix alone. Compares numbers only.
"""
import bisect
import collections
import pathlib
import struct
import sys

from compare_pixels import ENQUEUE
from psp import USER_RAM, USER_RAM_SIZE, launch

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_levels import PLACEMENT, cells, composed, entries, node_lists, parts, regions, tree, word, words, world  # noqa: E402

BLOCK_START, VERTEX_TYPE, VIEW_INDEX, VIEW, AMBIENT, PRIM, SCREEN = 0x20, 0x12, 0x3C, 0x3D, 0x5C, 0x04, 0x800000
ALPHA_TEST, AMBIENT_ALPHA = 0xDB, 0x5D


def float24(argument):
    return struct.unpack("<f", struct.pack("<I", argument << 8))[0]


def draws(psp, start, with_state=False):
    """(state block, view matrix, ambient color) of each 3D draw of a display list, and the last of every command.
    with_state: also the address of the draw list, and the raw bone matrices."""
    pages = {}

    def read(at):
        page = at & ~0xFFF
        if page not in pages:
            pages[page] = psp.read(page, 0x1000)
        return struct.unpack_from("<I", pages[page], at & 0xFFF)[0]

    pc, base, stack, block, view, index, last = start & 0x3FFFFFFF, 0, [], None, [0.0] * 12, 0, {}
    bones, bone = [0] * 96, 0
    for _ in range(400_000):
        at, command = pc, read(pc)
        code, argument = command >> 24, command & 0xFFFFFF
        pc += 4
        last[code] = argument
        if code == BLOCK_START:
            block = at
        elif code == 0x10:
            base = argument << 8 & 0x0F000000
        elif code == 0x08:
            pc = base | argument
        elif code == 0x0A:
            stack.append((pc, base))
            pc = base | argument
        elif code == 0x0B and stack:
            pc, base = stack.pop()
        elif code == 0x0C:
            return
        elif code == VIEW_INDEX:
            index = argument & 15
        elif code == VIEW:
            view[index % 12] = float24(argument)
            index += 1
        elif code == 0x2A:
            bone = argument & 127
        elif code == 0x2B:
            bones[bone % 96] = argument
            bone += 1
        elif code == VERTEX_TYPE:
            last["list"] = at
        elif code == PRIM and block and not last.get(VERTEX_TYPE, SCREEN) & SCREEN:
            yield (block, tuple(view), last.get(AMBIENT)) + ((dict(last, bones=tuple(bones)),) if with_state else ())


def without_camera(view, camera):
    """Rows of the object's own matrix, and its position."""
    moved = [view[9 + k] - camera[9 + k] for k in range(3)]
    position = [sum(camera[3 * i + k] * moved[k] for k in range(3)) for i in range(3)]
    rows = [[sum(view[3 * j + k] * camera[3 * i + k] for k in range(3)) for i in range(3)] for j in range(3)]
    return rows, position


def level_in(ram, directory):
    """The level entry whose meshes are in RAM, and where it is."""
    for path in sorted(directory.rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for tag, _, entry in entries(path.read_bytes()):
            if tag != "ISLE":
                continue
            for part_hash, meshes, second, _ in parts(entry):
                at = world(entry, part_hash, second)
                found = ram.find(entry[min(meshes) + 8:min(meshes) + 0x6C]) if at and len(meshes) > 20 else -1
                if found >= 0:
                    return path.parent.name, entry, meshes, at, USER_RAM + found - min(meshes) - 8
    return None


def main(disc, directory, state):
    seen, wrong = collections.Counter(), collections.Counter()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        psp.run_for(100_000)
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
        level = level_in(ram, directory)
        if level is None:
            print("no level of the disc is loaded")
            return 1
        name, entry, meshes, at, base = level
        psp.run_to(ENQUEUE)
        start = psp.register("a0")
        psp.run_for(60_000)
        found = list(draws(psp, start, True))
    listed, placements, drawn = set(), collections.defaultdict(list), set()
    for region in regions(entry, at):
        own = cells(entry, region)
        mesh_at, placement_at = word(entry, region + 0x24), word(entry, region + 0x28)
        listed |= set(words(entry, region + mesh_at, region + mesh_at + 4 * sum(c[10] & 255 for c in own)))
        for i in range(sum(c[6] for c in own)):
            where = region + placement_at + PLACEMENT * i
            matrix = struct.unpack_from("<16f", entry, where)
            placements[word(entry, where + 0x40)].append((matrix, word(entry, where + 0x44), entry[where + 0x4C]))
    nodes, on_nodes = tree(entry, at), collections.defaultdict(list)
    for node in nodes:
        for mesh in words(entry, *node_lists(entry, node)[1]):
            on_nodes[mesh].append((node, composed(entry, nodes, node)))

    def shown(node):
        """In RAM, where the game keeps it."""
        while node is not None and word(ram, base - USER_RAM + node + 0x98) & 1:
            node = nodes[node]
        return node is None

    order, tests = sorted(meshes), collections.Counter()

    def mesh_of(block):
        inside = 0 <= block - base < len(entry)
        return order[bisect.bisect_right(order, block - base) - 1] if inside else None

    # Of listed meshes only: a character has many pieces and so many draws.
    camera = collections.Counter(view for block, view, _, _ in found if mesh_of(block) in listed).most_common(1)[0][0]
    for block, view, ambient, last in found:
        # Until the first is set in the list, it is what was set before it.
        test = last.get(ALPHA_TEST)
        mesh = mesh_of(block)
        if mesh is None:
            continue
        rows, position = without_camera(view, camera)
        if mesh not in placements and test is not None:
            seen["alpha tests of other meshes"] += 1
            wrong["alpha tests of other meshes"] += test != 0xFF0006
        if mesh in listed:
            seen["listed meshes"] += 1
            wrong["listed meshes"] += view != camera
        elif mesh in placements:
            seen["placed meshes"] += 1
            near = [(m, c, flags) for m, c, flags in placements[mesh] if all(abs(a - b) < 0.5 for a, b in zip(m[12:15], position))]
            exact = [(m, c, flags) for m, c, flags in near if all(abs(m[4 * j + i] - rows[j][i]) < 1e-3 for j in range(3) for i in range(3))]
            wrong["placed meshes"] += not exact
            if exact:
                color = exact[0][1]
                # One that fades has a smaller alpha, and then not the greater test.
                cut = exact[0][2] & 4 and last.get(AMBIENT_ALPHA) == 0xFF
                seen["alpha tests of placed meshes"] += 1
                wrong["alpha tests of placed meshes"] += test != (0xFFC406 if cut else 0xFF0006)
                tests[exact[0][2] & 255, last.get(AMBIENT_ALPHA), test >> 8 & 255 if test is not None else None] += 1
                seen["placement colors"] += 1
                wrong["placement colors"] += ambient != ((color & 255) << 16 | color & 0xFF00 | color >> 16 & 255)
        else:
            seen["meshes of nodes"] += 1
            exact = [node for node, m in on_nodes[mesh] if all(abs(a - b) < 0.5 for a, b in zip(m[12:15], position))
                     and all(abs(m[4 * j + i] - rows[j][i]) < 2e-3 for j in range(3) for i in range(3))]
            wrong["meshes of nodes"] += not exact
            if exact:
                seen["nodes drawn are shown"] += 1
                wrong["nodes drawn are shown"] += not any(shown(node) for node in exact)
                seen["node colors"] += 1
                color = [word(entry, node + 0xD0) for node in exact]
                wrong["node colors"] += ambient not in [(c & 255) << 16 | c & 0xFF00 | c >> 16 & 255 for c in color]
                drawn |= set(exact)
    print(f"{name}, {len(found)} draws")
    for what in ("listed meshes", "placed meshes", "placement colors", "alpha tests of placed meshes", "alpha tests of other meshes", "meshes of nodes", "nodes drawn are shown", "node colors"):
        print(f"  {what}: {seen[what] - wrong[what]} of {seen[what]}")
    for (flags, alpha, least), n in sorted(tests.items(), key=str):
        print(f"  reported: byte 4C {flags:02X}, ambient alpha {alpha:02X}, drawn above {least}: {n}")
    changed = sum(word(entry, n + 0x98) & 1 != word(ram, base - USER_RAM + n + 0x98) & 1 for n in nodes)
    print(f"  reported: {len(drawn)} different nodes drawn; the game changed the shown bit of {changed} of {len(nodes)} nodes")
    return 0 if seen["placed meshes"] and seen["listed meshes"] and not sum(wrong.values()) else 1


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_levels.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
