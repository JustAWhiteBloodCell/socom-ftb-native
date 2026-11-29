#!/usr/bin/env python3
"""Check docs/re/gameplay-camera.md against the running game. Takes an FTB2 ISO, and the states that
watch_gameplay_state.py makes. Compares numbers only."""
import collections
import math
import pathlib
import struct
import sys

from compare_pixels import ENQUEUE
from psp import launch
from watch_gameplay_common import (CROUCH, EYE, EYE_TARGET, FRAME_TIME, MATRIX, POSITION, PRONE, STAND, Claims, buttons, f32,
                                   next_player_step, start, stick, vector)

SIDE, BACK = 3.99, 17.75
NEAR, FAR, SCALE_X, SCALE_Y = 4.0, 1000.0, 1.571, 2.7724
PITCH_REST, PITCH_UP, PITCH_DOWN, PITCH_RATE = -1.7, 59.5, -70.8, 60.0


def local(psp, at):
    """A point as the player sees it: right, up, back."""
    here, p = vector(psp, POSITION), vector(psp, at)
    off = [a - b for a, b in zip(p, here)]
    return [sum(x * y for x, y in zip(vector(psp, MATRIX + 16 * k), off)) for k in range(3)]


def pitch(psp):
    eye, target = vector(psp, EYE), vector(psp, EYE_TARGET)
    away = [b - a for a, b in zip(eye, target)]
    return math.degrees(math.asin(away[1] / math.dist(eye, target)))


def rigid(psp, claims):
    for state, x, y in ((STAND, 0, 0), (CROUCH, 0, 0), (PRONE, 0, 0), (STAND, 0, 1), (STAND, 1, 0), (STAND, 0, -1), (STAND, 0.8, 1)):
        start(psp, state)
        stick(psp, x, y)
        seen = []
        for _ in range(8):
            psp.run_for(70_000)
            seen.append(local(psp, EYE))
        wide = max(max(abs(e[0] - SIDE), abs(e[2] - BACK)) for e in seen)
        claims.check(wide < 0.05, f"{state.stem} stick {x},{y}: the wanted eye is {SIDE} right and {BACK} back within {wide:.3f}; "
                                  f"height {min(e[1] for e in seen):.2f} to {max(e[1] for e in seen):.2f}")


def pitching(psp, claims):
    start(psp, STAND, 400_000)
    claims.check(abs(pitch(psp) - PITCH_REST) < 0.2, f"level: {pitch(psp):.2f} degrees")
    for y, limit in ((1, PITCH_UP), (-1, PITCH_DOWN)):
        start(psp, STAND, 400_000)
        buttons(psp, right=True)
        psp.run_for(300_000)
        stick(psp, 0, y)
        psp.run_for(200_000)
        rates, last = [], None
        for _ in range(12):
            next_player_step(psp)
            now = pitch(psp), f32(psp, FRAME_TIME)
            if last:
                rates.append((now[0] - last[0]) / last[1])
            last = now
        psp.run_for(2_000_000)
        end = pitch(psp)
        stick(psp)
        buttons(psp, right=False)
        middle = sorted(rates)[len(rates) // 2]
        claims.check(abs(abs(middle) - PITCH_RATE) < 2, f"holding right, stick y {y}: {middle:.2f} degrees per second")
        claims.check(abs(end - limit) < 0.5, f"and it stops at {end:.2f}")
    start(psp, STAND, 400_000)
    stick(psp, 0, 1)
    psp.run_for(400_000)
    claims.check(abs(pitch(psp) - PITCH_REST) < 1.5, f"control, without holding right the same stick leaves the pitch at {pitch(psp):.2f}")


def projection(psp, claims):
    start(psp, STAND, 400_000)
    psp.run_to(ENQUEUE)
    pc, base, stack, pages = psp.register("a0") & 0x3FFFFFFF, 0, [], {}
    psp.run_for(60_000)
    matrix, index, used = [0.0] * 16, 0, collections.Counter()
    for _ in range(400_000):
        page = pc & ~0xFFF
        if page not in pages:
            pages[page] = psp.read(page, 0x1000)
        command, = struct.unpack_from("<I", pages[page], pc & 0xFFF)
        pc += 4
        code, argument = command >> 24, command & 0xFFFFFF
        if code == 0x10:
            base = argument << 8 & 0x0F000000
        elif code == 0x08:
            pc = base | argument
        elif code == 0x0A:
            stack.append((pc, base))
            pc = base | argument
        elif code == 0x0B and stack:
            pc, base = stack.pop()
        elif code == 0x0C:
            break
        elif code == 0x3E:
            index = argument & 15
        elif code == 0x3F:
            matrix[index % 16] = struct.unpack("<f", struct.pack("<I", argument << 8))[0]
            index += 1
        elif code == 0x04:
            used[tuple(matrix)] += 1
    m, count = used.most_common(1)[0]
    depth, offset = (FAR + NEAR) / (FAR - NEAR), 2 * FAR * NEAR / (FAR - NEAR)
    claims.check(abs(m[0] - SCALE_X) < 1e-3 and abs(m[5] - SCALE_Y) < 1e-3 and abs(m[10] - depth) < 1e-4 and abs(m[14] - offset) < 1e-3,
                 f"{count} of {sum(used.values())} draws: scale {m[0]:.4f}, {m[5]:.4f}, depth {m[10]:.5f}, {m[14]:.4f}; near 4, far 1000")


def main(disc):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for part in (rigid, pitching, projection):
            print(part.__name__)
            part(psp, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: watch_gameplay_camera.py ISO")
    sys.exit(main(pathlib.Path(sys.argv[1])))
