#!/usr/bin/env python3
"""Check what command 98, by which scripts have people say things, does (docs/re/gameplay-script.md).

Takes an FTB2 ISO, its extracted files, and the states that watch_gameplay_state.py makes. The bench is that of watch_gameplay_calls.py:
a script of the first mission says lines of that mission, and when it goes on is compared with how long those are.
"""
import pathlib
import struct
import sys
import zlib

from psp import launch
from watch_gameplay_calls import GATE, Bench, wait
from watch_gameplay_common import STAND, Claims, start
from watch_gameplay_operands import WAIT, command
from watch_gameplay_script import when

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_script import BLOCK_HEADER, animations, blocks, commands, entries, locals_of, symbols  # noqa: E402
from check_sound_list import archive, entry as of_kind  # noqa: E402

SAY, RATE, SHORT = 0x98, 44100, 0.1
WAITS, RADIO = 1, 4
TEAMMATE, NOBODY = (2, 1), (2, 9999)


def lengths(run):
    """Seconds of each sound that is a stream with a file, by its hash."""
    data = of_kind((run / "GLOBAL.ZDB").read_bytes(), b"ZSND")
    count, = struct.unpack_from("<I", data, 0)
    table, = struct.unpack_from("<I", data, 0x4C)
    files = {}
    for name in ("VAGSTORE.ZAR", "VAGS_ENG.ZAR"):
        for file, head in archive(run / "SOUNDS" / name):
            if (fact := head.find(b"fact")) > 0:
                files[zlib.crc32(file)] = struct.unpack_from("<I", head, fact + 8)[0] / RATE
    rows = [struct.unpack_from("<5I", data, at) for at in struct.unpack_from(f"<{count}I", data, table)]
    return {row[1]: files.get(row[2]) for row in rows}


def said(entry):
    """Of each command 98: its second operand, and the symbols it names."""
    for animation in animations(entry):
        own = locals_of(entry, animation)
        for at, length in blocks(entry, animation):
            for c, number, words, _ in commands(entry, at + BLOCK_HEADER, at + length):
                if number == SAY:
                    operands = struct.unpack_from(f"<{words - 1}I", entry, c + 4)
                    halves = [x for word in operands[5:] for x in (word & 0xFFFF, word >> 16)]
                    yield operands[1], [own[i] for i in halves[:(operands[1] >> 16 & 0xFF) // 2]]


class Speech(Bench):
    def __init__(self, psp, entry):
        super().__init__(psp, entry)
        animation = next(a for a in animations(entry) if any(b[0] == self.block for b in blocks(entry, a)))
        own = locals_of(entry, animation)
        self.locals, self.free = self.base + struct.unpack_from("<I", entry, animation + 0x28)[0], len(own) - 6

    def takes(self, flags, lines, target, later=0):
        """Seconds until the script goes on. The symbols it names are put in place of its own."""
        halves = [self.free + i for i in range(len(lines))] + [0] * (len(lines) % 2)
        words = [a | b << 16 for a, b in zip(halves[::2], halves[1::2])]
        body = command(SAY, 0, 0, len(lines) * 2 << 16 | len(lines) * 2 << 8 | 0x20 | flags, 0, *target, *words)
        self.load(wait(0.02 + later) + body + wait(0.1))
        for i, symbol in enumerate(lines):
            self.psp.write(self.locals + 2 * (self.free + i), struct.pack("<H", symbol))
        begin = when(self.psp, self.rows[WAIT][3], self.at + len(GATE), 200_000)
        after = when(self.psp, self.rows[WAIT][3], self.at + len(GATE) + len(wait(0)) + len(body), 14_000_000)
        return None if begin is None or after is None else after / 1e6 - 0.02 - later


def main(disc, directory):
    claims = Claims()
    run = next(p for p in directory.rglob("RUN") if p.is_dir())
    last = {}
    for path in sorted(run.rglob("*.ZDB")):
        for _, entry in entries(path.read_bytes(), b"ZANM"):
            try:
                names = symbols(entry)
                for flags, lines in said(entry):
                    last[path, flags, tuple(names[i] for i in lines)] = flags
            except (ValueError, struct.error):
                pass
    long = lengths(run)
    known = [k for k in last if all(name in long for name in k[2])]
    claims.check(len(known) > 0.9 * len(last) and all((f >> 16 & 0xFF) == (f >> 8 & 0xFF) and f >> 16 & 1 == 0 for f in last.values()),
                 f"static: {len(known)} of {len(last)} different ones name sounds of the list only; twice the number of them is there twice")
    entry = next(e for _, e in entries((run / "MOUNTAIN_SP" / "SP.ZDB").read_bytes(), b"ZANM"))
    names = symbols(entry)
    by = {}
    for _, lines in said(entry):
        by.setdefault(long.get(names[lines[0]]), lines[0])
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        bench = Speech(psp, entry)
        times = sorted(t for t in by if t)[2:8]
        took = {t: bench.takes(WAITS | RADIO, [by[t]], TEAMMATE) for t in times}
        claims.check(all(v and -0.02 < v - t < SHORT for t, v in took.items()), f"the script goes on when a line is over, length and time: {({round(t, 2): v and round(v, 2) for t, v in took.items()})}")
        quick = {f: bench.takes(f, [by[times[0]]], TEAMMATE) for f in (RADIO, 0)}
        claims.check(all(v is not None and v < SHORT for v in quick.values()), f"without 1 it goes on at once: {quick}")
        none = {f: bench.takes(f, [by[times[0]]], NOBODY) for f in (WAITS | RADIO, WAITS)}
        claims.check(none[WAITS] < SHORT and none[WAITS | RADIO] > times[0] - 0.05, f"nobody to say it: without 4 it is not said, with 4 it is: {none}")
        with_mate = bench.takes(WAITS, [by[times[0]]], TEAMMATE)
        claims.check(with_mate > times[0] - 0.05, f"control, the teammate says it without 4: {with_mate}")
        picked = [bench.takes(WAITS | RADIO, [by[t] for t in times[:4]], TEAMMATE, later=0.05 * i) for i in range(12)]
        which = [min(times[:4], key=lambda t: abs(v - 0.045 - t)) for v in picked]
        claims.check(len(set(which)) >= 3 and all(abs(v - 0.045 - t) < SHORT for v, t in zip(picked, which)), f"of four lines of {[round(t, 2) for t in times[:4]]} it says one, by chance: {[round(v, 2) for v in picked]}")
        if None in by:
            print(f"      a line without a file: {bench.takes(WAITS | RADIO, [by[None]], TEAMMATE)}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_speech.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
