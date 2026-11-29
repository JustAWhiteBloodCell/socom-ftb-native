#!/usr/bin/env python3
"""Make the mission state the gameplay findings start from, and test whether runs from it repeat. Takes an FTB2 ISO.

    watch_gameplay_state.py ISO make [FOLDER]   boot, walk the menus with no saved game, save .harness/states/mission.ppst
                                                FOLDER, if given, gets a screenshot after each step
    watch_gameplay_state.py ISO stances         make mission-stand.ppst and mission-prone.ppst from it
    watch_gameplay_state.py ISO repeat          run from it with input, in two processes, and compare all of RAM

Making it is not exact (a boot is not repeatable, O7), so the waits are generous. An existing saved game is put aside
while the menus are walked, and put back.
"""
import pathlib
import shutil
import sys

from psp import WORK, launch

STATE = WORK / "states" / "mission.ppst"
SAVED = WORK / "memstick" / "PSP" / "SAVEDATA" / "UCUS98645"
# A number is seconds to wait, a name a button. In order: no save data, no retry; title; a profile name; the first
# mission, default difficulty; deploy; no help tips.
STEPS = (16, "cross", "right", "cross", 8, "cross",
         "cross", "cross", "cross", "triangle", 5, "cross", 3,
         "cross", 8, "cross", 8, "cross", 6, "cross", 3,
         "cross", "cross", 4, "cross", 6, "right", "right", "right", "cross", 35,
         "right", "cross", 3, "cross", 4)


def make(disc, shots=None):
    aside = SAVED.with_suffix(".aside")
    if aside.exists():
        raise SystemExit(f"{aside} is left from an earlier run, put it back first")
    if SAVED.exists():
        SAVED.rename(aside)
    try:
        STATE.parent.mkdir(exist_ok=True)
        with launch(disc, stopped=True) as psp:
            for i, step in enumerate(STEPS):
                if isinstance(step, str):
                    psp.press(step, 6, 1_500_000)
                else:
                    psp.run_for(step * 1_000_000, timeout=600)
                if shots:
                    psp.screenshot(shots / f"step-{i}.png")
            psp.save(STATE)
            # The state is only useful if the player can move in it.
            from watch_gameplay_common import position, stick
            before = position(psp)
            stick(psp, 0, 1)
            psp.run_for(2_000_000)
            moved = max(abs(a - b) for a, b in zip(before, position(psp)))
    finally:
        if aside.exists():
            shutil.rmtree(SAVED, ignore_errors=True)
            aside.rename(SAVED)
    print(f"saved {STATE}; the player walks {moved:.1f} units along one axis in 2 s")
    return 0 if 50 < moved < 130 else 1


def stances(disc):
    from watch_gameplay_common import PRONE, STAND, STANCE, u32
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(STATE)
        found = [u32(psp, STANCE)]
        for where in (PRONE, STAND):
            psp.press("triangle", 4, 2_000_000)
            psp.save(where)
            found.append(u32(psp, STANCE))
        psp.press("triangle", 4, 2_000_000)
        found.append(u32(psp, STANCE))
    print("stance at the start and after each press of triangle:", found)
    return 0 if found == [2, 3, 1, 2] else 1


INPUTS = ((0, 1, 3), (0.5, 0.5, 3), (1, 0, 2), (0, 0, 1), (0, -1, 3), (0, 0.3, 4), (0, 0, 14))


def trace(psp, inputs):
    from watch_gameplay_common import position
    points = []
    psp.load(STATE)
    for x, y, seconds in inputs:
        psp.client.call("input.analog.send", stick="left", x=x, y=y)
        for _ in range(seconds * 2):
            psp.run_for(500_000)
            points.append((psp.status()["ticks"], psp.ram_hash(), position(psp)))
    return points


def repeat(disc):
    runs = []
    for _ in range(2):
        with launch(disc, stopped=True) as psp:
            psp.run_for(1_000_000)
            runs += [trace(psp, INPUTS) for _ in range(3)]
            control = trace(psp, ((0, 0.9, 3),) + INPUTS[1:3])
    same = [next((i for i, (a, b) in enumerate(zip(run, runs[0])) if a != b), len(run)) for run in runs[1:]]
    total = len(runs[0])
    print(f"run 1 against 5 others, seconds of exact repeat (of {total / 2:.0f}):", [s / 2 for s in same])
    apart = [max(max(abs(a - b) for a, b in zip(p[2], q[2])) for p, q in zip(run, runs[0])) for run in runs[1:]]
    print("largest difference of the player's position over the run, in units:", [round(x, 3) for x in apart])
    differs = next((i for i, (a, b) in enumerate(zip(control, runs[0])) if a != b), None)
    print("control, another stick value: first differs at", f"{differs / 2 + 0.5:.1f} s" if differs is not None else "never")
    return 0 if differs is not None and differs == 0 else 1


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4) or sys.argv[2] not in ("make", "stances", "repeat"):
        sys.exit("usage: watch_gameplay_state.py ISO make [FOLDER] | stances | repeat")
    iso = pathlib.Path(sys.argv[1])
    if sys.argv[2] == "make":
        sys.exit(make(iso, pathlib.Path(sys.argv[3]) if len(sys.argv) == 4 else None))
    sys.exit(stances(iso) if sys.argv[2] == "stances" else repeat(iso))
