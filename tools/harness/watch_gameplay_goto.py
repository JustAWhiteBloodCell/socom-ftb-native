#!/usr/bin/env python3
"""Check when a script goes on that sends someone somewhere, by GOTO (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its extracted files, and the
states that watch_gameplay_state.py makes.

The bench is that of watch_gameplay_ai.py: one man of the first mission is woken, put at a cell, and sent.
"""
import math
import pathlib
import struct
import sys
import time

import watch_gameplay_ai as ai
from psp import launch
from watch_gameplay_ai import ASLEEP, GOTO, SET, SLEEPER, WAIT, Bench, bits, cell_of, characters, command, u32_at
from watch_gameplay_common import STAND, Claims, start
from watch_gameplay_mission import Mission
from watch_gameplay_operands import HANDLER, TABLE, WAIT_UNTIL
from watch_gameplay_script import memory, when

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_script import BLOCK_HEADER, COMMANDS, animations, blocks, commands, entries, locals_of, symbols  # noqa: E402

HOME, FOLDER = (285, 575), "MOUNTAIN_SP"
ROUTE, ENDS = 43, ((323, 577), (338, 548))  # a route of that mission, and its two ends
PLAY, SIGNAL = 0x90, 0x97
TOP, THERE = 65.0, 5.5


def wait(seconds):
    return command(WAIT, 0, 9, bits(seconds))


def made(psp, directory):
    """The bench that watch_gameplay_ai.py makes."""
    path = next(p for p in sorted(directory.rglob("SP.ZDB")) if p.parent.name == FOLDER)
    entry = next(e for _, e in entries(path.read_bytes(), b"ZANM"))
    animation, place = next((a, c) for a in animations(entry) for at, length in blocks(entry, a)
                            for c, op, words, _ in commands(entry, at + BLOCK_HEADER, at + length) if op == WAIT_UNTIL and words >= 50)
    ram, offset = memory(psp), u32_at(entry, 0x20) + 8
    listed = entry[offset:offset + 64]
    found = [i for i in range(0, len(ram) - 64, 4) if ram[i:i + 64] == listed and u32_at(ram, i - offset) == 0x08800000 + i - offset + 0x10]
    base = 0x08800000 + found[0] - offset
    rows = [struct.unpack("<5I", psp.read(TABLE + HANDLER * i, HANDLER)) for i in range(COMMANDS)]
    return Bench(psp, entry, base, place, 3, base + offset + 4 * locals_of(entry, animation)[3], rows)


class Sent:
    def __init__(self, psp, directory):
        self.psp, self.bench = psp, made(psp, directory)
        self.bench.run(SLEEPER)
        self.mission = Mission(psp, directory, FOLDER)

    def order(self, cells, flags, speed=1.0):
        return command(GOTO, 0, 0, *self.bench.selector(), bits(speed), flags, *(x << 13 | z for x, z in cells))

    def timed(self, order, limit=12.0, before=b"", act=None, home=HOME):
        """(seconds until the script goes on, or None; where the man is then). act: a time, and what is done then."""
        psp, bench = self.psp, self.bench
        head = bench.param(SET, ASLEEP, 0) + bench.goto(*home, 0x10005) + before + wait(0.5)
        low, row = bench.run(SLEEPER, head + order + wait(0.05)), bench.rows[WAIT][3]
        when(psp, row, low + len(head) - len(wait(0.5)), 1_000_000)
        zero = psp.status()["us"]
        psp.client.call("cpu.breakpoint.add", address=row, enabled=True, log=False, condition=f"a0 == 0x{low + len(head) + len(order):08x}")
        done = None
        for stop in ([act[0], limit] if act else [limit]):
            psp.client.call("cpu.runUntilTime", us=zero + int(stop * 1e6))
            while not psp.status()["stepping"]:
                time.sleep(0.0005)
            if psp.status()["pc"] == row:
                done = (psp.status()["us"] - zero) / 1e6 - 0.5
                break
            if act and stop == act[0]:
                act[1]()
        psp.pause()
        psp.client.call("cpu.breakpoint.remove", address=row)
        return done, cell_of(characters(psp)[1][SLEEPER][0])


