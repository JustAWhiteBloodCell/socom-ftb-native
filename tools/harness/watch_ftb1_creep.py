#!/usr/bin/env python3
"""Check docs/re/gameplay-collision.md, "Along a wall" (the look ahead), and gameplay-player.md's FTB1 top speed.

From MOROCCO_CONVOY's start the stick held ahead takes the player south into a wall of the dune, face A, along which they
slide. A bends 5 degrees towards them into face B at (4316.9, 4783). The slide is whole until B comes within the slide's
look ahead, 7.0 from B's plane; from then each step is 0.1 shorter, until the player is 6.2 from B. With B made a material
that is walked through, there is no such shorter step. On the way, the top speed is 61.79: 65 times the character's
factor at +0x404 (0.96 here) times 0.99 for the full stick; with the factor written 1, it is 64.37.

usage: watch_ftb1_creep.py FTB1_ISO EXTRACTED_FTB1 [STATE]
STATE is a saved state in WORK/states at MOROCCO_CONVOY's start, the player at (4482.40, -150, 4940.01) (ftb1-start-p313.ppst).
Compares numbers only.
"""
import math
import pathlib
import struct
import sys

from psp import USER_RAM, USER_RAM_SIZE, WORK, launch
from watch_ftb1_rock_face import updates
from watch_gameplay_common import Claims, stick

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_collision import entries, normal, polygons, word, worlds  # noqa: E402

ISLAND = "PSP_GAME/USRDIR/RUN/MOROCCO_CONVOY/ISLAND_C.ZDB"
CHARACTER = 0x09B6DDA0  # the player's, in that state: its velocity at +0x30, the factor at +0x404
FACTOR = 0x404


def face_b(extracted):
    """B's polygon, its entry and its plane: the upright face from x 4269.9 to 4316.9 along z 4780 to 4783."""
    entry = next(e for tag, _, e in entries((extracted / ISLAND).read_bytes()) if tag == "ISLE")
    for root in worlds(entry):
        for polygon in polygons(entry, root, instances=False):
            xs = sorted(round(c[0], 1) for c in polygon[3])
            if len(polygon[3]) == 4 and xs[0] == 4269.9 and xs[-1] == 4316.9:
                return entry, polygon, normal(polygon[3])
    raise SystemExit("no face B in " + ISLAND)


def walk(psp, state, entry, b, through):
    """The steps along the wall from 9 s, 300 frames, with B as it is or walked through."""
    psp.load(state)
    stick(psp)
    psp.run_for(50_000)
    if through:
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
        corners = word(entry, b[0] + 0x14)
        base = USER_RAM + ram.find(entry[corners:corners + 64]) - corners
        psp.write(base + b[0] + 0xC, struct.pack("<I", b[1] & ~0x3FC00 | 5 << 10))
    stick(psp, 0, 1)
    psp.run_for(9_000_000)
    rows = updates(psp, 300)
    stick(psp)
    return [(p, q, t) for (q, _), (p, t) in zip(rows, rows[1:])]


def top_speed(psp, state, factor):
    psp.load(state)
    stick(psp)
    psp.run_for(50_000)
    read = struct.unpack("<f", psp.read(CHARACTER + FACTOR, 4))[0]
    if factor is not None:
        psp.write(CHARACTER + FACTOR, struct.pack("<f", factor))
    stick(psp, 0, 1)
    psp.run_for(600_000)
    rows = updates(psp, 20)
    stick(psp)
    speeds = [math.hypot(p[0] - q[0], p[2] - q[2]) / t for (q, _), (p, t) in zip(rows, rows[1:])]
    return read, min(speeds), max(speeds)


def main(disc, extracted, state):
    claims = Claims()
    entry, b, n = face_b(extracted)
    a = (-0.15272, 0.98827)  # face A's normal, level
    corner = b[3][0]
    from_b = lambda p: (p[0] - corner[0]) * n[0] + (p[2] - corner[2]) * n[2]
    with launch(disc, stopped=True, graphics="null") as psp:
        read, low, high = top_speed(psp, state, None)
        print(f"  reported: factor {read:.4f}, top speed {low:.3f} to {high:.3f}")
        claims.check(abs(read - 0.96) < 1e-4 and abs(low - 61.79) < 0.05 and abs(high - 61.79) < 0.05, "top speed 61.79 with the factor 0.96")
        _, low, high = top_speed(psp, state, 1.0)
        print(f"  reported: factor written 1, top speed {low:.3f} to {high:.3f}")
        claims.check(abs(low - 64.37) < 0.05 and abs(high - 64.37) < 0.05, "top speed 64.37 with the factor 1")

        steps = walk(psp, state, entry, b, False)
        # A step along A with nothing ahead: the head-on step's part along it.
        whole = [61.79 * t * abs(a[0]) for _, _, t in steps]
        moved = [math.hypot(p[0] - q[0], p[2] - q[2]) for p, q, _ in steps]
        first = next((i for i, (m, w) in enumerate(zip(moved, whole)) if m < w - 0.05), None)
        claims.check(first is not None, "a step along the wall gets shorter")
        if first is not None:
            before = from_b(steps[first][1])
            print(f"  reported: shorter from frame {first}, {before:.3f} from B; whole before it, {moved[first - 1]:.4f}")
            claims.check(all(abs(m - w) < 0.002 for m, w in zip(moved[:first], whole[:first])), "the whole step along A until then")
            claims.check(abs(before - 7.0) < 0.03, f"shorter from 7.0 from B ({before:.3f})")
            # The last step into the corner is pushed out of B, not looked ahead from.
            creep = [(m, w) for m, w in zip(moved[first:], whole[first:]) if 0.01 < m < w - 0.05]
            worst = max(abs(m - (w - 0.1)) for m, w in creep)
            print(f"  reported: {len(creep)} steps shorter by 0.1, the worst {worst:.5f} off")
            claims.check(len(creep) > 100 and worst < 0.001, "each step 0.1 shorter than the whole")
        end = steps[-1][0]
        print(f"  reported: ends at {[round(v, 3) for v in end]}, {from_b(end):.3f} from B")
        claims.check(abs(from_b(end) - 6.2) < 0.01 and moved[-1] == 0, "stops 6.2 from B")

        steps = walk(psp, state, entry, b, True)
        moved = [math.hypot(p[0] - q[0], p[2] - q[2]) for p, q, _ in steps]
        claims.check(not any(0.01 < m < 0.12 for m in moved), "B walked through: no step shorter by 0.1")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]),
                  WORK / "states" / (sys.argv[3] if len(sys.argv) == 4 else "ftb1-start-p313.ppst")))
