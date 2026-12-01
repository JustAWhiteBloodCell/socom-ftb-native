#!/usr/bin/env python3
"""Measure looking through a rifle's scope (docs/re/weapons.md). Takes an FTB2 ISO, its extracted files, and the start of the second
mission, POPPY_FIELD_SP, where the player crouches with the rifle and a scope of 1.5 and 3 times.

usage: watch_combat_scopes.py ISO DIRECTORY STATE
"""
import collections
import math
import pathlib
import struct
import sys
import tempfile

import watch_gameplay_common as game
from compare_pixels import ENQUEUE
from psp import launch
from watch_combat import Bench
from watch_combat_wheel import RIFLE
from watch_gameplay_common import FRAME_CLOCK, Claims, buttons, f32, stick, u32, yaw

# What the usual view's upright scale is for, half of its height.
HALF = math.atan(1 / 2.7724)
# Of the scope's first magnification in the WEAP entry, and of what the rifle's crouching kick is in its parameters.
MAGNIFICATION, KICK, FALLS, RISES = 0x4BCB8, 0xA8, 0xAC, 0xB0


def seen(psp):
    """What most of a frame is drawn with: how many times nearer, degrees up, the eye from the player, and when."""
    psp.run_to(ENQUEUE)
    pc, base, stack, pages = psp.register("a0") & 0x3FFFFFFF, 0, [], {}
    when = u32(psp, FRAME_CLOCK) / 1e6
    psp.run_for(40_000)
    projection, view, at, row, used = [0.0] * 16, [0.0] * 12, 0, 0, collections.Counter()
    for _ in range(400_000):
        page = pc & ~0xFFF
        if page not in pages:
            pages[page] = psp.read(page, 0x1000)
        command, = struct.unpack_from("<I", pages[page], pc & 0xFFF)
        pc += 4
        code, argument = command >> 24, command & 0xFFFFFF
        number = struct.unpack("<f", struct.pack("<I", argument << 8))[0]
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
            at = argument & 15
        elif code == 0x3F:
            projection[at % 16] = number
            at += 1
        elif code == 0x3C:
            row = argument & 15
        elif code == 0x3D:
            view[row % 12] = number
            row += 1
        elif code == 0x04:
            used[(projection[5], tuple(view))] += 1
    (scale, v), _ = used.most_common(1)[0]
    eye = [-sum(v[3 * i + k] * v[9 + k] for k in range(3)) - p for i, p in enumerate(game.position(psp))]
    return round(HALF / math.atan(1 / scale), 2), math.degrees(math.asin(max(-1, min(1, -v[5])))), eye, when


class Scopes(Bench):
    def step(self, n=1, button="up", held=80):
        for _ in range(n):
            buttons(self.psp, **{button: True})
            self.psp.run_for(held * 1000)
            buttons(self.psp, **{button: False})
            self.psp.run_for(400_000)

    def fresh(self, n):
        self.load(self.ready_state)
        stick(self.psp)
        self.psp.run_for(100_000)
        self.step(n)


def steps(b, claims):
    psp = b.psp
    b.fresh(0)
    found = [seen(psp)[0]]
    for button in ("up",) * 4 + ("down",) * 3:
        b.step(1, button)
        found.append(seen(psp)[0])
    claims.check(found == [1, 1.01, 1.5, 3, 3, 1.5, 1.01, 1], f"up and down go through {found}")
    b.fresh(1)
    buttons(psp, up=True)
    psp.run_for(1_000_000)
    during = seen(psp)[0]
    buttons(psp, up=False)
    psp.run_for(300_000)
    claims.check((during, seen(psp)[0]) == (1.01, 1.5), f"a press counts when it is let go of, after 1 s too: {during} before")
    b.fresh(0)
    psp.write(b.p - RIFLE + MAGNIFICATION, struct.pack("<f", 2.0))
    b.step(2)
    claims.check(seen(psp)[0] == 2, f"with 2 in the list of the WEAP entry the second step is {seen(psp)[0]}")
    for n, stances in ((1, (9.36, 6.43, 15.4)), (3, (9.36, 6.43, 15.4))):
        for presses, height in enumerate(stances):
            b.fresh(n)
            for _ in range(presses):
                b.step(1, "triangle")
                psp.run_for(1_500_000)
            times, _, eye, _ = seen(psp)
            claims.check(abs(eye[1] - height) < 0.4 and math.hypot(eye[0], eye[2]) < 1.8 and times > 1, f"{times} times, after {presses} changes of stance: from {eye[1]:.2f} over the feet, {math.hypot(eye[0], eye[2]):.2f} aside")


