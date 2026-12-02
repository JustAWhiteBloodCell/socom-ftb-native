#!/usr/bin/env python3
"""usage: watch_overrides_iso.py ISO [BUILD]

R4 of docs/design/mission-dsl.md: the real game plays a mission compiled by our tools, in PPSSPP, from a copy of the ISO
that overrides_iso.py makes. The first mission's insertion script is decompiled and compiled three ways: as it is; with
the player's start moved 20 to the side; and moved so, with a new script added that makes the file larger than the
room the disc has for it, so that the copy has it after the end of the image. Each goes into a copy of the ISO. The game
is booted on the disc and on each copy and led through the menus to the first mission, with no saved game (as
watch_gameplay_state.py make does), and the player's place is read where it begins. The unchanged copy must begin them
where the disc does, the other two 20 to the side.

A boot, not a saved state: a state saved after the boot keeps the sectors of the disc's files that the game and PPSSPP
had then, and a file that is moved is not read from its new place. BUILD is the directory of the programs, build/release
without it. The copies are made below .harness and removed at the end.
"""
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile

from psp import WORK, launch
from watch_gameplay_common import u32
from watch_gameplay_state import SAVED, STEPS

sys.dont_write_bytecode = True
CHARACTERS, PLACE = 0x08D58910, 0x18  # the list of characters, of which the player is the first; their place
FOLDER, MOVED = "MOUNTAIN_SP", 20.0
TOOLS = pathlib.Path(__file__).resolve().parent


def run(words, env):
    done = subprocess.run([str(w) for w in words], env=env, capture_output=True, text=True, timeout=900)
    if done.returncode != 0:
        sys.exit(f"{' '.join(map(str, words))}: ended with {done.returncode}\n{done.stdout}{done.stderr}")
    return done.stdout


def start(disc):
    """Where the game begins the player in the first mission, from a boot with no saved game."""
    aside = SAVED.with_suffix(".aside")
    if aside.exists():
        sys.exit(f"{aside} is left from an earlier run, put it back first")
    if SAVED.exists():
        SAVED.rename(aside)
    try:
        with launch(disc, stopped=True, graphics="software") as psp:
            for step in STEPS:
                if isinstance(step, str):
                    psp.press(step, 6, 1_500_000)
                else:
                    psp.run_for(step * 1_000_000, timeout=600)
            player = u32(psp, u32(psp, CHARACTERS))
            return struct.unpack("<3f", psp.read(player + PLACE, 12))
    finally:
        if aside.exists():
            shutil.rmtree(SAVED, ignore_errors=True)
            aside.rename(SAVED)


def moved(text):
    """The source with the player's start 20 to the side."""
    found = re.search(r"place player at \((-?[0-9.]+), ", text)
    x = repr(struct.unpack("<f", struct.pack("<f", float(found.group(1)) + MOVED))[0])
    return text[:found.start(1)] + x + text[found.end(1):]


def grown(text):
    """The source with a new script like the one that places the player, which nothing starts: only larger."""
    at = text.index("place player at (")
    script = text.rfind("\nscript @", 0, at) + 1
    old = text[script:text.find("\n}\n", script) + 3]
    number = old[len("script @"):old.index(" {")]
    new = old.replace(f"script @{number} {{", f"script grown_start like @{number} {{", 1)
    new = new[:new.index("]", new.index("\tsymbols ["))] + " grown_start" + new[new.index("]", new.index("\tsymbols [")):]
    symbols = text.index("]", text.index("\nsymbols ["))
    return text[:symbols] + " grown_start" + text[symbols:] + "\n" + new


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    image = pathlib.Path(sys.argv[1]).resolve()
    build = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "build/release").resolve()
    with tempfile.TemporaryDirectory(dir=WORK) as temporary:
        at = pathlib.Path(temporary)
        env = {**os.environ, "XDG_CACHE_HOME": str(at / "cache"), "XDG_DATA_HOME": str(at / "data")}
        run([build / "socom_mission", "decompile", image, FOLDER, "--into", at / "same"], env)
        sources = [p for p in sorted((at / "same").glob("*_INS-*.ZANM.mission")) if "place player at (" in p.read_text()]
        if not sources:
            sys.exit(f"no insertion script of {FOLDER} places the player")
        name, text = sources[0].name, sources[0].read_text()
        for kind, made in (("moved", moved(text)), ("grown", grown(moved(text)))):
            (at / kind).mkdir()
            (at / kind / name).write_text(made)
        places = {"disc": start(image)}
        for kind in ("same", "moved", "grown"):
            run([build / "socom_mission", "compile", image, at / kind / name, "--overrides", at / f"overrides-{kind}"], env)
            copy = at / f"{kind}.iso"
            print(run([sys.executable, TOOLS / "overrides_iso.py", image, copy, "--build", build, "--overrides", at / f"overrides-{kind}"], env), end="")
            places[kind] = start(copy)
            copy.unlink()
    for kind, place in places.items():
        print(f"{kind}: the player begins at {place}")
    disc = places["disc"]
    aside = all(abs(places[k][0] - disc[0] - MOVED) < 1e-3 and places[k][1:] == disc[1:] for k in ("moved", "grown"))
    good = places["same"] == disc and aside
    print("R4: the game plays the compiled mission, in its place and moved to the end" if good else "R4 FAILED")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
