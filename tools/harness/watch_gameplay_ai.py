#!/usr/bin/env python3
"""Check docs/re/gameplay-ai.md against the running game. Takes an FTB2 ISO, its extracted files, and the states that
watch_gameplay_state.py makes.

Writes short programs over the wait of a running script of the mission, with AI commands for a character chosen here,
and watches that character.
"""
import math
import pathlib
import random
import struct
import sys

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import PLAYER, STAND, Claims, position, start, stick, u32
from watch_gameplay_operands import (CALL_SEQUENCE, HANDLER, IF, RANDOM_WEIGHT, TABLE, WAIT, WAIT_UNTIL, bits,
                                     command)
from watch_gameplay_script import memory, when

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_script import BLOCK_HEADER, COMMANDS, animations, blocks, commands, entries, locals_of, symbols  # noqa: E402

GOTO, PARAM, IN_REGION = 0x84, 0x8E, 0x92
HEALTH, ASLEEP = 2, 5
EQUAL, MORE, SET = 2, 3, 0xB
PLAIN_REGIONS = (0xF0000000, 0xF0000020, 0xF0000029, 0xF000002D)  # the others are not rectangles only, see the spec
CHARACTERS = 0x08D58910  # begin and end of the list of characters
SCRIPT_WAIT = 4  # any symbol of the script that names a sequence; only the place of the call is watched
CELL, MAP_X, MAP_Z = 10.0, -3074.1877, -5684.4893
PLAYER_INDEX, TEAMMATE, SLEEPER, WALKER = 0, 1, 2, 53


def characters(psp):
    """index: (position, stance, move state)"""
    begin, end = u32(psp, CHARACTERS), u32(psp, CHARACTERS + 4)
    objects = struct.unpack(f"<{(end - begin) // 4}I", psp.read(begin, end - begin))
    out = {}
    for i, at in enumerate(objects):
        data = psp.read(at, 0x620)
        out[i] = struct.unpack_from("<3f", data, 0x18), struct.unpack_from("<I", data, 0x618)[0], struct.unpack_from("<I", data, 0x368)[0] & 31
    return objects, out


def name_hash(psp, at):
    return u32(psp, u32(psp, at + 0x2C) + 4)


def cell_of(point):
    return (point[0] - MAP_X) / CELL, (point[2] - MAP_Z) / CELL


class Bench:
    """A script that is at a long wait. Programs replace the wait; one of its symbols is made to mean a chosen character."""

    def __init__(self, psp, entry, base, wait, symbol, symbol_at, rows):
        self.psp, self.at, self.symbol, self.symbol_at, self.rows = psp, base + wait, symbol, symbol_at, rows
        start(psp, STAND, 100_000)
        self.names = [name_hash(psp, at) for at in characters(psp)[0]]

    def selector(self):
        return self.symbol << 16 | 1, 0xFFFFFFFF

    def run(self, who, program=b""):
        psp = self.psp
        start(psp, STAND, 100_000)
        psp.write(self.symbol_at, struct.pack("<I", self.names[who]))
        if program:
            gate = command(WAIT_UNTIL, 2, 0x100, 0, inner=command(RANDOM_WEIGHT, 2, bits(1.0)))
            psp.write(self.at, gate + program + command(WAIT, 0, 9, bits(600.0)))
            return self.at + len(gate)

    def true(self, who, condition, before=b""):
        test = command(IF, 2, 1, inner=condition)
        call = command(CALL_SEQUENCE, 2, SCRIPT_WAIT)
        low = self.run(who, before + test + call)
        return when(self.psp, self.rows[CALL_SEQUENCE][3], low + len(before) + len(test), 150_000) is not None

    def param(self, operation, number, value):
        return command(PARAM, 0, 0, operation << 16 | number, value, *self.selector())

    def goto(self, x, z, flags, speed=1.0):
        return command(GOTO, 0, 0, *self.selector(), bits(speed), flags, x << 13 | z)

    def track(self, who, program, seconds, samples):
        self.run(who, program)
        out = []
        for _ in range(samples):
            self.psp.run_for(int(seconds * 1e6 / samples))
            out.append(characters(self.psp)[1][who])
        return out


def targets(bench, claims):
    psp = bench.psp
    claims.check(len(bench.names) == 60 and len(set(bench.names)) == 60, f"{len(bench.names)} characters, each with a different name hash")
    claims.check(characters(psp)[0][0] == PLAYER, "the first is the player")
    for who in (TEAMMATE, WALKER):
        low = bench.run(who, bench.param(SET, ASLEEP, 0))
        psp.run_for(200_000)
        got = u32(psp, low + 20)
        claims.check(got == who, f"the command's FFFFFFFF becomes the index {got} of the character that its symbol names")


