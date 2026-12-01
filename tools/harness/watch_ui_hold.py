#!/usr/bin/env python3
"""Check how a button that is held repeats in the menus (docs/re/ui-menus.md). Takes an FTB2 ISO. Needs the states of watch_ui_menus.py.

Each move in a menu plays a sound, so the voices that the sound library is given are counted.
"""
import pathlib
import sys

from psp import launch
from watch_ui_common import STATES, Claims

sys.dont_write_bytecode = True

BUTTONS = ("down", "up", "left", "right", "cross", "circle", "start", "select")
AFTER, EVERY = (0.38, 0.47), (0.125, 0.142)


def moves(psp, state, button, seconds):
    """When voices were begun after a button was pressed, in seconds."""
    psp.load(STATES / f"{state}.ppst")
    psp.client.call("input.buttons.send", buttons=dict.fromkeys(BUTTONS, False))
    psp.run_for(1_000_000)
    voice = next(f["address"] for f in psp.client.call("hle.func.list")["functions"] if f["name"] == "zz___sceSasSetVoice")
    psp.client.call("cpu.breakpoint.add", address=voice, enabled=True, log=False)
    psp.client.call("input.buttons.send", buttons={button: True})
    begin, out = psp.status()["us"], []
    while (left := begin + seconds * 1_000_000 - psp.status()["us"]) > 0:
        psp.client.call("cpu.runUntilTime", relativeUs=int(left) + 1)
        while not psp.status()["stepping"]:
            pass
        now = psp.status()
        if now["pc"] == voice:
            out.append((now["us"] - begin) / 1e6)
    psp.client.call("cpu.breakpoint.remove", address=voice)
    psp.client.call("input.buttons.send", buttons={button: False})
    return [t for i, t in enumerate(out) if i == 0 or t - out[i - 1] > 0.03]


def main(disc):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        for state, button in (("ui-lobby", "down"), ("ui-campaign", "right"), ("ui-team", "down"), ("ui-team", "right")):
            times = moves(psp, state, button, 3)
            gaps = [b - a for a, b in zip(times, times[1:])]
            every = (times[-1] - times[1]) / (len(times) - 2) if len(times) > 5 else 0
            claims.check(len(gaps) > 5 and AFTER[0] < gaps[0] < AFTER[1] and EVERY[0] < every < EVERY[1],
                         f"{state}: {button} held moves again after {gaps[0] if gaps else 0:.3f} s and then every {every:.4f} s, {len(times)} times in 3 s")
        times = moves(psp, "ui-lobby", "up", 0.3)
        claims.check(len(times) == 1, f"control, not within 0.3 s: {len(times)}")
        for state, button in (("ui-lobby", "right"), ("ui-campaign", "down")):
            times = moves(psp, state, button, 2)
            claims.check(not times, f"control, {state}: {button} moves nothing, {len(times)} sounds")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: watch_ui_hold.py ISO")
    sys.exit(main(pathlib.Path(sys.argv[1])))
