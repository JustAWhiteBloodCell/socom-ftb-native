#!/usr/bin/env python3
"""usage: screenshots.py IMAGE

Draw the README's screenshots into docs/screenshots/ from a Fireteam Bravo 2 image. Run it when a change can be seen.
"""
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "screenshots"

# Where the game's camera was in a save state at the start of a mission.
START = ["-1.10872", "-0.0592936", "0.711002", "0.70816", "0", "-2.77113", "-0.0303078", "-0.0301867",
         "1.11306", "-0.0590609", "0.708229", "0.705399", "-316.326", "-48.915", "211.627", "214.781"]

# Name, file of the disc, options, and the program if it is not the viewer.
SHOTS = [
    ("mission-enhanced", "MOUNTAIN_SP/ISLAND_M", ["--mode", "enhanced", "--matrix", *START]),
    ("mission-accurate", "MOUNTAIN_SP/ISLAND_M", ["--mode", "accurate", "--matrix", *START]),
    ("level", "VILLAGE_SP1/ISLAND_V", ["--mode", "enhanced", "--no-fog"]),
    ("walking", "MOUNTAIN_SP/ISLAND_M", ["--at", "-279.2", "-23.9", "0.5", "45", "--do", "50,0,1,-"], "play.sh"),
    ("wading", "MOUNTAIN_SP/ISLAND_M", ["--at", "-279.2", "-23.9", "0.5", "45", "--do", "210,-1,.5,L", "--do", "25,0,1,-"], "play.sh"),
    ("character", "MOUNTAIN_SP/VCOMMON_SP.ZDB", ["--mesh", "1", "--look", "3.6", "-0.15", "1.5", "--mode", "enhanced", "--action", "forward", "--speed", "45", "--at", "0.35"]),
]


def read_ppm(path):
    magic, size, depth, pixels = path.read_bytes().split(b"\n", 3)
    width, height = map(int, size.split())
    if magic != b"P6" or depth != b"255" or len(pixels) != width * height * 3:
        sys.exit(f"{path}: not the picture that was asked for")
    return width, height, pixels


def halved(width, height, pixels):
    """Half the size, each pixel the mean of four, so that the files stay small."""
    out = bytearray()
    for y in range(0, height // 2 * 2, 2):
        a, b = pixels[y * width * 3:(y + 1) * width * 3], pixels[(y + 1) * width * 3:(y + 2) * width * 3]
        for x in range(0, width // 2 * 6, 6):
            out += bytes((a[x + k] + a[x + k + 3] + b[x + k] + b[x + k + 3] + 2) // 4 for k in range(3))
    return width // 2, height // 2, bytes(out)


def png(width, height, pixels):
    """Rows are stored as the difference to the pixel before, which packs well enough."""
    rows = bytearray()
    for y in range(height):
        row = pixels[y * width * 3:(y + 1) * width * 3]
        rows += b"\1" + row[:3] + bytes((row[i] - row[i - 3]) & 255 for i in range(3, len(row)))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    OUT.mkdir(parents=True, exist_ok=True)
    (ROOT / "build").mkdir(exist_ok=True)
    # In the project: the sandbox the viewer runs in cannot see the host's /tmp.
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as scratch:
        picture = pathlib.Path(scratch) / "picture.ppm"
        for name, file, options, *program in SHOTS:
            subprocess.run([str(ROOT / "tools" / (program or ["view.sh"])[0]), sys.argv[1], file, "--picture", str(picture), *options], check=True,
                           stdout=subprocess.DEVNULL)
            drawn = read_ppm(picture)
            while drawn[0] > 800:
                drawn = halved(*drawn)
            (OUT / f"{name}.png").write_bytes(png(*drawn))
            print(f"{name}: {drawn[0]}x{drawn[1]}, {(OUT / f'{name}.png').stat().st_size // 1024} KiB")


if __name__ == "__main__":
    main()
