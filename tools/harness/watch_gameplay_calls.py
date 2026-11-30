#!/usr/bin/env python3
"""Check how scripts start and stop each other (docs/re/gameplay-script.md). Takes an FTB2 ISO, its extracted files, and
the states that watch_gameplay_state.py makes.

A script of the first mission that is at a wait is made to call, stop and invalidate other scripts that it has the names
of, with programs made here. What the called ones then do is watched.
"""
import pathlib
import struct
import sys

from psp import USER_RAM, launch
from watch_gameplay_common import STAND, Claims, start
from watch_gameplay_operands import HANDLER, RANDOM_WEIGHT, TABLE, WAIT, bits, command
from watch_gameplay_script import memory, when

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_script import (BLOCK_HEADER, COMMANDS, ENDIF, IF, WAIT_UNTIL, animations, blocks, commands, entries,  # noqa: E402
                                   header, locals_of, symbols)

CALL, STOP, INVALIDATE, BREAK, WHILE, END_WHILE = 0x32, 0x33, 0x36, 0x31, 0x2C, 0x2D
WAITS = 0x200  # a call's flag
BACKGROUND, OTHER = 0, 4


def wait(seconds):
    return command(WAIT, 0, 9, bits(seconds))


GATE = command(WAIT_UNTIL, 2, 0x100, 0, inner=command(RANDOM_WEIGHT, 2, bits(1.0)))
STEP = len(wait(0.3))


class Bench:
    """A script at a wait, whose symbols name two others; programs replace its wait and the code of those."""

    def __init__(self, psp, entry):
        self.psp, names = psp, symbols(entry)
        ram = memory(psp)
        scripts = {names[locals_of(entry, a)[1]]: a for a in animations(entry) if len(locals_of(entry, a)) > 1}
        at = header(entry)(8) + 8
        self.base = USER_RAM + ram.find(entry[at:at + 64]) - at
        self.rows = [struct.unpack("<5I", psp.read(TABLE + HANDLER * i, HANDLER)) for i in range(COMMANDS)]
        self.slots = None
        for animation in animations(entry):
            own = locals_of(entry, animation)
            called = [i for i, g in enumerate(own) if i != 1 and names[g] in scripts and len(list(blocks(entry, scripts[names[g]]))) == 1]
            found = [b for b in blocks(entry, animation) if next(commands(entry, b[0] + BLOCK_HEADER, b[0] + b[1]))[1] == WAIT_UNTIL]
            if len(called) >= 2 and found and found[0][1] > 600:
                code = [next(blocks(entry, scripts[names[own[i]]])) for i in called]
                fit = [(i, c) for i, c in zip(called, code) if c[1] > 160]
                if len(fit) >= 2 and self.running(entry, found[0][0] + BLOCK_HEADER):
                    self.at, self.block, self.slots = self.base + found[0][0] + BLOCK_HEADER, found[0][0], [i for i, _ in fit[:2]]
                    self.firsts = [self.base + c[0] + BLOCK_HEADER for _, c in fit[:2]]
                    return

    def running(self, entry, offset):
        """Whether the game is at that wait now."""
        start(self.psp, STAND, 100_000)
        return when(self.psp, self.rows[WAIT_UNTIL][3], self.base + offset, 200_000) is not None

    def call(self, flags=BACKGROUND, slot=0):
        return command(CALL, 2, self.slots[slot] << 24 | flags, 0x100 if flags == OTHER else 0, 0, 0)

    def on(self, number, slot=0):
        return command(number, 2, self.slots[slot])

    def load(self, body, called=None, ends=False):
        start(self.psp, STAND, 100_000)
        self.psp.write(self.at, GATE + body + wait(600.0))
        for first in self.firsts:
            self.psp.write(first, called or wait(0.3) + wait(0.3) + wait(0.3) + wait(600.0))
            if ends:  # the length of the block, so that what was there before is not run on into
                self.psp.write(first - BLOCK_HEADER + 12, struct.pack("<I", BLOCK_HEADER + len(called)))

    def reaches(self, body, number, microseconds=1_600_000, slot=0, called=None):
        """Whether the called script gets to its command of that number."""
        self.load(body, called)
        return when(self.psp, self.rows[WAIT][3], self.firsts[slot] + number * STEP, microseconds)


