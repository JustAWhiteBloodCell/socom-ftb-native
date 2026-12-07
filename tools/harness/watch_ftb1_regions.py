#!/usr/bin/env python3
"""Check what docs/re/missions-ftb1.md, "Regions", says: Fireteam Bravo 1 keeps a map's regions at 40 of its record (FTB2 at 50), and
its scripts ask them. CHILE_VILLAGE's first objective, POBJ1 ("Infiltrate Village"), is set by the mission's script once the player is
in the region o_village, which the record at 40 puts at x 2540 to 3270, z 1680 to 3000. Takes an FTB1 ISO and qa-ftb1-o39-free.ppst
(CHILE_VILLAGE in play, the player west of the village). POBJ1 is read by its hash; the player is left 5 s where they are, then
put 12 from an enemy inside the region, on their height, by writing every copy of their place. Compares numbers only.
"""
import struct
import sys
import zlib

from psp import launch
from watch_gameplay_common import Claims, stick
import watch_combat_ftb1 as combat
import watch_ftb1_teams as teams
import watch_ftb1_waking as waking

OBJECTIVE = {zlib.crc32(b"POBJ1"): "POBJ1"}
LOW, HIGH = (2540, 1680), (3270, 3000)  # x and z of o_village, from the map's corner and its cells of 10


def inside(place):
    return LOW[0] <= place[0] <= HIGH[0] and LOW[1] <= place[2] <= HIGH[1]


def main(disc, state):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.load(state)
        stick(psp)
        psp.run_for(200_000)
        at = teams.places(psp, OBJECTIVE)
        claims.check("POBJ1" in at, "POBJ1 is a variable of the mission")
        if "POBJ1" not in at:
            return claims.done()
        player = struct.unpack("<3f", psp.read(combat.POSITION, 12))
        claims.check(not inside(player), f"the player begins outside o_village ({player[0]:.0f}, {player[2]:.0f})")
        psp.run_for(5_000_000)
        claims.check(teams.values(psp, at)["POBJ1"] == 0, "and POBJ1 is 0 there after 5 s")
        enemies = sorted((p for p, _ in waking.people(psp) if inside(p)), key=lambda p: abs(p[0] - LOW[0]) + abs(p[2] - player[2]))
        claims.check(bool(enemies), "somebody stands inside the region to stand beside")
        if not enemies:
            return claims.done()
        there = (enemies[0][0] + 12, enemies[0][1], enemies[0][2])
        for copy in waking.find(psp, struct.pack("<3f", *player)):
            psp.write(copy, struct.pack("<3f", *there))
        seconds = None
        for half in range(1, 11):
            psp.run_for(500_000)
            if seconds is None and teams.values(psp, at)["POBJ1"] == 1:
                seconds = half / 2
        moved = struct.unpack("<3f", psp.read(combat.POSITION, 12))
        claims.check(inside(moved), f"the player is inside o_village ({moved[0]:.0f}, {moved[2]:.0f})")
        claims.check(seconds is not None and seconds <= 3, f"and POBJ1 is 1 within 3 s ({seconds} s)")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2]))
