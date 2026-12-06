#!/usr/bin/env python3
"""Plays seeded random natural input in missions with socom_play and collects what goes wrong.

    tools/fuzz.py IMAGE [--levels MOUNTAIN,POPPY] [--seeds 1-5] [--steps 3600] [--place] [--out DIR]

socom_play is built once, six jobs at most, as the machine is shared; then it is run once for each mission, and that run plays every
seed from the mission's start, so the mission is loaded once. A seed that finds something keeps its input as DIR/LEVEL-SEED.input,
which replays it: tools/play.sh IMAGE LEVEL --no-sound --picture /dev/null --replay DIR/LEVEL-SEED.input. With --place each run
starts where its seed chooses among the walkable places of the level, not at the mission's start (the teammate has to come to the
player), and the replay needs --fuzz-place SEED too.
Anomalies are told as "anomaly step N: what at x y z" (apps/fuzz.h). The levels are the first words of the directories of the missions for one player.
"""
import argparse
import os
import pathlib
import subprocess
import sys

# The directories of the missions for one player: a shorter name finds the one for several players first, which has no mission.
LEVELS = ["MOUNTAIN", "POPPY_FIELD_SP", "HEROIN_COMPLEX_SP", "VILLA_SP", "AIRPORT", "DAM_SP", "VILLAGE_SP1", "OLYMPIC_CAMP", "WATER_RIG_SP", "VILLAGE_SP2",
          "FORT_SP", "SOVIET_BASE_SP", "BORDER_TOWN_SP", "RIVERBED"]
ROOT = pathlib.Path(__file__).resolve().parent.parent
PROGRAM = ROOT / "build" / "release" / "socom_play"


def sandbox():
    """The flatpak flags shared by building and running, as tools/view.sh has them."""
    return subprocess.run([str(ROOT / "tools" / "build_env.sh")], capture_output=True, text=True, check=True).stdout.split()


def build():
    script = ('cd "$0" && { [ -f build/release/build.ninja ] || cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release; } '
              '&& cmake --build build/release -j6 --target socom_play')
    done = subprocess.run(["flatpak", "run", *sandbox(), f"--filesystem={ROOT}", "--command=sh", "org.freedesktop.Sdk", "-c", script, str(ROOT)],
                          capture_output=True, text=True)
    if done.returncode != 0:
        print((done.stdout + done.stderr).strip()[-3000:])
    return done.returncode == 0


def run(image, level, low, high, steps, out, place):
    """Plays the seeds from low to high in one load of the level; True if none found anything."""
    cache = pathlib.Path(os.environ.get("XDG_CACHE_HOME", pathlib.Path.home() / ".cache")) / "socom-me"
    data = pathlib.Path(os.environ.get("XDG_DATA_HOME", pathlib.Path.home() / ".local" / "share")) / "socom-me"
    cache.mkdir(parents=True, exist_ok=True)
    data.mkdir(parents=True, exist_ok=True)
    command = ["flatpak", "run", f"--filesystem={image}:ro", f"--filesystem={ROOT}", f"--filesystem={out}", f"--filesystem={cache}", f"--env=XDG_CACHE_HOME={cache.parent}",
               f"--filesystem={data}", f"--env=XDG_DATA_HOME={data.parent}", "--device=dri", "--env=LIBDECOR_PLUGIN_DIR=/nonexistent",
               f"--command={PROGRAM}", "org.freedesktop.Sdk", image, level, "--no-sound", "--picture", str(out / "fuzz.ppm"),
               "--fuzz", f"{low}-{high}", str(steps), "--fuzz-out", str(out / f"{level}-")] + (["--fuzz-place"] if place else [])
    done = subprocess.run(command, capture_output=True, text=True)
    quiet, pending, finished = True, [], 0
    for line in done.stdout.splitlines():
        if line.startswith(("anomaly", "fuzz-place")):
            pending.append(line)
        elif line.startswith("fuzz "):
            seed, _, said = line[len("fuzz "):].partition(": ")
            print(f"{level} {seed}: {said}")
            for one in pending:
                print("  " + one)
            quiet = quiet and not any(one.startswith("anomaly") for one in pending)
            pending, finished = [], finished + 1
    if done.returncode != 0 or finished != high - low + 1:
        said = (done.stderr or done.stdout).strip().splitlines()[-1:]
        print(f"{level}: FAILED with {done.returncode} after {finished} of {high - low + 1} seeds: {said}")
        for one in pending:
            print("  " + one)
        return False
    return quiet


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("image")
    parser.add_argument("--levels", default=",".join(LEVELS))
    parser.add_argument("--seeds", default="1-3")
    parser.add_argument("--steps", type=int, default=3600)
    parser.add_argument("--place", action="store_true")
    parser.add_argument("--out", default=str(ROOT / "build" / "fuzz"))
    args = parser.parse_args()
    out = pathlib.Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    low, _, high = args.seeds.partition("-")
    low, high = int(low), int(high or low)
    if not build():
        return 2
    quiet = True
    for level in args.levels.split(","):
        quiet = run(os.path.realpath(args.image), level, low, high, args.steps, out, args.place) and quiet
        sys.stdout.flush()
    return 0 if quiet else 1


if __name__ == "__main__":
    sys.exit(main())