def going(b, claims):
    psp = b.psp
    for n, walks in ((1, True), (2, False), (3, False)):
        b.fresh(n)
        before = game.position(psp)
        stick(psp, 0, 1)
        psp.run_for(500_000)
        stick(psp)
        gone = math.dist(before, game.position(psp))
        claims.check((gone > 15) == walks and (walks or gone < 0.5), f"step {n}: the stick takes the player {gone:.1f} in 0.5 s")
    for n, times in ((2, 1.5), (3, 3)):
        rates = []
        for aim in (False, True):
            b.fresh(n)
            buttons(psp, rtrigger=aim)
            stick(psp, 1, 0)
            psp.run_for(400_000)
            before = yaw(psp)
            psp.run_for(600_000)
            rates.append(abs(math.degrees(math.remainder(yaw(psp) - before, 2 * math.pi))) / 0.6)
            stick(psp)
            buttons(psp, rtrigger=False)
        claims.check(abs(rates[0] * times - 70.4) < 1.5, f"{times} times: it turns by {rates[0]:.1f} a second, 70.4 over the times")
        claims.check(0.18 < rates[1] / rates[0] < 0.23, f"with R held 0.2 of that: {rates[1]:.1f}")
        b.fresh(n)
        stick(psp, 0, 1)
        psp.run_for(300_000)
        _, low, _, t0 = seen(psp)
        psp.run_for(600_000)
        _, high, _, t1 = seen(psp)
        stick(psp)
        claims.check(abs((high - low) / (t1 - t0) * times - 26) < 2, f"and looks up by {(high - low) / (t1 - t0):.1f}, 26 over the times")
        b.fresh(n)
        stick(psp, 1, 0)
        psp.run_for(600_000)
        cone = f32(psp, b.cone)
        stick(psp)
        claims.check((cone > 6) == (times < 2) and (times < 2 or cone < 4.45), f"turning all the way for 0.6 s leaves a cone of {cone:.2f}, at rest 4.4")


def leaving(b, claims):
    psp = b.psp
    for n, after in ((1, 1.01), (2, 1), (3, 1)):
        b.fresh(n)
        buttons(psp, left=True)
        psp.run_for(500_000)
        buttons(psp, left=True, rtrigger=True)
        psp.run_for(80_000)
        buttons(psp, left=False, rtrigger=False)
        psp.run_for(1_800_000)
        claims.check(seen(psp)[0] == after, f"step {n}, then the second weapon: {seen(psp)[0]}")
    b.step(3)
    claims.check(seen(psp)[0] == 1.01, f"the second weapon has no more than {seen(psp)[0]}")
    for what, held in (("square", 500), ("left", 100)):
        b.fresh(2)
        b.step(1, what, held)
        claims.check(seen(psp)[0] == 1.5, f"{what} for {held} ms leaves it as it is")
    b.fresh(2)
    b.press(60, 300)
    claims.check(seen(psp)[0] == 1.5 and b.rounds() == 29, "a shot too")


def peak(b, n, pokes=()):
    """Degrees that a shot turns the view up by at most, and how fast it comes back, from the times of frames."""
    psp = b.psp
    b.fresh(n)
    for offset, value in pokes:
        psp.write(b.p + offset, value)
    rest = seen(psp)[1]
    buttons(psp, cross=True)
    psp.run_for(30_000)
    buttons(psp, cross=False)
    rows = []
    for _ in range(9):
        _, up, _, when = seen(psp)
        rows.append((when, up - rest))
    top = max(range(len(rows)), key=lambda i: rows[i][1])
    # While it still comes back.
    last = max(i for i in range(len(rows)) if i == top or (i > top and rows[i][1] > 0.1))
    rate = (rows[top][1] - rows[last][1]) / (rows[last][0] - rows[top][0]) if last > top else 0.0
    rise = (rows[1][1] - rows[0][1]) / (rows[1][0] - rows[0][0])
    return rows[top][1], rate, rise


def kick(b, claims):
    flat = peak(b, 1)[0]
    claims.check(abs(flat) < 0.1, f"a shot at 1.01 leaves the view: {flat:.2f}")
    plain, falls, _ = peak(b, 2)
    claims.check(1.7 < plain < 3 and abs(falls - 5) < 0.7, f"at 1.5 it goes up by {plain:.2f} and back by {falls:.2f} a second")
    near, _, _ = peak(b, 3)
    claims.check(1.7 < near < 3, f"at 3 as much: {near:.2f}")
    more = peak(b, 2, ((KICK, b"\4"),))[0]
    claims.check(1.6 < more - plain < 2.3, f"with 4 in place of 2 in the first byte of A8 by {more - plain:.2f} more")
    other = peak(b, 2, ((KICK + 1, b"\2"),))[0]
    claims.check(0 < other - plain < 1.2, f"with 2 in place of 1 in the second by {other - plain:.2f} more")
    claims.check(abs(peak(b, 2, ((FALLS, struct.pack("<f", 10)),))[1] - 10) < 1.5, "AC is how fast it comes back")
    slow = peak(b, 2, ((RISES, struct.pack("<f", 5)),))[2]
    claims.check(abs(slow - 5) < 1, f"B0 is how fast it goes up: with 5 {slow:.2f}")


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp, tempfile.TemporaryDirectory(dir=state.parent) as where:
        psp.run_for(1_000_000)
        b = Scopes(psp, directory, state, where)
        for part in (steps, going, leaving, kick):
            print(part.__name__, flush=True)
            part(b, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_combat_scopes.py ISO DIRECTORY STATE")
    sys.exit(main(sys.argv[1], *(pathlib.Path(a).resolve() for a in sys.argv[2:])))
