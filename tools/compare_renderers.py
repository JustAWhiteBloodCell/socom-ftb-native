#!/usr/bin/env python3
"""usage: compare_renderers.py IMAGE

Draw the README's views with Vulkan and with OpenGL, as far as both work here, and say how far the pictures are apart. Pixels at
edges may differ: which side of an edge a pixel is on is up to the driver.
"""
import os
import pathlib
import subprocess
import sys
import tempfile

import screenshots

# Share of the pixels that may be off by more than a little in a color.
LITTLE, SHARE = 8, 0.01


def draw(image, api, file, options, program, scratch):
    picture = pathlib.Path(scratch) / f"{api}.ppm"
    run = subprocess.run([str(screenshots.ROOT / "tools" / program), image, file, "--picture", str(picture), *options],
                         env={**os.environ, "SOCOM_RENDERER": api}, capture_output=True, text=True)
    if run.returncode:
        sys.exit(f"{api}: {run.stderr.strip().splitlines()[-1] if run.stderr.strip() else 'failed'}")
    return screenshots.read_ppm(picture)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    bad = 0
    with tempfile.TemporaryDirectory(dir=screenshots.ROOT / "build") as scratch:
        for name, file, options, *program in screenshots.SHOTS:
            one, two = (draw(sys.argv[1], api, file, options, (program or ["view.sh"])[0], scratch) for api in ("vulkan", "opengl"))
            if one[:2] != two[:2]:
                sys.exit(f"{name}: not the same size")
            off = sum(max(abs(a - b) for a, b in zip(one[2][i:i + 3], two[2][i:i + 3])) > LITTLE for i in range(0, len(one[2]), 3))
            share = off / (one[0] * one[1])
            good = share < SHARE
            bad += not good
            print(f"  {'ok ' if good else 'BAD'} {name}: {100 * share:.3f}% of the pixels are off by more than {LITTLE}", flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
