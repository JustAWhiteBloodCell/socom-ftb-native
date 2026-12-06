#!/usr/bin/env python3
"""Check the Fireteam Bravo 1 sections of docs/re/gameplay-player.md and gameplay-camera.md against the running game:
walking speeds going down a gentle slope, turning in place by stance, free look's pitch, the eye's height by stance, and
the projection the mission is drawn with.

usage: watch_ftb1_player.py FTB1_ISO [STATE] [--only=walking|turning|looking|eyes|projection]...
STATE is a saved state in WORK/states, crouched in the first mission with the player free to move (ftb1-play.ppst).
Each number is per update: a write breakpoint stops where the game writes the position or the facing, and the change
since the last write is over the frame time the game has then. Sampling at 1/60 s instead pairs a change with the wrong
frame's time, which is off by about 1%. Compares numbers only.
"""
import collections
import math
import statistics
import struct
import sys
import pathlib
import time

from psp import WORK, launch
from watch_gameplay_common import Claims, f32, stick, vector

# Where these are in the state (gameplay-player.md, "Fireteam Bravo 1").
POSITION, EYE, FACING, CAMERA, FRAME_TIME = 0x08D55360, 0x08D2A7E8, 0x08D2AF70, 0x08D57790, 0x08C422DC
# The player's frame: rows right, up, back, of 4 floats.
BODY = 0x08D2A940
FRAME = 16_667
# FTB1's import of sceGeListEnQueue, whose a0 is the frame's display list (ftb1.md).
ENQUEUE = 0x08BF199C

FORWARD, BACKWARD = 64.370, 36.645
# Turning in place, crouched, by counts past the dead zone; standing 4/3 of it, prone 2/3.
STILL = {7: 0.0315, 32: 0.1510, 71: 0.6815, 102: 2.3220}
PITCH_RATE, PITCH_UP, PITCH_DOWN, PITCH_REST = 49.27, 59.45, -70.56, -1.73
EYE_OVER = {"standing": 19.76, "prone": 8.91}
# The eye from the position in the player's frame, still: right, and back by stance.
EYE_RIGHT, EYE_BACK = 3.96, {"crouched": 18.17, "standing": 18.35, "prone": 13.12}
SCALE_X, SCALE_Y, NEAR, FAR = 1.4281, 2.5202, 4.0, 800.0
# Triangle from crouched: prone, then standing.
PRESSES = {"crouched": 0, "prone": 1, "standing": 2}


def near(a, b, relative=0.0, absolute=0.0):
    return abs(a - b) <= max(abs(b) * relative, absolute)


def wrap(a):
    return math.remainder(a, 2 * math.pi)


def yaw(psp):
    back = vector(psp, FACING + 32)
    return math.atan2(-back[0], -back[2])


def pitch(psp):
    return math.degrees(math.asin(max(-1.0, min(1.0, -vector(psp, CAMERA + 32)[1]))))


class Game:
    def __init__(self, psp, state):
        self.psp, self.state = psp, state

    def begin(self, stance="crouched"):
        self.psp.load(self.state)
        stick(self.psp)
        self.psp.run_for(300_000)
        for _ in range(PRESSES[stance]):
            self.psp.press("triangle", 4, 2_200_000)

    def updates(self, at, n, read):
        """n updates of the 12 bytes at `at`: (what read gives once the update is written, the frame time it used)."""
        psp, out = self.psp, []
        on = dict(address=at, size=12, read=False, write=True, enabled=True, log=False)
        try:
            for _ in range(n):
                psp.client.call("memory.breakpoint.add", **on)
                psp.client.send("cpu.resume")
                while not psp.status()["stepping"]:
                    time.sleep(0.0005)
                psp.client.call("memory.breakpoint.remove", address=at, size=12)
                # The rest of the write and of the update, which may write the same place again, before reading.
                psp.run_for(2_000)
                out.append((read(psp), f32(psp, FRAME_TIME)))
        finally:
            psp.client.call("memory.breakpoint.remove", address=at, size=12)
        return out

    def frames(self, n, read):
        """n samples of (what read gives, the frame time after it), for what is not written by the player's update."""
        out = []
        for _ in range(n):
            self.psp.run_for(FRAME)
            out.append((read(self.psp), f32(self.psp, FRAME_TIME)))
        return out


