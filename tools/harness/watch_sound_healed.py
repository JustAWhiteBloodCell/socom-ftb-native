#!/usr/bin/env python3
"""Check what someone who is healed says (docs/re/sound-list.md): every voice request is caught where the program asks for one
(089F173C: who in a0, as the word at D0 of their object, the number in a1) while the player heals two wounded hostages.

Takes an FTB2 ISO, its extracted files, and the start of the eighth mission.
"""
import math
import pathlib
import struct
import sys
import time
import zlib

from psp import launch
from watch_gameplay_common import Claims, stick, u32
from watch_gameplay_mission5 import unhurt
from watch_gameplay_mission8 import FOLDER, Play

VOICE, MIND, CHARACTERS = 0x089F173C, 0xD0, 0x08D58910
HURT, HEALED = 44, 75
WHO = ("gr_Host_A01_Dyn_0", "gr_Host_C01_Dyn_0")


def heard_for(psp, microseconds, out):
    end = psp.status()["us"] + microseconds
    while True:
        psp.client.call("cpu.runUntilTime", us=end)
        while not psp.status()["stepping"]:
            time.sleep(0.0005)
        now = psp.status()
        if now["pc"] != VOICE or now["us"] >= end:
            return
        out.append((now["us"], psp.register("a1"), psp.register("a0")))
        psp.client.call("cpu.breakpoint.remove", address=VOICE)
        psp.run_for(50)
        psp.client.call("cpu.breakpoint.add", address=VOICE, enabled=True, log=False)


def main(disc, directory, state):
    claims = Claims()
    runs = []
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(1_000_000)
        play = Play(psp, directory, FOLDER)
        mission = play.mission
        for index in range(15, max(mission.indices.values()) + 1):
            mission.kill(index)
            psp.run_for(30_000)
        start = state.with_name("sound-healed.ppst")
        psp.save(start)
        for name in WHO:
            psp.load(start)
            psp.run_for(300_000)
            index = play.index(name)
            x, y, z = mission.where(index)
            for k in range(8):
                px, pz = x + 10 * math.sin(k * math.pi / 4), z + 10 * math.cos(k * math.pi / 4)
                if mission.room(px, pz, y, 4) >= 3:
                    break
            mission.go(px, pz, y, 200_000)
            unhurt(mission)
            mission.face(x, z)
            psp.run_for(400_000)
            begin, objects = psp.status()["us"], u32(psp, CHARACTERS)
            minds = {u32(psp, u32(psp, objects + 4 * i) + MIND): i for i in range((u32(psp, CHARACTERS + 4) - objects) // 4)}
            heard = []
            psp.client.call("cpu.breakpoint.add", address=VOICE, enabled=True, log=False)
            mission.tap(square=True)
            heard_for(psp, 3_000_000, heard)
            psp.client.call("cpu.breakpoint.remove", address=VOICE)
            runs.append((name, index, play.health(index), [(round((t - begin) / 1e6, 2), n, minds.get(a0)) for t, n, a0 in heard]))
        start.unlink()
    for name, index, health, heard in runs:
        print(f"      {name} ({index}): health {health}, heard {heard}")
    claims.check(all(h == 0.75 for _, _, h, _ in runs), "control: each was healed")
    claims.check(all(sorted(n for _, n, _ in heard) == [HURT, HEALED] and all(w == i for _, _, w in heard) for _, i, _, heard in runs), "who is healed asks for 44 and 75, and nobody else says anything")
    claims.check(all(all(t < 0.5 for t, _, _ in heard) for *_, heard in runs), "both at once, as Square is let go")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_sound_healed.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
