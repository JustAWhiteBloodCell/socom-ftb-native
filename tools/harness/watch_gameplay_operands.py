#!/usr/bin/env python3
"""Check the operands in docs/re/gameplay-script.md by running the game's own commands. Takes an FTB2 ISO, its extracted
files, and the states that watch_gameplay_state.py makes.

Short programs, made here, are written over a wait that a running script of the mission is at. Which of their calls the
game then makes, and when, shows what the commands mean.
"""
import itertools
import operator
import pathlib
import struct
import sys
import time

from psp import USER_RAM, launch
from watch_gameplay_common import STAND, Claims, start
from watch_gameplay_script import CALL_SEQUENCE, HANDLER, TABLE, VALVE, memory, when

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_script import (BLOCK_HEADER, COMMANDS, ELSE, ELSEIF, ENDIF, IF, WAIT_UNTIL, animations, blocks,  # noqa: E402
                                   commands, entries, locals_of, symbols)

WAIT, EXPRESSION, RANDOM_WEIGHT = 0x11, 0x30, 0x0C
NOT, AND, OR, OPEN, CLOSE = 1, 2, 3, 4, 5
LITERAL, VARIABLE = 0x200, 0x1A00
EQUAL, SET, ADD, SUBTRACT, MULTIPLY, UNION, BIT_TEST = 2, 0xB, 0xC, 0xD, 0xE, 0xF, 8
TAG = 0x0A000000


