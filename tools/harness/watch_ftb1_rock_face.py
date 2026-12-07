#!/usr/bin/env python3
"""Check docs/re/gameplay-collision.md, "Along a wall", in Fireteam Bravo 1: the player held ahead from the free state of the
first mission meets a rock face nearly head on and stops dead there, rather than going along it.

usage: watch_ftb1_rock_face.py FTB1_ISO [STATE]
STATE is a saved state in WORK/states with the player free in CHILE_VILLAGE at (1985, -70.5, 2435) (qa-ftb1-o39-free.ppst).
Compares numbers only.
"""
import math
import pathlib
import struct
import sys

from psp import WORK, launch
from watch_gameplay_common import Claims, stick

POSITION = 0x08D55360  # gameplay-player.md, "Fireteam Bravo 1"
FACE = (2221.9, -35.8, 2487.5)  # where the game's player stops, ahead of a face of ny 0.42 met about 5.5 degrees off head on


def main(disc, state):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.load(state)
        stick(psp, 0, 1.0)
        rows = []
        for _ in range(40):
            psp.run_for(250_000)
            rows.append(struct.unpack("<3f", psp.read(POSITION, 12)))
        stick(psp)
    there = rows[23:]  # from 6 s
    print("  reported: at 6 s", [round(v, 2) for v in there[0]], "at 10 s", [round(v, 2) for v in there[-1]])
    claims.check(math.dist(there[0], FACE) < 0.5, f"at 6 s at the face, {math.dist(there[0], FACE):.2f} from {FACE}")
    gone = max(math.dist(p, there[0]) for p in there)
    claims.check(gone < 0.3, f"held ahead for 4 s more it stays: at most {gone:.2f} from there")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    sys.exit(main(pathlib.Path(sys.argv[1]), WORK / "states" / (sys.argv[2] if len(sys.argv) == 3 else "qa-ftb1-o39-free.ppst")))
