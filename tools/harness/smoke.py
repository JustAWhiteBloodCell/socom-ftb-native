#!/usr/bin/env python3
"""Prove save and load round-trip on a real disc: marker, full-RAM restore, cross-process, bad file,
and that runs from one state repeat exactly, with and without input."""
import os
import sys

from psp import USER_RAM, WORK, launch
from wsclient import HarnessError


def trace(psp, state):
    """(ticks, RAM hash) after a load, after idle runs, and after a button press."""
    points = []

    def mark():
        points.append((psp.status()["ticks"], psp.ram_hash()))

    psp.load(state)
    mark()
    for us in (16_683, 1_000_000):
        psp.run_for(us)
        mark()
    psp.press("cross")
    mark()
    psp.run_for(2_000_000)
    mark()
    return points


def main(disc):
    states = WORK / "states"
    states.mkdir(exist_ok=True)
    state = states / "smoke.ppst"
    state.unlink(missing_ok=True)
    marker = os.urandom(16)
    with launch(disc) as psp:
        print("version", psp.client.call("version", name="socom-me", version="1"))
        print("booted", psp.client.call("game.status")["game"], "with", psp.graphics)
        psp.run_for(12_000_000)
        # The end of the stack/heap gap is the least likely place for the game to overwrite.
        address = USER_RAM + 0x17FF000
        original = psp.read(address, len(marker))
        assert original != marker, "marker already in memory"
        psp.write(address, marker)
        psp.save(state)
        psp.write(address, b"\0" * len(marker))
        psp.load(state)
        assert psp.read(address, len(marker)) == marker, "load did not restore memory"
        print("same-process load restored memory; state is", state.stat().st_size, "bytes")
        psp.verify()  # raises if PPSSPP reports a mismatch
        print("verify passed")
        bad = states / "bad.ppst"
        bad.write_bytes(b"not a state")
        try:
            psp.load(bad)
        except HarnessError as error:
            print("bad state refused:", error)
        else:
            raise AssertionError("a corrupt state loaded")
        psp.screenshot(WORK / "smoke.png")
    with launch(disc) as psp:
        before = psp.read(address, len(marker))
        assert before != marker, "second process is not fresh"
        psp.load(state)
        assert psp.read(address, len(marker)) == marker, "new process did not restore memory"
        print("cross-process load restored memory; before it:", before.hex())
        traces = [trace(psp, state) for _ in range(3)]
    with launch(disc) as psp:
        traces.append(trace(psp, state))
        # Same time, no press: shows the press really reached the game.
        psp.load(state)
        for us in (16_683, 1_000_000, 500_000, 2_000_000):
            psp.run_for(us)
        idle = psp.status()["ticks"], psp.ram_hash()
    assert len({h for _, h in traces[0]}) == len(traces[0]), "RAM did not change between points"
    assert all(t == traces[0] for t in traces), "runs from one state differ"
    print("4 runs over 2 processes identical at", len(traces[0]), "points")
    assert idle[0] == traces[0][-1][0], "idle run ended on another tick"
    assert idle[1] != traces[0][-1][1], "the button press changed nothing"
    print("button press changed the outcome, as it should")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