def walking(game, claims):
    """Forward and back at full stick in many headings. A heading counts where every frame goes down a gentle slope (at most
    0.15 of the way) at a steady speed: any climb slows the walk, and frames against something are neither."""
    steady = {FORWARD: [], BACKWARD: []}
    for turn in range(0, 400, 20):
        for want, y in ((FORWARD, 1), (BACKWARD, -1)):
            game.begin()
            if turn:
                stick(game.psp, 1, 0)
                game.psp.run_for(turn * FRAME)
                stick(game.psp)
                game.psp.run_for(200_000)
            stick(game.psp, 0, y)
            game.psp.run_for(800_000)
            seen = game.updates(POSITION, 40, lambda psp: vector(psp, POSITION))
            stick(game.psp)
            rises, speeds = [], []
            for (a, _), (b, dt) in zip(seen, seen[1:]):
                across = math.hypot(b[0] - a[0], b[2] - a[2])
                if across > 0 and 0.005 < dt < 0.1:
                    rises.append((b[1] - a[1]) / across)
                    speeds.append(math.dist(a, b) / dt)
                if DETAIL and across > 0 and dt > 0:
                    print(f"    {turn:3} {y:+d} rise {(b[1] - a[1]) / across:+.4f} speed {math.dist(a, b) / dt:.3f} dt {dt:.5f}")
            if len(speeds) >= 30 and all(-0.15 <= r <= 0 for r in rises) and max(speeds) - min(speeds) < 0.3:
                steady[want].append(statistics.median(speeds))
    for want, name in ((FORWARD, "forward"), (BACKWARD, "backward")):
        got = steady[want]
        ok = len(got) >= 3 and all(near(g, want, 0.001) for g in got)
        told = f"{len(got)} headings, {min(got):.3f} to {max(got):.3f}" if got else "no heading went steadily down"
        claims.check(ok, f"{name} going down a gentle slope, {want} a second: {told}")


def turning(game, claims):
    def rate(stance, counts):
        game.begin(stance)
        stick(game.psp, (counts + 25) / 128, 0)
        game.psp.run_for(600_000)
        seen = game.updates(FACING + 32, 31, yaw)
        stick(game.psp)
        return statistics.median(abs(wrap(b - a)) / dt for (a, _), (b, dt) in zip(seen, seen[1:]))

    for counts, want in STILL.items():
        got = rate("crouched", counts)
        claims.check(near(got, want, 0.003), f"crouched, {counts} counts: {got:.4f} rad/s, spec {want}")
    for stance, share in (("standing", 4 / 3), ("prone", 2 / 3)):
        got, want = rate(stance, 102), STILL[102] * share
        claims.check(near(got, want, 0.003), f"{stance}, 102 counts: {got:.4f} rad/s, spec {want:.4f}")


def looking(game, claims):
    game.begin()
    rest = pitch(game.psp)
    claims.check(near(rest, PITCH_REST, absolute=0.02), f"at rest {rest:.2f} degrees, spec {PITCH_REST}")
    game.psp.press("right", 4, 500_000)
    for y, limit in ((1, PITCH_UP), (-1, PITCH_DOWN)):
        stick(game.psp, 0, y)
        seen = game.frames(300, pitch)
        stick(game.psp)
        rates = [abs(b - a) / dt for (a, _), (b, dt) in zip(seen[2:20], seen[3:21])]
        rate = statistics.median(rates)
        claims.check(near(rate, PITCH_RATE, 0.003), f"free look, stick y {y:+d}: {rate:.2f} degrees a second, spec {PITCH_RATE}")
        end = seen[-1][0]
        claims.check(near(end, limit, absolute=0.05), f"and stops at {end:.2f}, spec {limit}")


def eyes(game, claims):
    for stance, want in EYE_OVER.items():
        game.begin(stance)
        game.psp.run_for(1_000_000)
        over = vector(game.psp, EYE)[1] - vector(game.psp, POSITION)[1]
        claims.check(near(over, want, absolute=0.05), f"{stance}, still: the eye {over:.2f} over the position, spec {want}")
    for stance, want in EYE_BACK.items():
        game.begin(stance)
        game.psp.run_for(1_000_000)
        rows = [vector(game.psp, BODY + 16 * k) for k in range(3)]
        off = [a - b for a, b in zip(vector(game.psp, EYE), vector(game.psp, POSITION))]
        right, back = (sum(x * y for x, y in zip(rows[k], off)) for k in (0, 2))
        claims.check(near(back, want, absolute=0.05) and near(right, EYE_RIGHT, absolute=0.05),
                     f"{stance}, still: the eye {right:.2f} right and {back:.2f} behind, spec {EYE_RIGHT} and {want}")


ONLY = []
DETAIL = "--detail" in sys.argv


def projection(game, claims):
    """The projection matrix most draws of one frame load (GE commands 3E and 3F), following calls and jumps."""
    psp = game.psp
    game.begin()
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
    depth, offset = -(FAR + NEAR) / (FAR - NEAR), -2 * FAR * NEAR / (FAR - NEAR)
    claims.check(near(m[0], SCALE_X, absolute=1e-3) and near(m[5], SCALE_Y, absolute=1e-3) and near(m[10], depth, absolute=1e-4)
                 and near(m[14], offset, absolute=1e-3) and count > sum(used.values()) / 2,
                 f"{count} of {sum(used.values())} draws: scale {m[0]:.4f}, {m[5]:.4f}, depth {m[10]:.5f}, {m[14]:.4f}; near 4, far 800")


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--only=") and a != "--detail"]
    ONLY.extend(a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("--only="))
    if len(args) not in (1, 2):
        sys.exit(__doc__)
    disc = pathlib.Path(args[0])
    state = WORK / "states" / (args[1] if len(args) == 2 else "ftb1-play.ppst")
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(500_000)
        game = Game(psp, state)
        parts = [walking, turning, looking, eyes, projection]
        for part in [p for p in parts if not ONLY or p.__name__ in ONLY]:
            print(part.__name__, flush=True)
            part(game, claims)
    return claims.done()


if __name__ == "__main__":
    sys.exit(main())
