#!/usr/bin/env python3
"""Check docs/re/gameplay-player.md against the running game: tick, stick, speeds, turning, acceleration, gravity.

Takes an FTB2 ISO, and the states that watch_gameplay_state.py makes. Compares numbers only.
"""
import math
import pathlib
import struct
import sys

from psp import launch
from watch_gameplay_common import (CROUCH, FRAME_CLOCK, FRAME_TIME, LOCAL_VELOCITY, MOVE_STATE, PAD_STICK, POSITION, PRONE, STAND,
                                   WORLD_VELOCITY, Claims, buttons, f32, next_player_step, position, start, stick, turn_rate,
                                   u32, vector)

DEAD, RANGE = 25, 103
FORWARD, BACK, PRONE_SPEED, PRONE_STRAFE = 65.0, 37.0, 11.0, 5.5
TURN_LINEAR, TURN_FIFTH = 0.64138, 2.30563  # radians per second, crouching
TURN_SCALE = {STAND: 4 / 3, CROUCH: 1.0, PRONE: 2 / 3}


def near(a, b, relative=0.0, absolute=0.0):
    return abs(a - b) <= max(abs(b) * relative, absolute)


def deflection(byte):
    """Stick byte to 0..102/103 as the spec says: at most 127 from the centre, dead zone 25, range 103."""
    return max(min(abs(byte - 128), 127) - DEAD, 0) / RANGE


def turning(t):
    return TURN_LINEAR * t + TURN_FIFTH * t ** 5


def turns_at(psp, want):
    """Whether every frame turns at the wanted rate, and a description."""
    rates = turn_rate(psp)
    ok = all(near(-r, want, 0.001, 1e-4) for r in rates)
    return ok, f"turns {-min(rates):.4f} to {-max(rates):.4f} rad/s, spec {want:.4f}"


def frames(psp, n):
    """(frame time, ground speed over that frame, height) for n of the player's steps."""
    out, last = [], None
    for _ in range(n + 1):
        next_player_step(psp)
        here, dt = vector(psp, POSITION), f32(psp, FRAME_TIME)
        if last:
            out.append((dt, math.dist(here[::2], last[0][::2]) / last[1], here[1]))
        last = here, dt
    return out


def tick(psp, claims):
    start(psp, STAND)
    stick(psp, 0, 1)
    psp.run_for(800_000)
    begin, now, count, last, times = u32(psp, FRAME_CLOCK), 0, 0, None, []
    for _ in range(300):
        psp.run_for(4_000)
        now = u32(psp, FRAME_CLOCK)
        if now != last:
            if last is not None:
                times.append((now - last) / 1e6)
                count += 1
            last = now
    vblank = 1001 / 60000
    print(f"  reported: {count / ((now - begin) / 1e6):.1f} frames per second, {min(times) * 1000:.2f} to {max(times) * 1000:.2f} ms")
    claims.check(max(times) - min(times) > 2e-5 and not any(near(t, k * vblank, absolute=3e-4) for t in times for k in (1, 2)),
                 "frame times vary and none is one or two vertical blanks")
    for extra, want in ((0, None), (30_000, None), (90_000, None), (120_000, 0.125), (2_000_000, 0.125)):
        start(psp, STAND)
        stick(psp, 0, 1)
        psp.run_for(800_000)
        clock = u32(psp, FRAME_CLOCK)
        here = position(psp)
        psp.write(FRAME_CLOCK, struct.pack("<I", clock - extra & 0xFFFFFFFF))
        # Catch the longest frame, then see how far the player went in it.
        longest, moved = 0.0, 0.0
        for _ in range(16):
            psp.run_for(2_000)
            dt = f32(psp, FRAME_TIME)
            if u32(psp, FRAME_CLOCK) not in (clock, clock - extra & 0xFFFFFFFF) and dt > longest:
                longest = dt
            there = position(psp)
            if there != here:
                moved = math.dist(here[::2], there[::2])
                break
        speed = FORWARD * 102 / 103
        claims.check((want is None or near(longest, want, 1e-4)) and near(moved, speed * longest, 0.02),
                     f"clock put back {extra} us: frame time {longest:.5f}, the player moves {moved:.3f} in one step (speed x time {speed * longest:.3f})")


def pad(psp, claims):
    for axis, slots in (("y", (40, 80, 126, 127.5)), ("x", (28, 40, 60, 80, 100, 127))):
        for wanted in slots:
            amount = wanted / 127.5
            start(psp, CROUCH)
            stick(psp, *((0, amount) if axis == "y" else (amount, 0)))
            psp.run_for(1_000_000)
            x, y = psp.read(PAD_STICK, 2)
            if axis == "y":
                value = -vector(psp, LOCAL_VELOCITY)[2]
                want = FORWARD * deflection(y)
                claims.check(near(value, want, 0.002, 0.005), f"stick y byte {y}: forward speed {value:.3f}, spec {want:.3f}")
            else:
                ok, text = turns_at(psp, turning(deflection(x)))
                claims.check(ok, f"stick x byte {x}: {text}")
    for amount, moves in ((28 / 127.5, False), (30 / 127.5, True)):
        for sign in (1, -1):
            start(psp, CROUCH)
            stick(psp, 0, sign * amount)
            psp.run_for(700_000)
            byte = psp.read(PAD_STICK, 2)[1]
            moving = abs(vector(psp, LOCAL_VELOCITY)[2]) > 0.01
            # Squared deflection must pass 0.001: three counts past the dead zone do not, four do.
            claims.check(moving == (deflection(byte) ** 2 > 0.001) == moves, f"stick y byte {byte}: {'moves' if moving else 'does not move'}")
    start(psp, CROUCH)
    stick(psp, 0.15, 1)
    psp.run_for(1_000_000)
    claims.check(not any(turn_rate(psp, 3)), "the dead zone is per axis: a small x does nothing while y is full")


