#!/usr/bin/env python3
"""Check how the player helps up the teammate (docs/re/gameplay-ai.md). Takes an FTB2 ISO, its extracted files, and the start of
the second mission.
"""
import math
import pathlib
import struct
import sys

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, f32, position, stick, u32
from watch_gameplay_mission import Mission
from watch_gameplay_mission5 import ACTION, SHOWN
from watch_gameplay_sight import HEALTH_AT

TEAMMATE, RAISE, MEND = 1, 0x200, 0x400  # an index, and values of ACTION
TIMES, LASTS = 4, 30


class Helping:
    def __init__(self, psp, directory, state):
        self.psp, self.state = psp, state
        psp.load(state)
        stick(psp)
        psp.run_for(400_000)
        self.mission = Mission(psp, directory, "POPPY_FIELD_SP")
        self.start()

    def start(self):
        self.psp.load(self.state)
        stick(self.psp)
        self.psp.run_for(300_000)

    def health(self):
        return f32(self.psp, self.mission.object_at(TEAMMATE) + HEALTH_AT)

    def strike_down(self):
        self.mission.kill(TEAMMATE)
        self.psp.run_for(1_500_000)

    def offered(self, distance):
        """What is offered that far from them, 0 for nothing, or None if there is no room to stand."""
        mission, psp = self.mission, self.psp
        x, y, z = mission.where(TEAMMATE)
        out = None
        for k in range(8):
            px, pz = x + distance * math.sin(k * math.pi / 4), z + distance * math.cos(k * math.pi / 4)
            if mission.ground(px, pz, y) is None or mission.room(px, pz, y, 6) < 2:
                continue
            mission.go(px, pz, y, 60_000)
            here, there = position(psp), mission.where(TEAMMATE)
            collision.face(psp, math.atan2(there[0] - here[0], there[2] - here[2]))
            psp.run_for(300_000)
            out = u32(psp, ACTION) if u32(psp, SHOWN) == 1 else 0
            if out:
                break
        return out

    def press(self, microseconds):
        self.mission.tap(square=True)
        self.psp.run_for(microseconds)


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        helping = Helping(psp, directory, state)
        raised = []
        for _ in range(TIMES):
            helping.strike_down()
            before, offer = helping.health(), helping.offered(10)
            helping.press(7_500_000)
            raised.append((before, offer, round(helping.health(), 3)))
        claims.check(raised == [(0.0, RAISE, 0.75)] * TIMES, f"down they are offered as {RAISE:x}, and Square has them at 0.75, again and again: {raised}")
        psp.run_for(LASTS * 1_000_000)
        claims.check(helping.mission.level_there(), f"the mission is still there {LASTS} s later")
        helping.start()
        helping.strike_down()
        psp.run_for(LASTS * 1_000_000)
        claims.check(not helping.mission.level_there(), "control, left alone it is not")
        near, far = [], []
        for distance in (6, 14, 20, 26, 30):
            helping.start()
            helping.strike_down()
            (near if distance <= 20 else far).append((distance, helping.offered(distance)))
        claims.check(all(offer == RAISE for _, offer in near) and all(not offer for _, offer in far), f"offered from {near} and not from {far}")
        mended = []
        for health in (0.9, 0.5, 0.2):
            helping.start()
            psp.write(helping.mission.object_at(TEAMMATE) + HEALTH_AT, struct.pack("<f", health))
            offer = helping.offered(10)
            helping.press(4_500_000)
            mended.append((offer, round(helping.health(), 3)))
        claims.check(mended == [(MEND, 1.0)] * 3, f"hurt they are offered as {MEND:x}, and Square has them at 1: {mended}")
        helping.start()
        unhurt = helping.offered(10)
        claims.check(unhurt == 0, f"control, unhurt they are not: {unhurt}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_helping.py ISO DIRECTORY STATE")
    sys.exit(main(sys.argv[1], *(pathlib.Path(a).resolve() for a in sys.argv[2:])))
