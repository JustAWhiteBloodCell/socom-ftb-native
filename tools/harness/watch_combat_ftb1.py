#!/usr/bin/env python3
"""Check what docs/re/weapons.md, "Fireteam Bravo 1", says of what a hit of the player's M4A1 takes from an enemy. Takes an
FTB1 ISO and a state of CHILE_VILLAGE in which the player has the rifle raised (as for watch_effects_ftb1.py). An enemy is
put 30 ahead of the player; the view is raised by free look (right, then the stick up for so long) to hit a leg, the torso
or the head, and the parts, armour and health are read from the enemy's object before and after each shot. Then, from the same
state, the player walks on 3.3 s and waits until the mission's hints stop the game, and each is closed with cross (which also fires,
as it does once they are gone); the sentries ahead come, and the player's own object is read each frame for their hits.
"""
import pathlib
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, buttons, stick

POSITION = 0x08D55360  # the player's (gameplay-player.md)
# An enemy of the first mission, by its points left; its whole is 18 after, armour 30, health 48, and its place 960 and
# 8B8 before (both are written).
ENEMY = 0x09B8FAA8
AHEAD = 30.0  # +x is ahead in this state
SHOT = 35.0  # the M4A1's: 35 points x 1000 thousandths x 1000 thousandths
STOPS, WEARS = 0.5, 0.25  # of armour, as the spec has it
PLAYER = 0x09B73928  # the player's object, as an enemy's laid out
SHARE = 0.65  # of what its armour does not stop, the player takes


def body(psp, at=ENEMY):
    v = struct.unpack("<19f", psp.read(at, 76))
    return list(v[:6]), list(v[12:18]), v[18]


def shots(psp, state, raised, count):
    """The enemy's body before and after each of count shots, with the view raised for so many ms."""
    psp.load(state)
    stick(psp)
    psp.run_for(33_000)
    x, y, z = struct.unpack("<3f", psp.read(POSITION, 12))
    for back in (0x960, 0x8B8):
        psp.write(ENEMY - back, struct.pack("<3f", x + AHEAD, y, z))
    if raised:
        psp.press("right", frames=4, run_us=200_000)
        stick(psp, 0, 1.0)
        psp.run_for(raised * 1000)
        stick(psp)
    psp.run_for(200_000)
    out = [body(psp)]
    for _ in range(count):
        buttons(psp, cross=True)
        psp.run_for(60_000)
        buttons(psp, cross=False)
        psp.run_for(500_000)
        out.append(body(psp))
    return out


def hits_taken(psp, state):
    """The player's body at each frame it changed, from the first."""
    psp.load(state)
    stick(psp)
    psp.run_for(33_000)
    stick(psp, 0, 1.0)
    psp.run_for(3_300_000)
    stick(psp)
    psp.run_for(23_000_000)
    seen = [body(psp, PLAYER)]
    for _ in range(8):
        for frame in range(90):
            if frame in (0, 6):
                buttons(psp, cross=frame == 0)
            psp.run_for(16_667)
            now = body(psp, PLAYER)
            if now != seen[-1]:
                seen.append(now)
    return seen


def near(a, b):
    return abs(a - b) < 0.01


def main(disc, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        before, after = shots(psp, state, 0, 1)
        parts, armour, health = after
        print(f"      a leg: {before} -> {after}")
        hit = [i for i in (4, 5) if parts[i] < before[0][i]]
        claims.check(len(hit) == 1 and parts[hit[0]] == 0, "aimed low, one leg loses all its points")
        claims.check(near(parts[3], before[0][3] - (SHOT - before[0][hit[0] if hit else 4])) and armour == before[1], "the rest is taken from the torso, not through its armour")
        claims.check(near(health, parts[3] / before[0][3]), "health is the torso's points over its whole")

        seen = shots(psp, state, 250, 2)
        for (p0, a0, _), (p1, a1, h1) in zip(seen, seen[1:]):
            print(f"      the torso: {p0[3]:.4f} armour {a0[3]:.4f} -> {p1[3]:.4f} armour {a1[3]:.4f}")
            stopped = a0[3] * STOPS
            claims.check(near(p1[3], p0[3] - (SHOT - stopped)), f"armour of {a0[3]:.3f} takes {STOPS} of itself off the hit")
            claims.check(near(a1[3], a0[3] - stopped * WEARS), f"and loses {WEARS} of what it took")
            claims.check(all(near(p1[i], min(p0[i], 7 * h1)) for i in (1, 2, 4, 5)), "the limbs have at most their whole times the new health")

        (p0, a0, _), (p1, a1, h1) = shots(psp, state, 450, 1)
        print(f"      raised further: {p0} -> {p1}, armour {a1[3]:.4f}, health {h1}")
        torso = p0[3] - (SHOT - a0[3] * STOPS)
        claims.check(p1[0] == 0 and h1 == 0, "one round takes the head's points, and who has none is dead")
        claims.check(near(p1[3], torso - (SHOT - p0[0])) and near(a1[3], a0[3] - a0[3] * STOPS * WEARS),
                     "it went through the torso first: a torso hit, then the head's, whose rest the torso takes")

        seen = hits_taken(psp, state)
        claims.check(len(seen) == 3, f"the player is hit twice by the sentries: {len(seen) - 1} changes")
        for (p0, a0, _), (p1, a1, h1) in zip(seen, seen[1:]):
            print(f"      the player's torso: {p0[3]:.4f} armour {a0[3]:.4f} -> {p1[3]:.4f} armour {a1[3]:.4f}, health {h1:.4f}")
            taken = p0[3] - p1[3]
            claims.check(p1[0] == p0[0] and a1[:3] + a1[4:] == a0[:3] + a0[4:], "a torso hit: the head's points and the other armour are kept")
            claims.check(near(taken, SHARE * (SHOT - a0[3])), f"armour of {a0[3]:.3f} takes all of itself off a round of 35, and the player {SHARE} of the rest")
            claims.check(near(a1[3], a0[3] - WEARS * (SHOT - taken)), f"armour loses {WEARS} of all the player did not take")
            claims.check(near(h1, p1[3] / 210) and all(near(p1[i], 14 * h1) for i in (1, 2, 4, 5)), "health and limbs as an enemy's")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_combat_ftb1.py ISO STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