def speeds(psp, claims):
    full = 102 / 103
    cases = ((STAND, 0, 1, False, (0, -FORWARD)), (CROUCH, 0, 1, False, (0, -FORWARD)), (PRONE, 0, 1, False, (0, -PRONE_SPEED)),
             (STAND, 0, -1, False, (0, BACK)), (PRONE, 0, -1, False, (0, PRONE_SPEED)), (STAND, -1, 0, True, (-FORWARD, 0)),
             (PRONE, -1, 0, True, (-PRONE_STRAFE, 0)))
    for state, x, y, left, want in cases:
        start(psp, state)
        buttons(psp, ltrigger=left)
        stick(psp, x, y)
        psp.run_for(700_000)
        v = vector(psp, LOCAL_VELOCITY)
        buttons(psp, ltrigger=False)
        claims.check(all(near(a, b * full, 0.02, 0.3) for a, b in zip((v[0], v[2]), want)),
                     f"{state.stem} stick {x},{y}{' with L' if left else ''}: ({v[0]:.2f}, {v[2]:.2f}), spec ({want[0] * full:.2f}, {want[1] * full:.2f})")
    for state, scale in TURN_SCALE.items():
        start(psp, state)
        stick(psp, 0.75, 0)
        psp.run_for(400_000)
        ok, text = turns_at(psp, scale * turning(deflection(psp.read(PAD_STICK, 2)[0])))
        claims.check(ok, f"{state.stem} standing still, scale {scale:.3f}: {text}")
        stick(psp, 0.75, 1)
        psp.run_for(700_000)
        table = {STAND: 0.6322, CROUCH: 0.6322, PRONE: 0.3161}
        ok, text = turns_at(psp, table[state])
        claims.check(ok, f"{state.stem} moving at full speed, x 0.75: {text}")
    start(psp, STAND)
    stick(psp, 0, 1)
    psp.run_for(300_000)
    buttons(psp, rtrigger=True)
    psp.run_for(700_000)
    v = -vector(psp, LOCAL_VELOCITY)[2]
    buttons(psp, rtrigger=False)
    claims.check(near(v, 0.6 * FORWARD * full, 0.005), f"holding R: forward speed {v:.2f}, spec {0.6 * FORWARD * full:.2f}")


def acceleration(psp, claims):
    for y, target, low, high in ((1, 64.369, 0.28, 0.37), (0.5, 24.61, 0.13, 0.20), (-1, 36.64, 0.19, 0.27)):
        start(psp, CROUCH)
        stick(psp, 0, y)
        run, elapsed, reached, curve = frames(psp, 34), 0.0, None, []
        for dt, speed, _ in run:
            elapsed += dt
            curve.append((round(elapsed * 1000), round(speed, 1)))
            if reached is None and near(speed, target, 0.002):
                reached = elapsed
        print(f"  reported: stick y {y}, (ms, speed): {curve[:28]}")
        claims.check(reached is not None and low < reached < high, f"stick y {y}: full speed after {reached} s, spec {low} to {high}")
    start(psp, CROUCH)
    stick(psp, 0, 1)
    psp.run_for(700_000)
    stick(psp)
    run = frames(psp, 6)
    claims.check(any(s > 60 for _, s, _ in run[:2]) and all(s < 5.5 for _, s, _ in run[2:]),
                 f"released at full speed: {[round(s, 1) for _, s, _ in run]}, under 5.5 within two frames")


def gravity(psp, claims):
    start(psp, STAND)
    here = position(psp)
    psp.write(POSITION, struct.pack("<3f", here[0], here[1] + 150, here[2]))
    fall, last = [], None
    for _ in range(60):
        next_player_step(psp)
        now = vector(psp, WORLD_VELOCITY)[1], vector(psp, POSITION)[1], f32(psp, FRAME_TIME)
        if last:
            # Velocity changes by what this step's frame time gives; the height by the velocity, over the same time.
            fall.append(((now[0] - last[0]) / last[2], (now[1] - last[1]) / last[2] - now[0]))
        last = now
    fall = fall[8:]
    claims.check(all(near(pull, -235, 2e-3) for pull, _ in fall),
                 f"falling accelerates by {min(p for p, _ in fall):.2f} to {max(p for p, _ in fall):.2f}, spec -235")
    claims.check(all(abs(gap) < 0.05 for _, gap in fall), "the new velocity moves the height over the same frame time")
    claims.check(u32(psp, MOVE_STATE) & 31 == 2, "the move state is 2 while falling")


def main(disc):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for part in (tick, pad, speeds, acceleration, gravity):
            print(part.__name__)
            part(psp, claims)
        stick(psp)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: watch_gameplay_player.py ISO")
    sys.exit(main(pathlib.Path(sys.argv[1])))
