#!/usr/bin/env python3
"""Check the conditions and orders that missions 1 to 4 wait for (docs/re/gameplay-ai.md): INSTATE, STATE and INVIEW.

Takes an FTB2 ISO, its extracted files, and three states: the start of the third mission, the one before the capture in the fourth
that watch_gameplay_mission4.py saves, and the start of the fifth. Runs the game's own routine for a command on operands made here.
"""
import math
import pathlib
import random
import struct
import sys
import zlib

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, position, stick
from watch_gameplay_mission import BY_INDEX, SAVED, SCRATCH, Mission, command
from watch_gameplay_operands import HANDLER, TABLE

INSTATE, INVIEW, STATE, PARAM = 0x87, 0x88, 0x9A, 0x8E
SURRENDERED, RESTRAINED, EQUAL, ASLEEP = 6, 0x16, 2, 5
HALF_ANGLE, BEHIND, ASIDE = 40.5, 45.0, 3.99
SAMPLES = 150


def ask(mission, order):
    """Runs a command's routine in a script's frame, and gives what it answers."""
    psp = mission.psp
    number, = struct.unpack_from("<H", order)
    routine = struct.unpack("<5I", psp.read(TABLE + HANDLER * number, HANDLER))[3]
    psp.run_to(mission.waiter)
    saved = {r: psp.register(r) for r in SAVED}
    old = psp.read(SCRATCH, 128)
    psp.write(SCRATCH, order)
    psp.set_register("a0", SCRATCH)
    psp.set_register("pc", routine)
    psp.run_to(saved["ra"])
    answer = psp.register("v0")
    psp.write(SCRATCH, old)
    for register, value in saved.items():
        psp.set_register(register, value)
    psp.set_register("pc", mission.waiter)
    return answer


def who(index):
    return BY_INDEX, index


def in_state(mission, index, state):
    return ask(mission, command(INSTATE, 0, 0, state, *who(index))) & 1


def sees(mission, viewer, target):
    return ask(mission, command(INVIEW, 0, 0, 0, 0, *who(viewer), *who(target))) & 1


def surrender(mission, index):
    ask(mission, command(STATE, 0, 0, SURRENDERED, *who(index), 0, 0, 0, 0, 0, 0, *struct.unpack("<3I", b"surrender\0\0\0"), 0))


def asleep(mission, index):
    return ask(mission, command(PARAM, 0, 0, EQUAL << 16 | ASLEEP, 1, *who(index))) & 1


def begin(psp, directory, state, folder):
    psp.load(state)
    stick(psp)
    psp.run_for(300_000)
    return Mission(psp, directory, folder)


def restrained(psp, directory, state, claims):
    mission = begin(psp, directory, state, "HEROIN_COMPLEX_SP")
    first, second = (mission.indices[zlib.crc32(b"gr_Pop_I%02d_Dyn_0" % n)] for n in (1, 2))
    claims.check(not any(in_state(mission, i, RESTRAINED) for i in (0, first, second)), "nobody is in state 16 (hexadecimal)")
    for index in range(5, max(mission.indices.values()) + 1):
        if index not in (first, second):
            mission.kill(index)
            psp.run_for(60_000)
    mission.heal()
    done = mission.restrain(first)
    claims.check(done and in_state(mission, first, RESTRAINED) == 1, "the one that was restrained is")
    claims.check(not any(in_state(mission, i, RESTRAINED) for i in (0, second)), "control, the player and the other are not")
    psp.run_for(6_000_000)
    claims.check(in_state(mission, first, RESTRAINED) == 1 and in_state(mission, first, SURRENDERED) == 0, "it still is 6 s later, and is not in state 6")


def surrenders(psp, directory, state, claims):
    def man_near():
        mission = begin(psp, directory, state, "VILLA_SP")
        man = mission.indices[zlib.crc32(b"Hangman1_Dyn_0")]
        x, y, z = mission.where(man)
        spots = [(mission.room(x + 60 * math.sin(k * math.pi / 4), z + 60 * math.cos(k * math.pi / 4), y), x + 60 * math.sin(k * math.pi / 4), z + 60 * math.cos(k * math.pi / 4)) for k in range(8)]
        _, px, pz = max(spots)
        mission.go(px, pz, y, 400_000)
        return mission, man

    mission = begin(psp, directory, state, "VILLA_SP")
    man = mission.indices[zlib.crc32(b"Hangman1_Dyn_0")]
    claims.check(asleep(mission, man) == 1, "a character far from the player has parameter 5 at 1")
    surrender(mission, man)
    psp.run_for(2_500_000)
    claims.check(in_state(mission, man, SURRENDERED) == 0, "and an order to surrender does nothing to it")
    mission, man = man_near()
    claims.check(asleep(mission, man) == 0, "near the player it is 0")
    psp.run_for(2_500_000)
    claims.check(in_state(mission, man, SURRENDERED) == 0, "control, left alone it does not surrender")
    mission, man = man_near()
    surrender(mission, man)
    psp.run_for(2_500_000)
    claims.check(in_state(mission, man, SURRENDERED) == 1, "with the order STATE 6 it is in state 6")


