#!/usr/bin/env python3
"""usage: watch_overrides_iso.py ISO [BUILD]

R4 of docs/design/mission-dsl.md: the real game plays a mission compiled by our tools, in PPSSPP, from a copy of the ISO
that overrides_iso.py makes. The first mission's insertion script is decompiled, compiled as it is and with the player's
start moved 20 to the side (as tools/check_mission_play.py does in the engine), and each is written into a copy of the
ISO. The game is then started on the disc and on each copy from .harness/states/ui-campaign.ppst (watch_ui_menus.py ISO
make), led through the menus to the first mission, and the player's place read where it begins. The unchanged copy must
begin them where the disc does, the moved one 20 to the side. BUILD is the directory of the programs, build/release
without it. The copies are made below .harness and removed at the end; the walk through the menus saves the game, as
every walk from that state does.
"""
import os
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

from psp import WORK, launch
from watch_gameplay_common import u32

sys.dont_write_bytecode = True
CHARACTERS, PLACE = 0x08D58910, 0x18  # the list of characters, of which the player is the first; their place
STATE = WORK / "states" / "ui-campaign.ppst"
FOLDER, MOVED = "MOUNTAIN_SP", 20.0
# From the campaign's map to the first mission: select it, the default difficulty, the saved game's message, the lobby's
# tabs to DEPLOY, then no help tips. A number is seconds.
STEPS = ("cross", 3, "cross", "cross", 6, "cross", 4, "right", 2, "right", 2, "right", 2, "cross", 20, "right", "cross", 4)
TOOLS = pathlib.Path(__file__).resolve().parent


def run(words, env):
    done = subprocess.run([str(w) for w in words], env=env, capture_output=True, text=True, timeout=900)
    if done.returncode != 0:
        sys.exit(f"{' '.join(map(str, words))}: ended with {done.returncode}\n{done.stdout}{done.stderr}")
    return done.stdout


def start(disc):
    """Where the game begins the player in the first mission, from the campaign's map."""
    with launch(disc, stopped=True, graphics="software") as psp:
        psp.run_for(1_000_000)
        psp.load(STATE)
        for step in STEPS:
            if isinstance(step, str):
                psp.press(step, 6, 1_500_000)
            else:
                psp.run_for(step * 1_000_000, timeout=600)
        last = None
        for _ in range(30):
            psp.run_for(2_000_000, timeout=600)
            player = u32(psp, u32(psp, CHARACTERS))
            here = struct.unpack("<3f", psp.read(player + PLACE, 12))
            if last == here and 0.5 < abs(here[0]) < 1e5:
                return here
            last = here
    sys.exit(f"{disc}: the player did not stand still in the first mission")


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    image = pathlib.Path(sys.argv[1]).resolve()
    build = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "build/release").resolve()
    if not STATE.exists():
        sys.exit(f"{STATE} is missing: watch_ui_menus.py ISO make")
    with tempfile.TemporaryDirectory(dir=WORK) as temporary:
        at = pathlib.Path(temporary)
        env = {**os.environ, "XDG_CACHE_HOME": str(at / "cache"), "XDG_DATA_HOME": str(at / "data")}
        run([build / "socom_mission", "decompile", image, FOLDER, "--into", at / "same"], env)
        sources = [p for p in sorted((at / "same").glob("*_INS-*.ZANM.mission")) if "place player at (" in p.read_text()]
        if not sources:
            sys.exit(f"no insertion script of {FOLDER} places the player")
        source = sources[0]
        text = source.read_text()
        found = re.search(r"place player at \((-?[0-9.]+), ", text)
        moved = repr(struct.unpack("<f", struct.pack("<f", float(found.group(1)) + MOVED))[0])
        (at / "moved").mkdir()
        (at / "moved" / source.name).write_text(text[:found.start(1)] + moved + text[found.end(1):])
        copies = {}
        for name in ("same", "moved"):
            run([build / "socom_mission", "compile", image, at / name / source.name, "--overrides", at / f"overrides-{name}"], env)
            copies[name] = at / f"{name}.iso"
            print(run([sys.executable, TOOLS / "overrides_iso.py", image, copies[name], "--build", build, "--overrides", at / f"overrides-{name}"], env), end="")
        disc = start(image)
        same = start(copies["same"])
        there = start(copies["moved"])
    print(f"the disc begins the player at {disc}, the unchanged copy at {same}, the moved one at {there}")
    good = same == disc and abs(there[0] - disc[0] - MOVED) < 1e-3 and there[1:] == disc[1:]
    print("R4: the game plays the compiled mission" if good else "R4 FAILED")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