def apart(at, cell):
    return 10 * math.dist(at, (cell[0] + 0.5, cell[1] + 0.5))


def main(disc, directory):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        sent = Sent(psp, directory)
        out = {(c, s): sent.timed(sent.order([c], 5, s)) for c, s in (((275, 575), 1.0), ((281, 575), 0.25), ((280, 575), 1.0), ((285, 580), 1.0), ((275, 575), 0.3))}
        claims.check(all(t is not None and apart(at, c) < THERE for (c, _), (t, at) in out.items()),
                     f"it goes on when they are within 5.5: {[(round(t, 2), round(apart(at, c), 1)) for (c, _), (t, at) in out.items()]}")
        claims.check(all(t > (apart((HOME[0] + 0.5, HOME[1] + 0.5), c) - 5) / (TOP * s) for (c, s), (t, _) in out.items()), "and not before they can be")
        for name, order in (("a cell that cannot be reached", sent.order([(5, 5)], 5)), ("another", sent.order([(265, 575)], 5)), ("put there", sent.order([(280, 575)], 0x10005)), ("a route", sent.order([(0, 0)], 0x20001))):
            t, at = sent.timed(order, 3)
            claims.check(t is not None and t < 0.1, f"{name}: at once, {t}")
        picked = [sent.timed(sent.order([(280, 575), (285, 580), (285, 570)], 0xD), before=wait(0.05 * i)) for i in range(12)]
        which = {min(((280, 575), (285, 580), (285, 570)), key=lambda c: apart(at, c)) for _, at in picked}
        claims.check(len(which) == 3 and all(min(apart(at, c) for c in which) < THERE for _, at in picked), f"of three cells they go to one, by chance: {[tuple(round(v) for v in at) for _, at in picked]}")
        t, at = sent.timed(sent.order([(275, 575)], 5, 0.3), act=(2.5, lambda: sent.mission.kill(SLEEPER)))
        claims.check(t is not None and 1.5 < t < 2.6 and apart(at, (275, 575)) > 20, f"who dies on the way: it goes on, after {t}")
        t, at = sent.timed(sent.order([(280, 575)], 5), 8, before=sent.bench.param(SET, ASLEEP, 1))
        claims.check(t is None and apart(at, HOME) < 2, f"who sleeps does not go, and is waited for: {t}")
        route = command(GOTO, 0, 0, *sent.bench.selector(), bits(1.0), ROUTE << 24 | 0x20001, 0)
        t, at = sent.timed(route, 3, home=ENDS[0])
        psp.run_for(9_000_000)
        end = cell_of(characters(psp)[1][SLEEPER][0])
        psp.run_for(4_000_000)
        stays = cell_of(characters(psp)[1][SLEEPER][0])
        claims.check(t < 0.1 and apart(end, ENDS[1]) < 15 and apart(stays, ENDS[1]) < 15, f"a route: the script goes on after {t:.2f}, they walk it once and stay at its end: {tuple(round(v) for v in end)}, {tuple(round(v) for v in stays)}")
        t, at = sent.timed(command(SIGNAL, 0, 0, 2, *sent.bench.selector(), 0, 0, 0, 0) + route + sent.order([ENDS[0]], 5), 20, home=ENDS[0])
        claims.check(t is not None and t > 8 and apart(at, ENDS[0]) < THERE, f"a next order waits until then: to the end and back in {t}")
        t = {h: sent.timed(command(PLAY, 0, 0, 0, 0, bits(s), 0, 0, 0, 0x4040401, *sent.bench.selector(), 0, h), 4)[0] for h, s in ((0x33111508, 0.65), (0x967BB33D, 0.65), (0x12345678, 0.65))}
        none = sent.timed(command(PLAY, 0, 0, 0, 0, 0, 0, 0, 0, 0x4040401, *sent.bench.selector(), 0, 0x33111508), 4)[0]
        claims.check(all(abs(v - 0.65) < 0.05 for v in t.values()) and none < 0.1, f"command 90 takes the seconds of its fourth operand, whatever its hash: {t}, with 0 {none}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_goto.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