def health(bench, claims):
    for who in (PLAYER_INDEX, TEAMMATE, WALKER):
        claims.check(bench.true(who, bench.param(MORE, HEALTH, 0)) and not bench.true(who, bench.param(EQUAL, HEALTH, 0)), f"character {who} starts with health over 0 and not 0")
    cut = bench.param(SET, HEALTH, bits(0.4))
    for limit, want in ((0.39, True), (0.41, False)):
        claims.check(bench.true(TEAMMATE, bench.param(MORE, HEALTH, bits(limit)), cut) == want, f"set to 0.4, 'more than {limit}' is {want}")
    for who in (TEAMMATE, WALKER, PLAYER_INDEX):
        dead = bench.track(who, bench.param(SET, HEALTH, 0), 4, 4)[-1]
        alive = bench.track(who, cut, 4, 4)[-1]
        claims.check(dead[2] == 12 and dead[1] not in (1, 2, 3) and alive[2] == 1 and alive[1] in (1, 2, 3),
                     f"character {who} with health 0: move state {dead[2]}, stance {dead[1]}; control with 0.4: {alive[2]}, {alive[1]}")


def sleep(bench, claims):
    paths = {value: bench.track(WALKER, bench.param(SET, ASLEEP, value), 4, 2) for value in (0, 1)}
    moved = {value: math.dist(path[0][0], path[-1][0]) for value, path in paths.items()}
    claims.check(moved[1] < 0.5 and moved[0] > 10, f"parameter 5 set to 1 stops a walker (moves {moved[1]:.1f}), to 0 does not (control, {moved[0]:.1f})")
    claims.check(bench.true(SLEEPER, bench.param(EQUAL, ASLEEP, 1)) and not bench.true(WALKER, bench.param(EQUAL, ASLEEP, 1)), "a character far away is 1, a walking one is not")


def regions(bench, claims, directory, level):
    """Regions are the 32-byte records after the first in the AI entry of the mission that hold its 13-bit packed corner."""
    psp, world = bench.psp, collision.World(level[1])
    path = next(p for p in sorted(directory.rglob("*")) if p.name.upper() == "SP.ZDB" and "MOUNTAIN_SP" in str(p).upper())
    rng, found = random.Random(7), []
    for tag in (b"AIMm",):
        for _, entry in entries(path.read_bytes(), tag):
            for at in range(0, len(entry) - 32, 4):
                word, size = struct.unpack_from("<2I", entry, at)
                x, z, wide, deep = (word & 0x7FFFF) >> 6, word >> 19, size & 0xFFFF, size >> 16
                if word & 63 == 0 and 1 < x < 800 and 1 < z < 800 and 4 <= wide <= 60 and 4 <= deep <= 60 and u32_at(entry, at + 8) >> 28 == 0xF:
                    found.append((word, x, z, wide, deep, u32_at(entry, at + 8)))
    plain = [r for r in found if r[5] in PLAIN_REGIONS]
    print(f"  reported: flags {sorted((f'{r:08x}', sum(q[5] == r for q in found)) for r in {q[5] for q in found})}; the plain ones are tested")
    claims.check(len(plain) > 50, f"{len(plain)} plain region records of {len(found)} in the mission's AI entry")
    if not plain:
        return
    chosen = [r for r in plain if r[0] == 0x114043C0] + rng.sample(plain, 14)
    good = total = swapped = shifted = 0
    for word, x, z, wide, deep, flags in chosen:
        made = 0
        for _ in range(120):
            if made == 6 or total >= 40:
                break
            px, pz = MAP_X + CELL * (x + rng.uniform(-4, wide + 4)), MAP_Z + CELL * (z + rng.uniform(-4, deep + 4))
            under = world.under(px, pz)
            if len(under) != 1 or under[0][1] < 0.85 or collision.material(under[0][2]) in (15, 21):
                continue
            made += 1
            bench.run(PLAYER_INDEX)
            psp.write(PLAYER + 0x18, struct.pack("<3f", px, under[0][0] + 0.5, pz))
            stick(psp, 0, 0.3)
            psp.run_for(250_000)
            stick(psp)
            psp.run_for(100_000)
            condition = command(IN_REGION, 0, 0, 0, 0, word, 0, *bench.selector(), 0x100)
            test = command(IF, 2, 1, inner=condition)
            gate = command(WAIT_UNTIL, 2, 0x100, 0, inner=command(RANDOM_WEIGHT, 2, bits(1.0)))
            psp.write(bench.at, gate + test + command(CALL_SEQUENCE, 2, SCRIPT_WAIT) + command(WAIT, 0, 9, bits(600.0)))
            got = when(psp, bench.rows[CALL_SEQUENCE][3], bench.at + len(gate) + len(test), 150_000) is not None
            cx, cz = (math.floor(v) for v in cell_of(position(psp)))
            total += 1
            right = got == (x <= cx < x + wide and z <= cz < z + deep)
            if not right:
                print(f"  reported: {word:08x} {(x, z, wide, deep)} at cell {(cx, cz)}, height {position(psp)[1]:.0f}, flags {flags:08x}: INREGION is {got}")
            good += got == (x <= cx < x + wide and z <= cz < z + deep)
            swapped += got == (x <= cx < x + deep and z <= cz < z + wide)
            shifted += got == (x + 3 <= cx < x + 3 + wide and z <= cz < z + deep)
    claims.check(total >= 25 and good == total, f"INREGION at {total} places: {good} as the rectangle says")
    claims.check(swapped < total and shifted < total, f"control, sizes swapped {swapped}, rectangle moved 3 cells {shifted}")


