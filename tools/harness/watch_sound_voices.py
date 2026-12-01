#!/usr/bin/env python3
"""Check what people say when (docs/re/sound-list.md). Takes an FTB2 ISO, its extracted files, and a state of the second mission's start.

Every request to say something passes one routine, which is given a person and a number. It is watched there, whether it is heard or not.
"""
import math
import pathlib
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims
from watch_gameplay_gates import begin
from watch_gameplay_mission import SAVED, SCRATCH

sys.dont_write_bytecode = True

SAY, PART, GAPS = 0x089F173C, 0x08AE8EE4, 0x08CF5DBC
FOLDER = "POPPY_FIELD_SP"
DOWN, MOVES, REPLY, HURT, DEATH, CONTACT, FIRES = 14, 12, 40, 44, 46, 49, 52


class Said:
    def __init__(self, mission):
        self.mission, self.psp = mission, mission.psp
        self.people = {mission.object_at(i): i for i in range(len(mission.indices))}

    def run(self, us):
        """[(who, what)] of a time, with the player kept alive."""
        psp, out = self.psp, []
        psp.client.call("cpu.breakpoint.add", address=SAY, enabled=True, log=False)
        end = psp.status()["us"] + us
        while (left := end - psp.status()["us"]) > 0:
            psp.client.call("cpu.runUntilTime", relativeUs=left)
            while not psp.status()["stepping"]:
                pass
            if psp.status()["pc"] == SAY:
                mind = psp.register("a0")
                person, = struct.unpack("<I", psp.read(mind, 4))
                out.append((self.people.get(mind, self.people.get(person)), psp.register("a1")))
        psp.client.call("cpu.breakpoint.remove", address=SAY)
        return out


def parts(mission):
    psp, out = mission.psp, []
    for eighth in range(8):
        angle = math.radians(45 * eighth)
        psp.run_to(mission.waiter)
        saved, old = {r: psp.register(r) for r in SAVED}, psp.read(SCRATCH, 16)
        psp.write(SCRATCH, struct.pack("<4f", math.sin(angle), 0, -math.cos(angle), 0))
        psp.set_register("a0", SCRATCH)
        psp.set_register("pc", PART)
        psp.run_to(saved["ra"])
        out.append(psp.register("v0"))
        psp.write(SCRATCH, old)
        for register, value in saved.items():
            psp.set_register(register, value)
        psp.set_register("pc", mission.waiter)
    return out


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        mission = begin(psp, directory, state, FOLDER)
        gaps = struct.unpack("<86f", psp.read(GAPS, 4 * 86))
        wanted = {DOWN: 15, HURT: 1.25, DEATH: 1.5, CONTACT: 20, FIRES: 45, 57: 10, 78: 10, REPLY: 0, MOVES: 0, **{16 + i: 20 for i in range(8)}}
        claims.check(all(gaps[i] == v for i, v in wanted.items()), "nobody says the same again for so long, by what it is")
        claims.check(parts(mission) == list(range(8)), "the eighths of the compass begin at -z and go on to +x")
        for buttons, what in ((("up", "cross"), MOVES), (("down", "cross"), REPLY)):
            mission = begin(psp, directory, state, FOLDER)
            said, out = Said(mission), []
            for button in ("circle", *buttons):
                for down, us in ((True, 120_000), (False, 350_000)):
                    psp.client.call("input.buttons.send", buttons={button: down})
                    out += said.run(us)
            out += said.run(300_000)
            claims.check((1, what) in out, f"the teammate answers {buttons[0]} with {what}: {out}")
        # The teammate fights, as one that has been told of enemies does.
        mission = begin(psp, directory, state, FOLDER)
        said, out, count = Said(mission), [], len(mission.indices)
        start = mission.where(0)
        near = sorted((math.dist(mission.where(i), start), i) for i in range(2, count) if mission.where(i))
        for _, enemy in near[2:7]:
            mission.stand_by(mission.where(enemy), (150, 250))
            for _ in range(30):
                mission.heal()
                out += said.run(400_000)
        by = {what: {who for who, said_ in out if said_ == what} for what in {w for _, w in out}}
        claims.check(by.get(DOWN) == {1} and by.get(FIRES) == {1}, "only the teammate says 14 and 52")
        dead = [i for i, (who, what) in enumerate(out) if what == DEATH and who != 1]
        claims.check(len(dead) > 0 and all((1, DOWN) in out[i:i + 4] for i in dead), f"{len(dead)} died, and the teammate says 14 after each")
        claims.check(all(any(one == (who, HURT) for one in out) for who, what in out if what == DEATH), "who dies was hurt before")
        claims.check(any(what == CONTACT and who != 1 for who, what in out) and any(16 <= what < 24 for what in by), "an enemy says 49, and the teammate one of 16 to 23")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_sound_voices.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
