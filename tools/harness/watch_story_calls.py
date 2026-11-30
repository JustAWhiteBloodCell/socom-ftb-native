#!/usr/bin/env python3
"""Check what a call of a script that runs already does (docs/re/story.md). Takes an FTB2 ISO, its extracted files, and the states
that watch_gameplay_state.py makes. The bench is that of watch_gameplay_calls.py: the called script waits 0.3 s, three times.
"""
import pathlib
import sys

from psp import launch
from watch_gameplay_calls import STEP, WAITS, Bench, wait
from watch_gameplay_common import STAND, Claims, start
from watch_gameplay_operands import WAIT
from watch_gameplay_script import when

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_script import entries  # noqa: E402

LATER = 400_000


def seen(bench, body, number, skip, window):
    """When, after skipping a time, the called script is at its command of that number."""
    bench.load(body)
    bench.psp.run_for(skip)
    return when(bench.psp, bench.rows[WAIT][3], bench.firsts[0] + number * STEP, window)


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
        once = bench.call()
        for flags, name in ((0, "0"), (WAITS, "200")):
            twice = once + wait(LATER / 1e6) + bench.call(flags)
            # Its first wait is over by then.
            again = seen(bench, twice, 0, LATER - 30_000, 500_000)
            control = seen(bench, twice, 0, 60_000, 200_000)
            claims.check(control is not None and again is None, f"flag {name}: a second call after 0.4 s does not start it anew, nor another run of it ({again}); control, the first does")
            alone, called = (seen(bench, body, 2, 0, 1_600_000) for body in (once, twice))
            claims.check(alone is not None and called is not None and abs(alone - called) < 60_000, f"flag {name}: it goes on as if it had not been called ({alone} and {called} us)")
        bench.load(once + wait(LATER / 1e6) + bench.call(WAITS) + wait(0.1))
        after = bench.at + sum(len(x) for x in (once, wait(0.1), bench.call(WAITS)))
        gate = len(bench_gate())
        goes = when(psp, bench.rows[WAIT][3], after + gate, 1_500_000)
        print(f"  reported: with flag 200 the second caller goes on after {goes} us, while the script runs for longer" if goes is not None else
              "  reported: with flag 200 the second caller waits too, for 1.5 s at least, while the script runs")
        stopped = seen(bench, once + wait(0.1) + bench.on(0x33) + once, 0, 130_000, 250_000)
        claims.check(stopped is not None, "control, stopped and called again it starts anew")
    return claims.done()


def bench_gate():
    from watch_gameplay_calls import GATE
    return GATE


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_story_calls.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