def blocked(triangles, a, b):
    """Whether the segment meets a triangle between its ends."""
    d = [q - p for p, q in zip(a, b)]
    for p0, p1, p2 in triangles:
        e1, e2 = [q - p for p, q in zip(p0, p1)], [q - p for p, q in zip(p0, p2)]
        h = (d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0])
        det = sum(p * q for p, q in zip(e1, h))
        if abs(det) < 1e-9:
            continue
        s = [p - q for p, q in zip(a, p0)]
        u = sum(p * q for p, q in zip(s, h)) / det
        if not 0 <= u <= 1:
            continue
        q = (s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0])
        v = sum(p * r for p, r in zip(d, q)) / det
        t = sum(p * r for p, r in zip(e2, q)) / det
        if v >= 0 and u + v <= 1 and 0.01 < t < 0.99:
            return True
    return False


def view(psp, directory, state, claims):
    """The player looks at the teammate, which is put at random places around."""
    mission = begin(psp, directory, state, "AIRPORT_SP")
    for index in range(7, max(mission.indices.values()) + 1):
        mission.kill(index)
        psp.run_for(40_000)
    triangles = [(p[3][0], p[3][i], p[3][i + 1]) for p in mission.world.polygons for i in range(1, len(p[3]) - 1)]
    rng, seen = random.Random(11), []
    for spot in ((-900, -150), (300, -400)):
        mission.heal()
        mission.go(*spot, 0.0, 800_000)
        here, turn = position(psp), collision.yaw(psp)
        for _ in range(SAMPLES // 2):
            angle = turn + rng.uniform(-math.pi, math.pi) if rng.random() < 0.2 else turn + rng.uniform(-1.4, 1.4)
            away = rng.uniform(8, 420)
            for _ in range(2):
                psp.write(mission.object_at(1) + 0x18, struct.pack("<3f", here[0] + away * math.sin(angle), here[1] + 0.5, here[2] + away * math.cos(angle)))
                psp.run_for(34_000)
            there = mission.where(1)
            dx, dz = there[0] - here[0], there[2] - here[2]
            ahead, right = dx * math.sin(turn) + dz * math.cos(turn), dz * math.sin(turn) - dx * math.cos(turn)
            free = not blocked(triangles, (here[0], here[1] + 16, here[2]), (there[0], there[1] + 12, there[2]))
            seen.append((ahead, right, free, sees(mission, 0, 1)))
    wedge = [abs(math.degrees(math.atan2(r - ASIDE, a + BEHIND))) < HALF_ANGLE for a, r, _, _ in seen]
    good = sum((w and f) == bool(s) for w, (_, _, f, s) in zip(wedge, seen))
    claims.check(good >= 0.97 * len(seen), f"in view is in the wedge and not behind a wall: {good} of {len(seen)}")
    hidden = sum(1 for _, _, f, s in seen if not f and s)
    claims.check(hidden == 0 and sum(not f for *_, f, _ in seen) > 10, f"none of the {sum(not f for *_, f, _ in seen)} behind a wall is in view")
    plain = sum(w == bool(s) for w, (*_, s) in zip(wedge, seen))
    narrow = sum((abs(math.degrees(math.atan2(r - ASIDE, a + 17.75))) < 32.5 and f) == bool(s) for a, r, f, s in seen)
    claims.check(plain < good and narrow < good, f"controls: without walls {plain}, with the camera's own place and angle {narrow}")
    far = [(a * a + r * r) ** 0.5 for a, r, _, s in seen if s]
    claims.check(max(far) > 350, f"no limit of distance was met, the farthest seen is {max(far):.0f} away")


def main(disc, directory, third, capture, fifth):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for part, state in ((restrained, third), (surrenders, capture), (view, fifth)):
            print(part.__name__, flush=True)
            part(psp, directory, state, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit("usage: watch_gameplay_gates.py ISO DIRECTORY THIRD CAPTURE FIFTH")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
