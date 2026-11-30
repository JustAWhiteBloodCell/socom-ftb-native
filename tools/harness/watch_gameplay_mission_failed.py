#!/usr/bin/env python3
"""What fails a mission, and how long after it the level leaves memory.

Takes an FTB2 ISO, its extracted files, and the states at the start of the second and third mission that
watch_gameplay_mission.py and watch_gameplay_mission2.py save.
"""
import pathlib
import sys
import zlib

from psp import launch
from watch_gameplay_common import Claims, buttons, f32, position
from watch_gameplay_mission import HEALTH, Mission, bits
from watch_gameplay_gates import begin

HEALTH_AT, PLAYER, MATE, STEP = 0xA48, 0, 1, 250_000


def leaves(psp, mission, limit):
    """Seconds until the level has left memory, or None."""
    for k in range(int(limit * 1e6 / STEP)):
        psp.run_for(STEP)
        if not mission.level_there():
            return (k + 1) * STEP / 1e6
    return None


def first_of(mission, name, numbers):
    return next(mission.indices[h] for n in numbers if (h := zlib.crc32(name % n)) in mission.indices)


def main(disc, directory, second, third):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)

        def case(state, folder, who, limit, between=lambda m: None):
            mission = begin(psp, directory, state, folder)
            if who is not None:
                mission.kill(who(mission))
            between(mission)
            return leaves(psp, mission, limit)

        def poppy(who, limit, **more):
            return case(second, "POPPY_FIELD_SP", who, limit, **more)

        def stood_by(mission):
            """Beside the teammate, with Square held."""
            x, _, z = mission.where(MATE)
            mission.stand_by(mission.where(MATE), (8, 12))
            buttons(psp, square=True)
            psp.run_for(6_000_000)
            buttons(psp, square=False)
            print(f"    beside the teammate at {[round(v) for v in position(psp)]}, they at {round(x)}, {round(z)}: health {f32(psp, mission.object_at(MATE) + HEALTH_AT):.2f}")

        def healed(mission):
            psp.run_for(10_000_000)
            mission.set_param(MATE, HEALTH, bits(1.0))

        got = poppy(None, 32)
        claims.check(got is None, f"nobody killed: the level stays 32 s ({got})")
        for _ in range(2):
            got = poppy(lambda m: PLAYER, 12)
            claims.check(got is not None and 7 <= got <= 8.5, f"the player: it leaves after {got}")
        times = [poppy(lambda m: MATE, 40) for _ in range(2)]
        claims.check(all(t is not None and 26 <= t <= 27.5 for t in times), f"the teammate: it leaves after {times}")
        got = poppy(lambda m: MATE, 32, between=healed)
        claims.check(got is not None and 16 <= got <= 17.5, f"the teammate's health set to 1 by a script's command after 10 s: it leaves after {got} more all the same")
        got = poppy(lambda m: MATE, 32, between=stood_by)
        claims.check(got is not None and got <= 20, f"Square held for 6 s beside the teammate: it leaves after {got} more all the same")
        hostage = lambda m: first_of(m, b"gr_Host_%s", [b"%s%02d_Dyn_0" % (c.encode(), n) for c in "ABCDEF" for n in range(1, 5)])  # noqa: E731
        times = [poppy(hostage, 24) for _ in range(2)]
        claims.check(all(t is not None and 13 <= t <= 15 for t in times), f"a hostage of a primary objective: it leaves after {times}")
        got = case(third, "HEROIN_COMPLEX_SP", lambda m: first_of(m, b"gr_Pop_I%02d_Dyn_0", (1, 2)), 32)
        claims.check(got is None, f"one whose death fails a secondary objective: the level stays 32 s ({got})")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit("usage: watch_gameplay_mission_failed.py ISO DIR MISSION2_STATE MISSION3_STATE")
    sys.exit(main(sys.argv[1], *[pathlib.Path(a).resolve() for a in sys.argv[2:]]))
