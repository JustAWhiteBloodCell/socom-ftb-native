#!/usr/bin/env python3
"""Plays seeded random natural input in missions with socom_play and collects what goes wrong.

    tools/fuzz.py IMAGE [--levels MOUNTAIN,POPPY] [--seeds 1-5] [--steps 3600] [--place] [--out DIR]

One run at a time, as the machine is shared. Each run keeps its input as DIR/LEVEL-SEED.input, which replays it:
tools/play.sh IMAGE LEVEL --no-sound --picture /dev/null --replay DIR/LEVEL-SEED.input. With --place each run starts where a seed chooses among the walkable places of the level, not at the mission's start (the teammate has to come to the player),
and DIR/LEVEL-SEED.input is replayed with --fuzz-place SEED too. A run that is quiet leaves no file.
Anomalies are told as "anomaly step N: what at x y z" (apps/fuzz.h). The levels are the first words of the directories of the missions.
"""
import argparse
import pathlib
import subprocess
import sys

LEVELS = ["MOUNTAIN", "POPPY_FIELD", "HEROIN_COMPLEX", "VILLA", "AIRPORT", "DAM", "VILLAGE_SP1", "OLYMPIC_CAMP", "WATER_RIG", "VILLAGE_SP2",
          "FORT", "SOVIET_BASE", "BORDER_TOWN", "RIVERBED"]
ROOT = pathlib.Path(__file__).resolve().parent.parent


def seeds(text):
    low, _, high = text.partition("-")
    return range(int(low), int(high or low) + 1)


def run(image, level, seed, steps, out, place):
    kept = out / f"{level}-{seed}.input"
    command = [str(ROOT / "tools" / "play.sh"), image, level, "--no-sound", "--picture", str(out / "fuzz.ppm"), "--fuzz", str(seed), str(steps),
               "--fuzz-out", str(kept)] + (["--fuzz-place", str(seed)] if place else [])
    done = subprocess.run(command, capture_output=True, text=True)
    lines = [line for line in done.stdout.splitlines() if line.startswith(("anomaly", "fuzz ", "fuzz-place"))]
    anomalies = [line for line in lines if line.startswith("anomaly")]
    lines = [line for line in lines if not line.startswith("fuzz-place")] if not place else lines
    if done.returncode != 0 or not any(line.startswith("fuzz ") for line in lines):
        print(f"{level} {seed}: FAILED with {done.returncode}: {(done.stderr or done.stdout).strip().splitlines()[-1:]}")
        return False
    if not anomalies:
        kept.unlink(missing_ok=True)
    print(f"{level} {seed}: " + " | ".join(line for line in lines if not line.startswith("anomaly")))
    for line in anomalies:
        print("  " + line)
    return not anomalies


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("image")
    parser.add_argument("--levels", default=",".join(LEVELS))
    parser.add_argument("--seeds", default="1-3")
    parser.add_argument("--steps", type=int, default=3600)
    parser.add_argument("--place", action="store_true")
    parser.add_argument("--out", default=str(ROOT / "build" / "fuzz"))
    args = parser.parse_args()
    out = pathlib.Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    quiet = True
    for level in args.levels.split(","):
        for seed in seeds(args.seeds):
            quiet = run(args.image, level, seed, args.steps, out, args.place) and quiet
    return 0 if quiet else 1


if __name__ == "__main__":
    sys.exit(main())
