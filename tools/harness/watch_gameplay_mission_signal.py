#!/usr/bin/env python3
"""Check what SIGNAL (97) does to someone (docs/re/gameplay-script.md): an enemy of the eighth mission beside the player is given
nothing, SIGNAL 2, or SIGNAL 2 and 4 s later SIGNAL 3, and watched for 10 s: whether the player is hit and whether they move.

Takes an FTB2 ISO, its extracted files, and the start of the eighth mission.
"""
import math
import pathlib
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, f32, stick
from watch_gameplay_gates import ask
from watch_gameplay_mission import BY_INDEX, PARAM, command
from watch_gameplay_mission8 import FOLDER, Play

SIGNAL, ALERT, EQUAL = 0x97, 7, 2
HEALTH_AT = 0xA48
FIRST, ENEMIES = 15, (15, 16, 25, 17)  # the first enemy, and those that are tried
LOOKS, LOOK, THEN = 40, 250_000, 16  # 10 s in looks of 0.25 s; SIGNAL 3 after the sixteenth


def signal(value, index):
    return command(SIGNAL, 0, 0, value, BY_INDEX, index, 0, 0, 0, 0)


def watched(psp, directory, state, who, given):
    """(how alarmed they were, the looks in which the player was hit, those in which they moved)."""
    psp.load(state)
    stick(psp)
    psp.run_for(400_000)
    mission = Play(psp, directory, FOLDER).mission

    def level():
        found = [v for v in range(7) if ask(mission, command(PARAM, 2, 0, EQUAL << 16 | ALERT, v, BY_INDEX, who)) & 1]
        return found[0] if len(found) == 1 else None

    def whole():
        for index in (0, 1):
            psp.write(mission.object_at(index) + HEALTH_AT, struct.pack("<f", 1000.0))

    for index in range(FIRST, max(mission.indices.values()) + 1):
        if index != who:
            mission.kill(index)
    psp.run_for(300_000)
    x, y, z = mission.where(who)
    for k in range(8):
        px, pz = x + 30 * math.sin(k * math.pi / 4), z + 30 * math.cos(k * math.pi / 4)
        if mission.room(px, pz, y, 6) >= 2:
            break
    mission.go(px, pz, y, 60_000)
    for _ in range(40):
        psp.run_for(150_000)
        whole()
        if level() == 4:
            break
    alarmed = level()
    if given:
        ask(mission, signal(2, who))
    hit, moved, was = [], [], mission.where(who)
    for look in range(LOOKS):
        psp.run_for(LOOK)
        hit.append(f32(psp, mission.object_at(0) + HEALTH_AT) < 1000)
        whole()
        now = mission.where(who)
        moved.append(math.dist(was, now) > 1)
        was = now
        if given == "again" and look == THEN - 1:
            ask(mission, signal(3, who))
    return alarmed, hit, moved


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        runs = {(who, given): watched(psp, directory, state, who, given) for who in ENEMIES for given in (None, "once", "again")}
    acting = [who for who in ENEMIES if any(runs[who, None][1]) or any(runs[who, None][2])]
    claims.check(len(acting) == len(ENEMIES), f"control: without it each of them hits the player or moves: {acting}")
    still = [who for who in ENEMIES if not any(runs[who, "once"][1]) and not any(runs[who, "once"][2])]
    claims.check(still == list(ENEMIES), f"SIGNAL 2: none of them hits the player or moves in 10 s, whether alarmed or not ({[runs[w, None][0] for w in ENEMIES]}): {still}")
    held = [who for who in ENEMIES if not any(runs[who, "again"][1][:THEN]) and not any(runs[who, "again"][2][:THEN])]
    back = [who for who in ENEMIES if any(runs[who, "again"][1][THEN:]) or any(runs[who, "again"][2][THEN:])]
    claims.check(held == list(ENEMIES) and back == list(ENEMIES), f"SIGNAL 3 after it: until then still ({held}), and after it they act again ({back})")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_gameplay_mission_signal.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
