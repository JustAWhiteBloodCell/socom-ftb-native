#!/usr/bin/env python3
"""Check what command 90 has someone play (docs/re/gameplay-script.md). Takes an FTB2 ISO, its extracted files, and the states that
watch_gameplay_state.py makes.

The bench is that of watch_gameplay_goto.py: one man of the first mission is woken and stands; the clips he plays are read 20 times a second.
"""
import math
import pathlib
import struct
import sys

from psp import launch
from watch_combat_falls import PLAYED, STEP, loaded
from watch_gameplay_ai import ASLEEP, SET, SLEEPER, bits, characters, command, u32
from watch_gameplay_common import STAND, Claims, start
from watch_gameplay_goto import HOME, PLAY, Sent, wait
from watch_gameplay_script import memory

sys.dont_write_bytecode = True
EVERY = 0.05


def plays(sent, known, hash_, seconds, kind, until=12.0):
    """[(when, {numbers of clips}, how far it is)] from when he is told to"""
    psp, bench = sent.psp, sent.bench
    order = command(PLAY, 0, 0, 0, 0, bits(seconds), 0, 0, 0, kind, *bench.selector(), 0, hash_)
    bench.run(SLEEPER, bench.param(SET, ASLEEP, 0) + bench.goto(*HOME, 0x10005) + wait(0.5) + order)
    out = []
    for i in range(int(until / EVERY)):
        psp.run_for(int(EVERY * 1e6))
        at = characters(psp)[0][SLEEPER]
        data = psp.read(u32(psp, at + PLAYED), 4 * STEP) if u32(psp, at + PLAYED) else b""
        out.append((round(i * EVERY, 2), [known.get(struct.unpack_from("<I", data, STEP * k)[0]) for k in range(len(data) // STEP)], characters(psp)[1][SLEEPER][0]))
    return out


def spans(track, number):
    """When a clip is the first or any of those played: [(from, to)]"""
    out = []
    for when, numbers, _ in track:
        if number in numbers:
            if out and when - out[-1][1] < 2.5 * EVERY:
                out[-1][1] = when
            else:
                out.append([when, when])
    return out


def main(disc, directory):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        sent = Sent(psp, directory)
        known = loaded(memory(psp), directory)
        def when_(hash_, number, seconds, kind, until):
            track = plays(sent, known, hash_, seconds, kind, until)
            return spans(track, number), track

        button = {s: when_(0x33111508, 213, s, 0x4040401, 3.0)[0] for s in (0.65, 0.0)}
        claims.check(all(len(v) == 1 and 0.5 < v[0][1] - v[0][0] + EVERY < 0.8 for v in button.values()), f"an action's clip is played once, 213 of 0.8 s, whatever the seconds of the command: {button}")
        again, _ = when_(0x8108B710, 322, 0.0, 0x4040401, 9.0)
        claims.check(len(again) == 1 and again[0][1] > 8.8, f"one that repeats goes on, 322 of 7 s: {again}")
        walked, track = when_(0xFC241E87, 266, 0.0, 0x6040401, 5.0)
        claims.check(len(walked) == 1 and 3.0 < walked[0][1] - walked[0][0] < 3.6 and math.dist(track[0][2], track[-1][2]) > 8, f"266 of 3.5 s, once, which carries him: {walked}, {math.dist(track[0][2], track[-1][2]):.1f}")
        other, _ = when_(0xC077CA02, 204, 0.0, 0x4040401, 2.0)
        claims.check(204 in known.values() and not other, "one that his kind does not have is not played")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_animate.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
