#!/usr/bin/env python3
"""Check the rule of command equity of docs/re/ui-missions.md while one of the mission scripts plays a mission.

    watch_ui_equity.py ISO DIR N STATE    plays mission N (2 to 6) as watch_gameplay_missionN.py does, from its start in STATE.
                                          At each claim of it, what is done is read from memory and the points worked out. 2 to 4 minutes.
"""
import importlib
import pathlib
import struct
import sys

import watch_gameplay_common
import watch_gameplay_mission

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_missions import sections  # noqa: E402

SCORE, OBJECTIVE, TASK = 0xD68ACFE2, 0xA0, 0xF0
RESTRAIN, PERSON = 3, 5
SCRIPTED = {3: {0x37240DF2}}  # objectives that a script sets by itself, which give nothing


class Points:
    def __init__(self, entry):
        self.entry = entry
        begin, end, _ = sections(entry)[1]
        self.objectives = [(self.word(at + 0x30), self.word(at + 0x80) & 0xFFFF) for at in range(begin, end, OBJECTIVE)]
        begin, end, _ = sections(entry)[2]
        self.tasks = [(self.word(at + 0xA4), self.word(at) & 0xFFFF, self.word(at + 0x78) & 31) for at in range(begin, end, TASK)]

    def word(self, at):
        return struct.unpack_from("<I", self.entry, at)[0]

    def values(self, ram):
        """Of all variables of the mission: their table has 8 bytes for each, a hash, 24 bits and a tag."""
        wanted = {v for v, _ in self.objectives} | {v for v, *_ in self.tasks} | {SCORE}
        at = next((i for i in range(0x1000000, len(ram) - 8, 8) if struct.unpack_from("<I", ram, i)[0] == SCORE and ram[i + 7] in (9, 10, 0x29)), None)
        out = {}
        if at is not None:
            for i in range(max(at - 0x4000, 0), min(at + 0x4000, len(ram) - 8), 8):
                name, value = struct.unpack_from("<II", ram, i)
                if name in wanted and ram[i + 7] in (2, 9, 10, 0x29):
                    out[name] = value & 0xFFFFFF
        return out

    def worked_out(self, values, scripted):
        done = sum(points for name, points in self.objectives if values.get(name) == 1 and name not in scripted)
        return done + sum(points + (PERSON if kind == RESTRAIN else 0) for name, points, kind in self.tasks if values.get(name) == 1)


def main(disc, directory, number, state):
    results, playing = [], {}
    check, init = watch_gameplay_common.Claims.check, watch_gameplay_mission.Mission.__init__

    def started(self, psp, *rest, **more):
        init(self, psp, *rest, **more)
        playing["mission"], playing["points"] = self, Points(self.data)

    def checked(self, ok, what):
        check(self, ok, what)
        mission = playing.get("mission")
        if mission is not None and mission.level_there():
            values = playing["points"].values(bytes(mission.psp.read(0x08800000, 0x1800000)))
            got, want = values.get(SCORE), playing["points"].worked_out(values, SCRIPTED.get(number, ()))
            results.append(got == want)
            print(f"  {'ok ' if got == want else 'BAD'} equity {got}, worked out {want}", flush=True)

    watch_gameplay_mission.Mission.__init__ = started
    watch_gameplay_common.Claims.check = checked
    importlib.import_module(f"watch_gameplay_mission{number}").main(disc, directory, state)
    print(f"{sum(results)} of {len(results)} points in time fit")
    return 0 if results and all(results) else 1


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit("usage: watch_ui_equity.py ISO DIR N STATE")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]).resolve(), int(sys.argv[3]), pathlib.Path(sys.argv[4]).resolve()))