def calling(b, claims):
    claims.check(b.reaches(b.call(), 0, 300_000) is not None, "a call starts the script")
    claims.check(b.reaches(b.call(slot=1), 0, 300_000) is None, "control, a call of the other does not start this one")
    claims.check(b.reaches(b"", 0, 300_000) is None, "control, without a call it does not start")
    own = b.reaches(b.call(WAITS) + wait(0.1), 0, 300_000)
    b.load(b.call(WAITS) + wait(0.1))
    after = b.at + len(GATE) + len(b.call(WAITS))
    waited = when(b.psp, b.rows[WAIT][3], after, 1_500_000)
    b.load(b.call(BACKGROUND) + wait(0.1))
    plain = when(b.psp, b.rows[WAIT][3], after, 1_500_000)
    claims.check(own is not None and waited is None and plain is not None and plain < 60_000,
                 f"with flag 200 the caller does not go on within 1.5 s, while it runs; without it after {plain} us")
    b.load(b.call(WAITS) + wait(0.1), wait(0.3) + wait(0.2), True)
    done = when(b.psp, b.rows[WAIT][3], after, 1_500_000)
    claims.check(done is not None and 400_000 < done < 700_000, f"with the called script over after 0.5 s the caller goes on at {done} us")


def stopping(b, claims):
    for flags, name in ((BACKGROUND, "0"), (OTHER, "4")):
        none = b.reaches(b.call(flags), 2)
        stopped = b.reaches(b.call(flags) + wait(0.1) + b.on(STOP), 2)
        other = b.reaches(b.call(flags) + wait(0.1) + b.on(STOP, 1), 2)
        claims.check(none is not None and stopped is None and other is not None, f"called with flag {name}: STOP ends it, not stopping or stopping another does not")


def invalidating(b, claims):
    claims.check(b.reaches(b.on(INVALIDATE) + b.call(), 0, 400_000) is None, "INVALIDATE before the call: it does not start")
    claims.check(b.reaches(b.on(INVALIDATE, 1) + b.call(), 0, 400_000) is not None, "control, invalidating another")
    claims.check(b.reaches(b.call() + wait(0.1) + b.on(INVALIDATE), 2) is not None, "one that runs goes on after it")
    claims.check(b.reaches(b.on(STOP) + b.call(), 2) is not None, "STOP before the call changes nothing")
    again = b.call() + wait(0.1) + b.on(STOP) + wait(0.05) + b.call()
    claims.check(b.reaches(again, 2) is not None, "one that was stopped starts again when called")


def loop(b, body, microseconds):
    """What is after a WHILE without conditions, around a body: when it is reached."""
    offset = BLOCK_HEADER + len(GATE)
    head = command(WHILE, 2, 0)
    end = offset + len(head) + len(body)
    program = command(WHILE, 2, end << 16 | 1) + body + command(END_WHILE, 2, offset << 16)
    b.load(program + wait(0.2))
    return when(b.psp, b.rows[WAIT][3], b.at + len(GATE) + len(program), microseconds)


def breaking(b, claims):
    claims.check(loop(b, wait(0.1), 1_500_000) is None, "control, WHILE without a condition never ends")
    claims.check(loop(b, wait(0.1) + command(BREAK, 2), 1_500_000) is not None, "BREAK leaves it")
    inside = command(IF, 2, 1, inner=command(RANDOM_WEIGHT, 2, bits(1.0))) + command(BREAK, 2) + command(ENDIF, 2, 1)
    claims.check(loop(b, wait(0.1) + inside, 1_500_000) is not None, "BREAK in an IF that holds leaves it")
    never = command(IF, 2, 1, inner=command(RANDOM_WEIGHT, 2, bits(0.0))) + command(BREAK, 2) + command(ENDIF, 2, 1)
    claims.check(loop(b, wait(0.1) + never, 1_500_000) is None, "control, in an IF that does not hold it does not")


def main(disc, directory):
    claims = Claims()
    path = next(p for p in sorted(directory.rglob("*")) if str(p).upper().replace("\\", "/").endswith("/MOUNTAIN_SP/SP.ZDB"))
    entry = next(e for _, e in entries(path.read_bytes(), b"ZANM"))
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        bench = Bench(psp, entry)
        if bench.slots is None:
            print("no script of the wanted shape")
            return 1
        for part in (calling, stopping, invalidating, breaking):
            print(part.__name__, flush=True)
            part(bench, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_calls.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
