#!/usr/bin/env python3
"""Check what docs/re/missions-ftb1.md, "Magazines", says: the player's rifle in Fireteam Bravo 1 is a list of magazines, one
count of rounds each, twice as many as its record's (the M4A1's 5, so 10), the loaded one among them; a reload loads a full one
and keeps the one taken out, so the list stays as long. Takes an FTB1 ISO and qa-ftb1-o39-free.ppst (CHILE_VILLAGE in play, the
M4A1 in the hands). The weapon's object is at WEAPON there: the list's begin and end at 4 and 8, a word a magazine, and the
place of the loaded one at 14. Fires three shots with cross, then holds square to reload. Compares numbers only.
"""
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, buttons, stick

WEAPON = 0x09B75310
BEGIN, END, LOADED = 4, 8, 0x14
RECORD, ROUNDS = 5, 30  # the M4A1's magazines and rounds, at 0C of its parameters


def magazines(psp):
    begin, end = struct.unpack("<2I", psp.read(WEAPON + BEGIN, 8))
    count = (end - begin) // 4 if begin <= end and end - begin <= 400 else -1
    rounds = list(struct.unpack(f"<{count}I", psp.read(begin, 4 * count))) if count > 0 else []
    return rounds, struct.unpack("<I", psp.read(WEAPON + LOADED, 4))[0]


def main(disc, state):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.load(state)
        stick(psp)
        psp.run_for(200_000)
        start, loaded = magazines(psp)
        print("start", start, "loaded", loaded)
        claims.check(len(start) == 2 * RECORD and all(0 < n <= ROUNDS for n in start), f"twice the record's magazines, {2 * RECORD}, each of up to {ROUNDS} ({start})")
        claims.check(0 <= loaded < len(start), "the loaded one is one of them")
        before = start[loaded] if 0 <= loaded < len(start) else 0
        for _ in range(3):
            buttons(psp, cross=True)
            psp.run_for(60_000)
            buttons(psp, cross=False)
            psp.run_for(400_000)
        fired, loaded = magazines(psp)
        print("fired", fired, "loaded", loaded)
        claims.check(len(fired) == len(start) and 0 <= loaded < len(fired) and fired[loaded] == before - 3, f"three shots take three from the loaded one ({before} to {fired[loaded] if 0 <= loaded < len(fired) else '?'})")
        partial = before - 3
        buttons(psp, square=True)
        psp.run_for(600_000)
        buttons(psp, square=False)
        psp.run_for(4_000_000)
        after, loaded = magazines(psp)
        print("reloaded", after, "loaded", loaded)
        claims.check(len(after) == len(start), f"a reload keeps as many magazines ({len(after)})")
        claims.check(0 <= loaded < len(after) and after[loaded] == ROUNDS, "and loads a full one")
        claims.check(loaded == len(after) - 2, f"the one before the last, which was loaded ({loaded})")
        claims.check(partial in after and sum(after) == sum(start) - 3, f"keeping the one it took out, with its {partial}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2]))
