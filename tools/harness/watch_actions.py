#!/usr/bin/env python3
"""Check docs/re/actions.md against a mission. Takes as watch_levels.py: an FTB2 ISO, its extracted files and a save
state made in a mission, best at its start. Compares the nodes the game has hidden with what the ACTN entries say, and opens
and shuts some doors, if there are any.
"""
import math
import pathlib
import struct
import sys

from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_gameplay_collision import face
from watch_gameplay_common import buttons, stick, u32, use_player
from watch_levels import level_in

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_actions import directory_actions, hidden_at_start  # noqa: E402
from check_characters import every_entry, list_of  # noqa: E402
from check_gameplay_script import animations, blocks, commands, locals_of, symbols  # noqa: E402
from check_levels import multiply, tree, word  # noqa: E402

CHARACTERS, DOOR, FROM_TO, DOORS = 0x08D58910, 0, 0x19, 3


def turns_of(folder):
    """{script: [(angle in degrees, seconds)] of each time that it turns what it runs for}"""
    out = {}
    for path in sorted(folder.glob("*.ZDB")):
        for tag, e in every_entry(path.read_bytes()):
            names = symbols(e) if tag == "ZANM" else ()
            for a in animations(e) if tag == "ZANM" else ():
                name = [names[i] for i in locals_of(e, a)][word(e, a) & 0xFF]
                for at, length in blocks(e, a):
                    for c, number, _, _ in commands(e, at + 28, at + length):
                        if number == FROM_TO and word(e, c + 4) == 0xFA0061:
                            v = struct.unpack_from("<14f", e, c + 4)
                            out.setdefault(name, []).append((math.degrees(2 * math.atan2(v[8], v[10])), v[12]))
    return out


def doors(psp, state, folder, ram, entry, at, base):
    """Goes to doors, uses them from near and far and watches them turn. How many claims held, of how many."""
    places, stack = {}, [(n, None) for n in list_of(entry, at + 0x50)]
    while stack:
        n, above = stack.pop()
        matrix = struct.unpack_from("<16f", entry, n + 0x10)
        matrix = multiply(matrix, above) if above else matrix
        places.setdefault(word(entry, n + 4), (n, matrix))
        stack += [(c, matrix) for c in list_of(entry, n + 0x50)]
    said, right, tried = turns_of(folder), 0, 0
    here = []

    def press(variable, turned, steps=80):
        before, trace = turned(), []
        buttons(psp, square=True)
        psp.run_for(150_000)
        buttons(psp, square=False)
        for _ in range(steps):
            psp.run_for(20_000)
            trace.append((u32(psp, variable) & 0xFFFFFF, math.remainder(turned() - before, 360)))
        return trace

    def held(trace, angle, seconds, variable):
        moving = [i for i, (_, a) in enumerate(trace) if 1 < abs(a) < abs(angle) - 1]
        took = 0.02 * (len(moving) + 1)
        rates = [abs(b[1] - a[1]) for a, b in zip(trace, trace[1:]) if 1 < abs(a[1]) and abs(b[1]) < abs(angle) - 1]
        ok = bool(moving) and abs(math.remainder(trace[-1][1] - angle, 360)) < 0.5 and abs(took - seconds) < 0.05 and trace[moving[0]][0] == variable
        print(f"  {'ok ' if ok else 'BAD'} a door turns by {trace[-1][1]:.1f} degrees in {took:.2f} s, its script says {angle:.1f} in {seconds:.2f}; its variable is {trace[-1][0]}; a step is {min(rates, default=0):.0f} to {max(rates, default=0):.0f} degrees")
        return ok

    for r in directory_actions(folder):
        if r[15] & 15 != DOOR or r[2] not in places or r[9] not in said or len(here) == DOORS:
            continue
        n, matrix = places[r[2]]
        variable = next((USER_RAM + i + 4 for i in range(0, len(ram) - 8, 4) if ram[i:i + 4] == struct.pack("<I", r[5]) and ram[i + 7] in (9, 0x29, 0xA)), None)
        if variable is None:
            continue
        turned = lambda: math.degrees(math.atan2(*(struct.unpack("<3f", psp.read(base + n + 0x10 + 32, 12))[k] for k in (0, 2))))  # noqa: B023, E731

        def stand(along, side, angle=0.0):
            """In front of a place along the door, as it is turned by an angle, so far off it, and looks at it."""
            c, s = math.cos(angle), math.sin(angle)
            across = [c * matrix[k] - s * matrix[k + 8] for k in (0, 2)]  # noqa: B023
            off = [s * matrix[k] + c * matrix[k + 8] for k in (0, 2)]  # noqa: B023
            # The eye is to the right of the player, by 4.
            sign = math.copysign(1, side)
            x, z = (matrix[k] + (along - 4 * sign) * a + side * b for k, a, b in ((12, across[0], off[0]), (14, across[1], off[1])))  # noqa: B023
            player = u32(psp, u32(psp, CHARACTERS))
            use_player(player)
            for _ in range(2):
                psp.write(player + 0x18, struct.pack("<3f", x, matrix[13] + 1, z))  # noqa: B023
                psp.run_for(40_000)
            face(psp, math.atan2(-sign * off[0], -sign * off[1]))
            psp.run_for(200_000)

        def fresh(along, side):
            psp.load(state)
            stick(psp)
            psp.run_for(300_000)
            stand(along, side)

        # The hinge is at one end: the middle is 10 along its x, on either side.
        for along, side in ((10, 18), (-10, 18), (10, -18), (-10, -18)):
            fresh(along, side)
            trace = press(variable, turned)
            if trace[-1][0] != 1:
                continue
            tried += 1
            right += held(trace, *said[r[9]][0], 1)
            angle = math.radians(said[r[9]][0][0])
            # And back.
            for off in (20, -20):
                stand(along, off, angle)
                trace = press(variable, turned, 100)
                if trace[-1][0] == 0:
                    break
            tried += 1
            right += held(trace, *said[r[9]][1], 0)
            far = []
            for off in (38, 43):
                fresh(along, math.copysign(off, side))
                far.append(press(variable, turned, 45)[-1][0])
            tried += 1
            right += far == [1, 0]
            print(f"  {'ok ' if far == [1, 0] else 'BAD'} from 38 it opens, and not from 43: {far}")
            here.append(r[2])
            break
    return right, tried


def main(disc, directory, state):
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        psp.run_for(100_000)
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
        name, entry, _, at, base = level_in(ram, directory)
        folder = [p.parent for p in directory.rglob("*") if p.parent.name == name][0]
        right, tried = doors(psp, state, folder, ram, entry, at, base)
    said = hidden_at_start(directory_actions(folder))
    nodes = {n: (word(entry, n + 4), word(entry, n + 0x98) & 1, word(ram, base - USER_RAM + n + 0x98) & 1) for n in tree(entry, at)}
    hidden = {h for h, disc_bit, ram_bit in nodes.values() if disc_bit and not ram_bit}
    shown = {h for h, disc_bit, ram_bit in nodes.values() if ram_bit and not disc_bit}
    known = {h for h, disc_bit, _ in nodes.values() if disc_bit}
    kept = {h for h, _, ram_bit in nodes.values() if ram_bit} & said
    print(f"{name}: the game hid {len(hidden)} nodes, {len(hidden & said)} of them as ACTN says; it showed {len(shown)} hidden on disc")
    print(f"  ACTN hides {len(said & known)} nodes that the file shows; {len(kept)} of those are shown all the same, by the mission")
    print(f"  {right} of {tried} claims about {DOORS} doors")
    return 0 if hidden and hidden <= said and not shown and right == tried else 1


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_actions.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
