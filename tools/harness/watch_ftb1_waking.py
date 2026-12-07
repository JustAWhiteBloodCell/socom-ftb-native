#!/usr/bin/env python3
"""Check what docs/re/gameplay-ai.md, "Who is awake" (Fireteam Bravo 1), says: people wake by hearing a shot, as far as the
ammunition's record says it is heard, and not by the player coming near.

usage: watch_ftb1_waking.py FTB1_ISO [STATE]
STATE is qa-ftb1-m1.ppst in WORK/states: CHILE_VILLAGE at its first hint, the rifle in the hands. Cross is pressed four times,
2 s apart, which closes the hints and fires nothing; then the player stands, is put 150 from a group east of the village by
writing every copy of its place, and stands again; then cross is pressed until somebody is awake, and who is awake is
compared with how far each is. The same is done with the radius of the rifle's ammunition written down to 300. Who is awake
is word 3C of the record an enemy object points at from 18FC (missions-ftb1.md). Compares numbers only.
"""
import math
import struct
import sys

from psp import WORK, launch
from watch_gameplay_common import Claims
import watch_combat_ftb1 as combat

ENEMIES, STRIDE, AWAKE, PLACE = 32, 0x5C90, 0x3C, 0x960  # the place is so far before an enemy's points left
RECORD, NAME, HEARD = 0x18FC, 8, 0x2C
AMMUNITION = b"5.56x45mm ammo\0"  # the rifle's, in the WEAP entry of GLOBAL.ZDB
GROUP = (13, 14, 27, 29)  # a group 725 to 760 from the player at the state's start
MEMORY, CHUNK = (0x08800000, 0x0A000000), 0x100000
EDGE = 15  # how near the radius one has to be to be either way


def u32(psp, at):
    return struct.unpack("<I", psp.read(at, 4))[0]


def people(psp):
    """Each enemy's place and whether it is awake."""
    out = []
    for k in range(ENEMIES):
        at = combat.ENEMY + k * STRIDE
        out.append((struct.unpack("<3f", psp.read(at - PLACE, 12)), u32(psp, u32(psp, at + RECORD) + AWAKE) != 0))
    return out


def find(psp, needle):
    found = []
    for base in range(*MEMORY, CHUNK):
        chunk = psp.read(base, CHUNK)
        at = chunk.find(needle)
        while at >= 0:
            found.append(base + at)
            at = chunk.find(needle, at + 4)
    return found


def press(psp, seconds=2.0):
    psp.client.send("input.buttons.press", button="cross", duration=4)
    psp.status()
    psp.run_for(int(seconds * 1e6))


def run(psp, state, radius=None):
    """Who is awake after the hints, after being put near the group, and after the first shot there, with how far each is."""
    psp.load(state)
    if radius is not None:
        record = find(psp, AMMUNITION)
        assert len(record) == 1, "the rifle's ammunition is not in memory once"
        psp.write(record[0] - NAME + HEARD, struct.pack("<H", radius))
    for _ in range(4):
        press(psp)
    psp.run_for(8_000_000)
    after_hints = sum(awake for _, awake in people(psp))
    player = struct.unpack("<3f", psp.read(combat.POSITION, 12))
    copies = find(psp, struct.pack("<3f", *player))
    group = [people(psp)[k][0] for k in GROUP]
    there = (sum(p[0] for p in group) / len(group) + 150, sum(p[1] for p in group) / len(group), sum(p[2] for p in group) / len(group))
    for at in copies:
        psp.write(at, struct.pack("<3f", *there))
    psp.run_for(3_000_000)
    near = sum(awake for _, awake in people(psp))
    player = struct.unpack("<3f", psp.read(combat.POSITION, 12))
    moved = math.dist(player, there) < 5
    for _ in range(4):
        press(psp, 0.5)
        if any(awake for _, awake in people(psp)):
            break
        psp.run_for(1_500_000)
    return after_hints, near, moved, [(math.dist(place, player), awake) for place, awake in people(psp)]


def edge(rows, radius):
    """Whether all within the radius are awake, three at least, and none beyond, but near it; and the furthest awake and nearest asleep."""
    woke = [d for d, awake in rows if awake]
    slept = [d for d, awake in rows if not awake]
    far, near = max(woke, default=0), min(slept, default=math.inf)
    return far < radius + EDGE and near > radius - EDGE and far < near and len(woke) >= 3, far, near


def main(disc, state):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        after_hints, near, moved, rows = run(psp, state)
        claims.check(after_hints == 0, f"nobody wakes when play goes on after the hints, standing 8 s and not firing ({after_hints} awake)")
        claims.check(moved, "the player is where it was put")
        claims.check(near == 0, f"nor 150 from a group, 3 s, not firing ({near} awake)")
        ok, far, close = edge(rows, 700)
        claims.check(ok, f"the first shot wakes all within 700 and none beyond (furthest awake {far:.0f}, nearest asleep {close:.0f})")
        _, _, _, rows = run(psp, state, 300)
        ok, far, close = edge(rows, 300)
        claims.check(ok, f"with the ammunition's 2C written 300, all within 300 and none beyond (furthest awake {far:.0f}, nearest asleep {close:.0f})")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2] if len(sys.argv) == 3 else str(WORK / "states" / "qa-ftb1-m1.ppst")))