def command(number, flags, *operands, inner=b""):
    body = struct.pack(f"<{len(operands)}I", *operands) + inner
    return struct.pack("<I", (4 + len(body)) // 4 << 20 | flags << 16 | number) + body


def bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


def join(kind):
    return command(EXPRESSION, 2, kind)


class Bench:
    """A running script whose wait is replaced by programs."""

    def __init__(self, psp, entry, base, wait, symbol, record, rows):
        self.psp, self.at, self.symbol, self.record, self.rows = psp, base + wait, symbol, record, rows
        self.sequence = struct.unpack_from("<I", entry, wait + 7 * 4 + 4)[0]
        self.call = command(CALL_SEQUENCE, 2, self.sequence)
        self.true, self.false = self.equals(1), self.equals(2)

    def equals(self, value):
        return command(VALVE, 2, self.symbol, value, LITERAL | EQUAL)

    def gate(self):
        return command(WAIT_UNTIL, 2, 0x100, 0, inner=self.true)

    def load(self, body):
        start(self.psp, STAND, 100_000)
        self.psp.write(self.record + 4, struct.pack("<I", TAG | 1))
        # Never run off the end, into what is left of the script that was here.
        self.psp.write(self.at, self.gate() + body + command(WAIT, 0, 9, bits(600.0)))
        return self.at + len(self.gate())

    def first_call(self, body, microseconds=150_000):
        """Offset in a program of the first call made, and when; or None."""
        low, psp, handler = self.load(body), self.psp, self.rows[CALL_SEQUENCE][3]
        psp.client.call("cpu.breakpoint.add", address=handler, enabled=True, log=False,
                        condition=f"a0 >= 0x{low:08x} && a0 < 0x{low + len(body):08x}")
        try:
            begin = psp.status()["us"]
            psp.client.call("cpu.runUntilTime", us=begin + microseconds)
            deadline = time.monotonic() + 120
            while not (now := psp.status())["stepping"]:
                if time.monotonic() > deadline:
                    raise TimeoutError
                time.sleep(0.0005)
            return (psp.register("a0") - low, now["us"] - begin) if now["pc"] == handler else None
        finally:
            psp.pause()
            psp.client.call("cpu.breakpoint.remove", address=handler)

    def passes(self, condition):
        return self.first_call(command(IF, 2, 1, inner=condition) + self.call + command(ENDIF, 2, 1)) is not None


def evaluate(tokens, names):
    """The spec's reading: left to right, no precedence, NOT binds to what follows, neighbours join as AND."""
    def operand(at):
        if tokens[at] == NOT:
            value, at = operand(at + 1)
            return not value, at
        if tokens[at] == OPEN:
            value, at = run(at + 1)
            return value, at + 1
        return names[tokens[at]], at + 1

    def run(at):
        value, at = operand(at)
        while at < len(tokens) and tokens[at] != CLOSE:
            kind = AND
            if tokens[at] in (AND, OR):
                kind, at = tokens[at], at + 1
            right, at = operand(at)
            value = value and right if kind == AND else value or right
        return value, at

    return run(0)[0]


def variables(bench, claims):
    """Runs the routine of VALVE itself on every kind."""
    psp = bench.psp
    low = bench.load(command(IF, 2, 1, inner=bench.true) + bench.call)
    handler = bench.rows[VALVE][3]
    here = low + 8
    when(psp, handler, here, 300_000)
    back, stack = psp.register("ra"), psp.register("sp")

    def run(value, operand, kind):
        psp.write(bench.record + 4, struct.pack("<I", TAG | value & 0xFFFFFF))
        psp.write(here, command(VALVE, 2, bench.symbol, operand & 0xFFFFFFFF, kind))
        for name, number in (("a0", here), ("ra", back), ("sp", stack), ("pc", handler)):
            psp.set_register(name, number)
        psp.run_to(back)
        return psp.register("v0"), struct.unpack("<I", psp.read(bench.record + 4, 4))[0] & 0xFFFFFF

    values = (0, 1, 2, 3, 5, 6, 9, 0x10000)
    tests = {1: operator.ne, 2: operator.eq, 3: operator.gt, 4: operator.lt, 5: operator.ge, 6: operator.le, 8: lambda a, b: bool(a & b)}
    for kind, what in tests.items():
        good = sum(run(a, b, LITERAL | kind)[0] == what(a, b) for a in values for b in (0, 1, 2, 5))
        claims.check(good == 4 * len(values), f"test {kind} gives the spec's answer: {good} of {4 * len(values)}")
    changes = {SET: lambda a, b: b, ADD: lambda a, b: a + b, SUBTRACT: lambda a, b: max(0, a - b), MULTIPLY: lambda a, b: a * b, UNION: lambda a, b: a | b}
    for kind, what in changes.items():
        good = sum(run(a, b, LITERAL | kind)[1] == what(a, b) & 0xFFFFFF for a in values for b in (0, 1, 2, 5, 300))
        claims.check(good == 5 * len(values), f"change {kind:X} gives the spec's value: {good} of {5 * len(values)}")
    wrong = sum(run(a, b, LITERAL | 3)[0] == (a >= b) for a in values for b in (0, 1, 2, 5))
    claims.check(wrong < 4 * len(values), f"control, test 3 read as 'at least': {wrong} of {4 * len(values)}")
    claims.check(run(0xFFFFFF, 0, LITERAL | 4)[0] == 0 and run(0xFFFFFF, 0, LITERAL | 3)[0] == 1, "FFFFFF is more than 0: no sign")
    claims.check(run(0, 0x1000000 | 7, LITERAL | SET)[1] == 7, "a value is 24 bits")
    claims.check([run(2, bench.symbol, VARIABLE | k)[0] for k in (1, 2, 3, 4, 5, 6)] == [0, 1, 0, 0, 1, 1], "kind 1A compares with another variable: here with itself")
    same = [run(a, 1, 0x300 | k)[0] for a in values for k in (2, 3, 4)]
    claims.check(not any(same), "kind 03 is never true for this variable")


def joins(bench, claims):
    t, f = bench.true, bench.false
    forms = {"x AND y": ("x", AND, "y"), "x OR y": ("x", OR, "y"), "NOT x": (NOT, "x"), "x y": ("x", "y"), "x AND NOT y": ("x", AND, NOT, "y"),
             "x AND y OR z": ("x", AND, "y", OR, "z"), "x OR y AND z": ("x", OR, "y", AND, "z"), "x AND (y OR z)": ("x", AND, OPEN, "y", OR, "z", CLOSE),
             "(x OR y) AND z": (OPEN, "x", OR, "y", CLOSE, AND, "z"), "NOT (x OR y)": (NOT, OPEN, "x", OR, "y", CLOSE)}
    flat = 0
    for name, tokens in forms.items():
        letters = sorted({k for k in tokens if isinstance(k, str)})
        good, total = 0, 0
        for values in itertools.product((True, False), repeat=len(letters)):
            names = dict(zip(letters, values))
            code = b"".join((t if names[k] else f) if isinstance(k, str) else join(k) for k in tokens)
            got = bench.passes(code)
            good += got == evaluate(tokens, names)
            total += 1
            if name == "x OR y AND z":
                flat += got == (names["x"] or (names["y"] and names["z"]))
        claims.check(good == total, f"{name}: {good} of {total} as the spec says")
    claims.check(flat < 8, f"control, AND before OR in 'x OR y AND z': {flat} of 8")


def branches(bench, claims):
    t, f, call = bench.true, bench.false, bench.call
    for x, y in itertools.product((t, f), repeat=2):
        body = command(IF, 2, 1, inner=x) + call
        second = len(body)
        body += command(ELSEIF, 2, 1, inner=y) + call
        third = len(body)
        body += command(ELSE, 2, 1) + call + command(ENDIF, 2, 1)
        got = bench.first_call(body)
        want = second - len(call) if x == t else third - len(call) if y == t else third + 8
        claims.check(got is not None and got[0] == want, f"IF {x == t}, ELSEIF {y == t}: the call at {got and got[0]}, spec {want}")


def waits(bench, claims):
    frame = 0.0145  # the longest seen here
    for seconds in (0.07, 0.2, 0.4, 0.7):
        got = bench.first_call(command(WAIT, 0, 9, bits(seconds)) + bench.call, 1_500_000)
        claims.check(got is not None and abs(got[1] / 1e6 - seconds) < frame, f"WAIT 9, {seconds} s: {got and got[1] / 1e6:.3f} s, within one frame")
    for name, kind, operands, seconds in (("9, 0.1 s", 9, (0.1,), 0.1), ("9, 0.3 s", 9, (0.3,), 0.3), ("0A, 0.1 s", 10, (0.1,), 0.1),
                                          ("29, (0.1, 0.5, 0)", 0x29, (0.1, 0.5, 0.0), 0.5), ("29, (0.5, 0.1, 0)", 0x29, (0.5, 0.1, 0.0), 0.1)):
        got = bench.first_call(command(WAIT, 0, kind, *map(bits, operands)) + bench.call, 900_000)
        claims.check(got is not None and abs(got[1] / 1e6 - seconds) < frame, f"WAIT {name}: {got and got[1] / 1e6:.3f} s, spec {seconds} s within one frame")
    for count in (1, 2, 10):
        got = bench.first_call(command(WAIT, 0, 0x10, count) + bench.call, 900_000)
        one = bench.first_call(bench.call)
        # A frame is 10 to 14 ms here.
        claims.check(got is not None and 0.0095 * count < (got[1] - one[1]) / 1e6 < 0.0145 * count, f"WAIT 10, {count} frames: {(got[1] - one[1]) / 1000 if got else None} ms more than none")
    shares = []
    for spread in (0.5, 1.0, 2.0):
        got = bench.first_call(command(WAIT, 0, 0x29, bits(0.1), bits(0.1), bits(spread)) + bench.call, 3_000_000)
        shares.append((got[1] / 1e6 - 0.1) / spread)
    claims.check(all(0 <= x <= 1.02 for x in shares) and max(shares) - min(shares) < 0.03, f"WAIT 29, third operand adds one random share of itself: {[round(x, 3) for x in shares]} (one state, so one share)")


def chance(bench, claims):
    psp, handler = bench.psp, bench.rows[RANDOM_WEIGHT][3]
    low = bench.load(command(IF, 2, 1, inner=command(RANDOM_WEIGHT, 2, bits(0.5))) + bench.call)
    here = low + 8
    when(psp, handler, here, 300_000)
    back, stack = psp.register("ra"), psp.register("sp")
    for weight in (0.0, 0.1, 0.3, 0.5, 0.9, 1.0):
        psp.write(here, command(RANDOM_WEIGHT, 2, bits(weight)))
        hits = 0
        for _ in range(400):
            for name, number in (("a0", here), ("ra", back), ("sp", stack), ("pc", handler)):
                psp.set_register(name, number)
            psp.run_to(back)
            hits += psp.register("v0") & 1
        claims.check(abs(hits / 400 - weight) <= 3.5 * (weight * (1 - weight) / 400) ** 0.5, f"RANDOM_WEIGHT {weight}: true in {hits / 400:.3f} of 400")


def main(disc, directory):
    claims = Claims()
    path = next(p for p in sorted(directory.rglob("*")) if p.name.upper() == "MOUNTAIN.ZDB")
    entry = next(e for _, e in entries(path.read_bytes(), b"ZANM"))
    names = symbols(entry)
    target = None
    for animation in animations(entry):
        for at, length in blocks(entry, animation):
            code = list(commands(entry, at + BLOCK_HEADER, at + length))
            for (c, op, words, _), (_, after, *_) in zip(code, code[1:]):
                if op == WAIT_UNTIL and after == CALL_SEQUENCE and words == 7 and struct.unpack_from("<2I", entry, c + 20) == (1, 0x202):
                    target = target or (animation, c)
    if target is None:
        print("no animation of the wanted shape")
        return 1
    animation, wait = target
    symbol = struct.unpack_from("<I", entry, wait + 16)[0]
    valve = names[locals_of(entry, animation)[symbol]]
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        ram = memory(psp)
        code = entry[wait + 12:wait + 36]
        found = [i for i in range(0, len(ram) - 24, 4) if ram[i:i + 24] == code and struct.unpack_from("<I", ram, i - wait - 12)[0] == USER_RAM + i - wait - 12 + 0x10]
        records = [USER_RAM + i for i in range(0x1000000, len(ram) - 8, 4) if ram[i:i + 4] == struct.pack("<I", valve) and ram[i + 7] == 0x0A]
        if len(found) != 1 or len(records) != 1:
            print("the script is not in memory once")
            return 1
        rows = [struct.unpack("<5I", psp.read(TABLE + HANDLER * i, HANDLER)) for i in range(COMMANDS)]
        bench = Bench(psp, entry, USER_RAM + found[0] - wait - 12, wait, symbol, records[0], rows)
        for part in (variables, joins, branches, waits, chance):
            print(part.__name__)
            part(bench, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_operands.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
