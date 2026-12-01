#!/usr/bin/env python3
"""Check which way LOOKAT has someone look (docs/re/gameplay-script.md). Takes an FTB2 ISO, its extracted files, and the states that
watch_gameplay_state.py makes. The bench is that of watch_gameplay_goto.py: one man of the first mission, who stands.
"""
import math
import pathlib
import sys

from psp import launch
from watch_gameplay_ai import ASLEEP, SET, SLEEPER, bits, characters, command
from watch_gameplay_common import STAND, Claims, start
from watch_gameplay_goto import HOME, Sent, wait
from watch_gameplay_sight import facing

sys.dont_write_bytecode = True
LOOK, NOBODY = 0x89, (0xFFFF0000, 0xFFFFFFFF)
PLACE, PERSON, WAY, WAITS = 1, 2, 3, 0x30
NEAR = 12


def main(disc, directory):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        sent = Sent(psp, directory)
        bench = sent.bench

        def look(flags, hold=-1.0, at=(0, 0, 0), whom=NOBODY):
            return command(LOOK, 0, 0, bits(hold), 0, bits(-1.0), bits(0.85), flags, *map(bits, at), *bench.selector(), *whom, 0, 0)

        def faces(program, seconds):
            bench.run(SLEEPER, bench.param(SET, ASLEEP, 0) + bench.goto(*HOME, 0x10005) + wait(0.5) + program)
            psp.run_for(int((0.55 + seconds) * 1e6))
            return facing(sent.mission, SLEEPER)

        def off(angle, wanted):
            return abs(math.degrees(math.remainder(angle - wanted, 2 * math.pi)))

        ways = [off(faces(look(k << 24 | 0x100 | WAY), 2.0), math.pi - k * math.pi / 4) for k in range(8)]
        claims.check(all(v < NEAR for v in ways), f"3: of eight ways, from 180 degrees on, 45 less each: {[round(v) for v in ways]} off")
        angle = faces(look(0x100 | PLACE), 2.0)
        x, _, z = characters(psp)[1][SLEEPER][0]
        claims.check(off(angle, math.atan2(-x, -z)) < NEAR, f"1: to a place, {off(angle, math.atan2(-x, -z)):.0f} off")
        angle = faces(look(0x100 | PERSON, whom=(2, 1)), 2.0)
        mate, (x, _, z) = characters(psp)[1][1][0], characters(psp)[1][SLEEPER][0]
        claims.check(off(angle, math.atan2(mate[0] - x, mate[2] - z)) < NEAR, f"2: to somebody, {off(angle, math.atan2(mate[0] - x, mate[2] - z)):.0f} off")
        once, waited = (faces(look(2 << 24 | 0x100 | WAY | more, hold) + look(4 << 24 | 0x100 | WAY), 0.8) for more, hold in ((0, -1.0), (WAITS, 1.0)))
        claims.check(off(once, 0) < NEAR and off(waited, 0) > 40, f"the next order is at once, and with 30 and a hold of 1 after the turn: {math.degrees(once):.0f}, {math.degrees(waited):.0f}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_lookat.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
