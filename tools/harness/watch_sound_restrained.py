#!/usr/bin/env python3
"""Check what someone says who is restrained (docs/re/sound-list.md): every voice request is caught where the program asks for one
(089F173C: who in a0, as the word at D0 of their object, the number in a1) while the player restrains villagers of the second
mission, its enemies dead.

Takes an FTB2 ISO, its extracted files, and the start of the second mission.
"""
import math
import pathlib
import sys
import time

from psp import launch
from watch_gameplay_common import Claims, stick, u32
from watch_gameplay_mission import Mission
from watch_gameplay_mission2 import hostages

FOLDER, VOICE, MIND, CHARACTERS = "POPPY_FIELD_SP", 0x089F173C, 0xD0, 0x08D58910
RESTRAINED, LYING, TRIES = 63, 3, 3


class Heard:
    """Runs the emulator on with the voice entry watched; the harness's own stops lift it."""

    def __init__(self, psp):
        self.psp, self.out, self.run_for, self.run_to = psp, [], psp.run_for, psp.run_to
        psp.run_for, psp.run_to = self.on, self.to
        psp.client.call("cpu.breakpoint.add", address=VOICE, enabled=True, log=False)

    def on(self, microseconds, timeout=120):
        psp = self.psp
        end = psp.status()["us"] + microseconds
        while True:
            psp.client.call("cpu.runUntilTime", us=end)
            while not psp.status()["stepping"]:
                time.sleep(0.0005)
            now = psp.status()
            if now["pc"] != VOICE or now["us"] >= end:
                return now
            self.out.append((now["us"], psp.register("a1"), psp.register("a0")))
            psp.client.call("cpu.breakpoint.remove", address=VOICE)
            self.run_for(50)
            psp.client.call("cpu.breakpoint.add", address=VOICE, enabled=True, log=False)

    def to(self, address, timeout=60):
        self.psp.client.call("cpu.breakpoint.remove", address=VOICE)
        try:
            return self.run_to(address, timeout)
        finally:
            self.psp.client.call("cpu.breakpoint.add", address=VOICE, enabled=True, log=False)


def main(disc, directory, state):
    claims = Claims()
    presses = []
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(500_000)
        mission = Mission(psp, directory, FOLDER)
        for index in range(2, max(mission.indices.values()) + 1):
            if u32(psp, mission.object_at(index) + 0xD8) >> 28 == 4:
                mission.kill(index)
                psp.run_for(20_000)
        objects = u32(psp, CHARACTERS)
        minds = {u32(psp, u32(psp, objects + 4 * i) + MIND): i for i in range((u32(psp, CHARACTERS + 4) - objects) // 4)}
        heard = Heard(psp)
        villagers = hostages(mission)
        for man in villagers[:4]:
            for _ in range(TRIES):
                x, y, z = mission.where(man)
                for k in range(16):
                    px, pz = x + 12 * math.sin(k * math.pi / 8), z + 12 * math.cos(k * math.pi / 8)
                    if mission.room(px, pz, y, 10) > 0:
                        break
                mission.go(px, pz, y, 300_000)
                mission.heal()
                mission.face(x, z)
                heard.out.clear()
                lying = {i for i in villagers if mission.stance(i) == LYING}
                begun = psp.status()["us"]
                mission.tap(square=True)
                psp.run_for(4_000_000)
                said = [(round((t - begun) / 1e6, 2), n, minds.get(a0)) for t, n, a0 in heard.out]
                # The press may take another who is nearer.
                taken = sorted(i for i in villagers if mission.stance(i) == LYING and i not in lying)
                presses.append((taken[0] if len(taken) == 1 else None, bool(taken), said))
                if man in taken:
                    break
    for man, lies, said in presses:
        print(f"      {man if lies else 'nobody'} restrained, heard {said}")
    taken = [(man, said) for man, lies, said in presses if lies]
    claims.check(len(taken) >= 3 and all(man is not None for man, _ in taken), f"control: {len(taken)} presses restrain one each")
    claims.check(all([(n, w) for _, n, w in said] == [(RESTRAINED, man)] for man, said in taken), "each who is restrained says 63, and nobody says anything else")
    claims.check(all(said[0][0] < 0.7 for _, said in taken), "within 0.7 s of the press")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_sound_restrained.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
