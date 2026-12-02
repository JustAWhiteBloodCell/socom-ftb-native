#!/usr/bin/env python3
"""Check when a mission's music is that of a fight (docs/re/sound-list.md). Takes an FTB2 ISO and a state of the second mission's start.

The player is put 20 from the nearest enemy, kept alive, and taken back after 5 s. Each step the game counts those who fight the
player's side (A) and others near who have noticed (B), as it hands them on; with them the danger and the music's mode are read.
"""
import math
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, stick, u32

sys.dont_write_bytecode = True

DANGER, MODE, COUNTED = 0x08CC3648, 0x08CC3644, 0x089203B4  # the danger, the music's mode, where the counts are handed on
CHARACTERS, SIDE, PLACE, HEALTH, ENEMY, FIGHT = 0x08D58910, 0xD8, 0x18, 0xA48, 0x40000000, 3


def main(disc, state):
    claims, seen = Claims(), []
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(100_000)
        begin, end = u32(psp, CHARACTERS), u32(psp, CHARACTERS + 4)
        people = struct.unpack(f"<{(end - begin) // 4}I", psp.read(begin, end - begin))
        player = people[0]
        home = struct.unpack("<3f", psp.read(player + PLACE, 12))

        def place(c):
            return struct.unpack("<3f", psp.read(c + PLACE, 12))

        enemy = min((c for c in people[1:] if u32(psp, c + SIDE) & ENEMY), key=lambda c: math.dist(place(c), home))
        there = place(enemy)
        psp.write(player + PLACE, struct.pack("<3f", there[0] + 20, there[1] + 1, there[2]))
        start, moved = psp.status()["us"], False
        while (now := (psp.status()["us"] - start) / 1e6) < 45:
            psp.run_to(COUNTED, timeout=30)
            seen.append((now, psp.register("a0"), psp.register("a1"), u32(psp, DANGER), u32(psp, MODE)))
            psp.write(player + HEALTH, struct.pack("<f", 1.0))
            if now > 5 and not moved:
                moved = True
                for _ in range(3):
                    psp.write(player + PLACE, struct.pack("<3f", *home))
                    psp.run_for(30_000)
            psp.run_for(50_000)
    first = next((s for s in seen if 4 * s[1] + s[2] >= 9), None)
    on = next((s for s in seen if s[3] == 1), None)
    claims.check(first is not None and on is not None and on[0] - first[0] <= 0.1 and on[4] == FIGHT,
                 f"the fight begins when 4 A + B is 9 or more, and its music with it: {first} {on}")
    claims.check(all(s[3] == 1 for s in seen if s[1] > 0 and on and s[0] >= on[0]), "it goes on while anyone fights the player's side")
    last = max((s[0] for s in seen if s[1] > 0 or 4 * s[1] + s[2] >= 9), default=None)
    off = next((s[0] for s in seen if last is not None and s[0] > last and s[3] == 0), None)
    claims.check(off is not None and 9.8 <= off - last <= 10.3, f"and ends 10 s after: {last} {off}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_sound_fight.py ISO STATE")
    sys.exit(main(sys.argv[1], sys.argv[2]))
