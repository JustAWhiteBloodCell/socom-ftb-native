#!/usr/bin/env python3
"""Check what FADE_SCREEN does (docs/re/gameplay-script.md). Takes an FTB2 ISO, its extracted files, and the states that
watch_gameplay_state.py makes. The bench is that of watch_gameplay_goto.py; the colour over the picture is read eight times.
"""
import pathlib
import sys

from psp import launch
from watch_gameplay_ai import SLEEPER, bits, command, u32
from watch_gameplay_common import STAND, Claims, start
from watch_gameplay_goto import Sent, wait

sys.dont_write_bytecode = True
FADE, COLOUR = 0x4E, 0x08D3061C
BLACK = 0xFF000000
TO, FROM, CLEARS = 1, 2, 4


def fade(back, to, whole, flags, colour=BLACK):
    return command(FADE, 0, colour, 0, bits(back), bits(to), bits(whole), flags)


def main(disc, directory):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        sent = Sent(psp, directory)

        def seen(program, times):
            sent.bench.run(SLEEPER, wait(0.2) + program)
            out, last = [], -0.2
            for t in times:
                psp.run_for(int((t - last) * 1e6))
                last = t
                out.append(u32(psp, COLOUR))
            return out

        def near(values, wanted):
            return all(v & 0xFFFFFF == 0 and abs((v >> 24) - w) <= 8 for v, w in zip(values, wanted))

        times = [0.5, 1.0, 1.5, 2.5, 4.0]
        for name, args, wanted in (("bit 0: to a colour, in the second float's seconds, and it stays", (0, 2, 3, TO), [64, 128, 191, 255, 255]),
                                   ("bit 2: gone when that is done", (0, 2, 3, TO | CLEARS), [64, 128, 191, 0, 0]),
                                   ("bit 1: from a colour, in the first float's seconds", (2, 0, 3, FROM | CLEARS), [191, 128, 64, 0, 0]),
                                   ("without bit 2 too", (2, 0, 3, FROM), [191, 128, 64, 0, 0]),
                                   ("with both bits, to it", (1, 2, 3, TO | FROM), [64, 128, 191, 255, 255])):
            got = seen(fade(*args), times)
            claims.check(near(got, wanted), f"{name}: {[v >> 24 for v in got]}")
        got = seen(fade(0, 2, 3, TO, 0x80FF8040), [1.0, 3.0])
        claims.check([v & 0xFFFFFF for v in got] == [0xFF8040] * 2 and abs((got[0] >> 24) - 64) < 8 and got[1] >> 24 == 0x80, f"as much of the colour as its alpha: {[f'{v:08x}' for v in got]}")
        got = seen(fade(0, 1, 3, TO) + wait(1.0) + fade(1, 0, 1, FROM), [1.8, 2.5])
        claims.check(got[0] >> 24 == 255 and abs((got[1] >> 24) - 128) < 12, f"the script goes on when the fade is done, not after the third float: {[v >> 24 for v in got]}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_fade.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:])))