def u32_at(data, at):
    return struct.unpack_from("<I", data, at)[0]


def orders(bench, claims):
    wake, placed = bench.param(SET, ASLEEP, 0), bench.goto(285, 575, 0x10005)
    pause = command(WAIT, 0, 9, bits(0.5))
    for x, z in ((285, 575), (340, 567)):
        (point, _, _), = bench.track(SLEEPER, wake + bench.goto(x, z, 0x10005), 1.5, 1)
        claims.check(math.dist(cell_of(point), (x + 0.5, z + 0.5)) < 0.3, f"GOTO with flag 10000 places at the centre of cell ({x}, {z}): {tuple(round(v, 2) for v in cell_of(point))}")
    for x, z in ((275, 575), (285, 585), (290, 570)):
        steps = [cell_of(point) for point, _, _ in bench.track(SLEEPER, wake + placed + pause + bench.goto(x, z, 5), 8, 16)]
        walked = any(math.dist(a, b) > 0.4 for a, b in zip(steps, steps[1:])) and max(math.dist(a, b) for a, b in zip(steps, steps[1:])) < 4
        claims.check(math.dist(steps[-1], (x + 0.5, z + 0.5)) < 0.9 and walked, f"GOTO with flags 5 walks to cell ({x}, {z}): ends at {tuple(round(v, 1) for v in steps[-1])}, walking step by step: {walked}")
    still = bench.track(SLEEPER, wake + placed, 8, 2)
    claims.check(math.dist(still[0][0], still[-1][0]) < 1, "control, without a second GOTO it stays")
    for fraction in (0.25, 0.5, 1.0):
        track = [p for p, _, _ in bench.track(SLEEPER, wake + placed + pause + bench.goto(275, 575, 5, fraction), 4, 16)]
        speeds = sorted(math.dist(a[::2], b[::2]) / 0.25 for a, b in zip(track, track[1:]))
        # The fastest quarter of a second: the rest is getting up to speed and stopping.
        claims.check(abs(speeds[-1] / 65 - fraction) < 0.08 * fraction, f"GOTO speed {fraction}: {speeds[-1]:.1f} units/s at most, spec {65 * fraction:.1f}")
    claims.check(math.dist(cell_of(bench.track(SLEEPER, wake + placed + pause + bench.goto(275, 575, 0xD), 4, 1)[0][0]), (285.5, 575.5)) < 1.0, "control, flags D with one cell does not walk")


def main(disc, directory):
    claims = Claims()
    path = next(p for p in sorted(directory.rglob("*")) if p.name.upper() == "SP.ZDB" and "MOUNTAIN_SP" in str(p).upper())
    entry = next(e for _, e in entries(path.read_bytes(), b"ZANM"))
    # The script with a WAIT_UNTIL long enough to write programs over, that waits on an INREGION.
    target = None
    for animation in animations(entry):
        for at, length in blocks(entry, animation):
            for c, op, words, _ in commands(entry, at + BLOCK_HEADER, at + length):
                if op == WAIT_UNTIL and words >= 50 and target is None:
                    target = (animation, c)
    if target is None:
        print("no script with a long wait")
        return 1
    animation, wait = target
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        ram = memory(psp)
        # By the list of symbols: the commands keep the character they found in their own words.
        offset = u32_at(entry, 0x20) + 8
        listed = entry[offset:offset + 64]
        found = [i for i in range(0, len(ram) - len(listed), 4) if ram[i:i + 64] == listed
                 and u32_at(ram, i - offset) == 0x08800000 + i - offset + 0x10]
        if len(found) != 1:
            print("the script is not in memory once")
            return 1
        base = 0x08800000 + found[0] - offset
        rows = [struct.unpack("<5I", psp.read(TABLE + HANDLER * i, HANDLER)) for i in range(COMMANDS)]
        # A symbol that this script uses for a character, the fourth of it, and where the game keeps the entry's list.
        symbol = 3
        number = locals_of(entry, animation)[symbol]
        want = struct.pack("<I", symbols(entry)[number])
        begin = base + offset
        assert psp.read(begin + 4 * number, 4) == want
        bench = Bench(psp, entry, base, wait, symbol, begin + 4 * number, rows)
        level = collision.loaded_level(psp, directory)
        for part in (targets, health, sleep, orders):
            print(part.__name__)
            part(bench, claims)
        print("regions")
        regions(bench, claims, directory, level)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_ai.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
