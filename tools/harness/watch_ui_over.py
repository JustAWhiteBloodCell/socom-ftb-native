#!/usr/bin/env python3
"""What the game says of a mission that is over: the variable ui_mission_over, after it was lost, left and restarted.

    watch_ui_over.py ISO DIR MISSION2_STATE    DIR has the disc's files (tools/re/extract.sh)
"""
import pathlib
import struct
import sys
import zlib

from psp import launch
from watch_gameplay_common import Claims, u32
from watch_gameplay_gates import begin
from watch_gameplay_mission import USER_RAM, memory

OVER, REDEPLOY, NUMBER = (zlib.crc32(name) for name in (b"ui_mission_over", b"MissionRedeploy", b"gv_MissionNum"))


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:

        def addresses():
            """Of the variables: a record is a hash, 24 bits and a tag. Others in RAM have the hash too, but come later."""
            ram, out = memory(psp), []
            for name in (OVER, REDEPLOY, NUMBER):
                at = -1
                while (at := ram.find(struct.pack("<I", name), at + 1)) >= 0 and (at % 4 or ram[at + 7] & 15 not in (9, 10, 11)):
                    pass
                out.append(USER_RAM + at + 4)
            return out

        def after(what):
            mission = begin(psp, directory, state, "POPPY_FIELD_SP")
            places = addresses()
            before = u32(psp, places[0]) & 0xFFFFFF
            what(mission)
            for _ in range(40):
                if not mission.level_there():
                    break
                psp.run_for(250_000)
            there = mission.level_there()
            psp.run_for(1_000_000)
            return before, there, *(u32(psp, place) & 0xFFFFFF for place in places)

        def pause(*buttons):
            def what(_):
                for button in ("start", *buttons, "cross", "left", "cross"):
                    psp.press(button, frames=4, run_us=1_000_000)
            return what

        got = after(lambda mission: mission.kill(0))
        claims.check(got[:2] == (0, False) and got[2:] == (2, 0, 21), f"lost: {got}")
        got = after(pause("down", "down", "down"))
        claims.check(got[:2] == (0, False) and got[2:] == (4, 0, 21), f"left by the pause menu: {got}")
        got = after(pause("down", "down"))
        claims.check(got[:2] == (0, True) and got[2] == 0, f"restarted: {got}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_ui_over.py ISO DIR MISSION2_STATE")
    sys.exit(main(sys.argv[1], *[pathlib.Path(a).resolve() for a in sys.argv[2:]]))
