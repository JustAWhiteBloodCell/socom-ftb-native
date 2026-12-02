#!/usr/bin/env python3
"""Check what the teammate says when sent somewhere (docs/re/sound-list.md): every voice request is caught where the program
asks for one (089F173C, its number in a1), while the teammate is sent to the crosshairs, three times, turned three ways.

Takes an FTB2 ISO, its extracted files, and the start of the fifth mission (AIRPORT_SP).
"""
import math
import pathlib
import sys
import time

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, buttons, stick
from watch_gameplay_mission import Mission

FOLDER, VOICE = "AIRPORT_SP", 0x089F173C
MOVE, ARRIVED, NEAR = 12, 71, 2.0
LOOK = 250_000


def heard_for(psp, microseconds, out):
    """Runs on, keeping the number of each request and when."""
    end = psp.status()["us"] + microseconds
    while True:
        psp.client.call("cpu.runUntilTime", us=end)
        while not psp.status()["stepping"]:
            time.sleep(0.0005)
        now = psp.status()
        if now["pc"] != VOICE or now["us"] >= end:
            return
        out.append((now["us"], psp.register("a1")))
        psp.client.call("cpu.breakpoint.remove", address=VOICE)
        psp.run_for(50)
        psp.client.call("cpu.breakpoint.add", address=VOICE, enabled=True, log=False)


def tap(psp, heard, **button):
    buttons(psp, **button)
    heard_for(psp, 120_000, heard)
    buttons(psp, **{k: False for k in button})
    heard_for(psp, 350_000, heard)


def main(disc, directory, state):
    claims = Claims()
    runs = []
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        mission = Mission(psp, directory, FOLDER)
        here = mission.where(0)
        for index in range(7, max(mission.indices.values()) + 1):
            if math.dist(mission.where(index), here) < 1300:
                mission.kill(index)
                psp.run_for(20_000)
        start = state.with_name("sound-arrived.ppst")
        psp.save(start)
        psp.client.call("cpu.breakpoint.add", address=VOICE, enabled=True, log=False)
        for turn in (0.0, 2.0, 4.0):
            psp.load(start)
            stick(psp)
            heard = []
            heard_for(psp, 200_000, [])
            collision.face(psp, turn)
            heard_for(psp, 300_000, [])
            begun = psp.status()["us"]
            for button in ("circle", "up", "cross"):
                tap(psp, heard, **{button: True})
            places = []
            for _ in range(60):
                heard_for(psp, LOOK, heard)
                places.append((psp.status()["us"], mission.where(1)))
            end = places[-1][1]
            there = next(t for t, at in places if math.dist(at, end) < NEAR)
            runs.append(([(round((t - begun) / 1e6, 2), n) for t, n in heard], round((there - begun) / 1e6, 2), math.dist(end, here)))
        psp.client.call("cpu.breakpoint.remove", address=VOICE)
        start.unlink()
    for said, there, away in runs:
        print(f"      heard {said}; there at {there} s, {away:.0f} from the start")
    claims.check(all([n for _, n in said] == [MOVE, ARRIVED] for said, _, _ in runs), "sent to the crosshairs, the teammate says 12 and then 71, and nothing else")
    claims.check(all(abs(next(t for t, n in said if n == ARRIVED) - there) < 0.8 for said, there, _ in runs), "71 when it is there, within 0.8 s")
    claims.check(all(away > 30 for _, _, away in runs), "control: each time it went somewhere")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_sound_arrived.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
