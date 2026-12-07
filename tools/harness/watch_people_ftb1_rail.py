#!/usr/bin/env python3
"""Check docs/re/people.md, "Fireteam Bravo 1: who is not put down yet", in the first disc's CHILE_RAIL.

    watch_people_ftb1_rail.py ISO    needs .harness/states/ftb1-rail.ppst (missions-ftb1.md, "Another mission in PPSSPP")

Each person is looked for in memory by their place's x and z. At the state's start, `repairbay1` and `repairbay3`, not put down yet,
have only their file's height plus 1 there, and `repairbay2` stands on the floor. Then the player is put by `bomb2_1`, 163 and 126
from the two, by writing every copy of the player's place, with nothing fired, and the two are on the floor within 0.1 s: `repairbay1` at
0 among the barrels, as the engine puts them at the start.
"""
import struct
import sys

from psp import ROOT, launch
from watch_gameplay_common import Claims

POSITION = 0x08D55360  # the player's place (gameplay-player.md)
MEMORY = 0x08800000, 0x0A000000
CHUNK = 0x100000
# x, z, and the height in their MSNv record (missions-ftb1.md), as the engine reads them
PEOPLE = {"repairbay1": (2661.56, 2086.93, 2.22), "repairbay3": (2731.56, 1956.93, 1.15), "repairbay2": (2661.56, 2226.93, 0.08)}
FLOOR = {"repairbay1": 0.0, "repairbay3": 1.21, "repairbay2": 0.0}  # what the engine's Ground::stand gives there
BESIDE = (2819.56, 0.2, 2046.93)  # by bomb2_1, who stands at 0
NEAR, ONE = 0.5, 0.02


def memory(psp):
    return b"".join(bytes(psp.read(at, CHUNK)) for at in range(*MEMORY, CHUNK))


def heights(mem, near):
    """For each person, the heights of the triples in memory within `near` of their x and z, and how many of each."""
    floats = struct.unpack(f"<{len(mem) // 4}f", mem)
    out = {name: {} for name in PEOPLE}
    for i in range(len(floats) - 2):
        for name, (x, z, _) in PEOPLE.items():
            if abs(floats[i] - x) < near and abs(floats[i + 2] - z) < near and -10 < floats[i + 1] < 10:
                y = round(floats[i + 1], 2)
                out[name][y] = out[name].get(y, 0) + 1
    return out


def on(found, y):
    return sum(n for at, n in found.items() if abs(at - y) <= 0.05)


def main(disc):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        psp.load(ROOT / ".harness" / "states" / "ftb1-rail.ppst")
        psp.run_for(33_000)
        mem = memory(psp)
        start = heights(mem, ONE)
        print(f"      at the start {start}")
        for name in ("repairbay1", "repairbay3"):
            y = PEOPLE[name][2]
            claims.check(on(start[name], y + 1) >= 8 and sum(start[name].values()) == on(start[name], y + 1),
                         f"{name}, not put down yet, is only at their file's height plus 1, {y + 1:.2f}")
        claims.check(on(start["repairbay2"], FLOOR["repairbay2"]) >= 8 and on(start["repairbay2"], PEOPLE["repairbay2"][2] + 1) >= 1,
                     "repairbay2 stands on the floor, and their file's height plus 1 is kept beside it")

        me = mem[POSITION - MEMORY[0]:POSITION - MEMORY[0] + 12]
        copies = [MEMORY[0] + i for i in range(0, len(mem) - 12, 4) if mem[i:i + 12] == me]
        for at in copies:
            psp.write(at, struct.pack("<3f", *BESIDE))
        psp.run_for(100_000)
        claims.check(struct.unpack("<3f", bytes(psp.read(POSITION, 12)))[0] == struct.unpack("<f", struct.pack("<f", BESIDE[0]))[0],
                     f"the player is put by bomb2_1 ({len(copies)} copies of their place written)")
        woken = heights(memory(psp), NEAR)
        print(f"      0.1 s on {woken}")
        for name in ("repairbay1", "repairbay3"):
            claims.check(on(woken[name], FLOOR[name]) >= 8, f"{name}, put down, stands at {FLOOR[name]:.2f}, the engine's floor there")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
