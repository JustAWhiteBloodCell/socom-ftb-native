#!/usr/bin/env python3
"""Check the rule of command equity and local influence of docs/re/ui-missions.md while one of the mission scripts plays a mission.

    watch_ui_equity.py ISO DIR N STATE    plays mission N (2, 3, 4, 6, 7 or 13) as watch_gameplay_missionN.py does, from its start in STATE.
                                          At each claim of it, what is done is read from memory and what it earns worked out. At the end
                                          the player's two numbers must have risen by it. 2 to 10 minutes.
"""
import importlib
import pathlib
import struct
import sys

import watch_gameplay_common
import watch_gameplay_mission

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_missions import sections  # noqa: E402

SCORE, IMPACT, OBJECTIVE, TASK = 0xD68ACFE2, 0x58A49F06, 0xA0, 0xF0  # the first two are variables of the game's
TAKE, RESTRAIN = 2, 3
EQUITY = 0x08D185F4  # the player's, and 4 further the influence
SCRIPTED = {3: {0x37240DF2}}  # objectives that a script sets by itself, which give nothing


def halves(word):
    """Command equity and local influence."""
    return word & 0xFFFF, (word >> 16) - (0x10000 if word >> 31 else 0)


class Points:
    def __init__(self, entry):
        self.entry = entry
        begin, end, _ = sections(entry)[1]
        self.worth = [(self.word(at + 0x30), halves(self.word(at + 0x80))) for at in range(begin, end, OBJECTIVE)]
        begin, end, _ = sections(entry)[2]
        for at in range(begin, end, TASK):
            own, person = halves(self.word(at)), halves(self.word(at + 0x44)) if self.word(at + 0x78) & 31 in (TAKE, RESTRAIN) else (0, 0)
            self.worth.append((self.word(at + 0xA4), (own[0] + person[0], own[1] + person[1])))

    def word(self, at):
        return struct.unpack_from("<I", self.entry, at)[0]

    def values(self, ram):
        """Of all variables of the mission: their table has 8 bytes for each, a hash, 24 bits and a tag. The hash of one is elsewhere too, so the place with most of them."""
        wanted = {v for v, _ in self.worth} | {SCORE, IMPACT}
        at, best = -1, {}
        while (at := ram.find(struct.pack("<I", SCORE), at + 1)) >= 0:
            if at % 4:
                continue
            out = {}
            for i in range(at % 8 + max(at // 8 * 8 - 0x4000, 0), min(at + 0x4000, len(ram) - 8), 8):
                name, value = struct.unpack_from("<II", ram, i)
                if name in wanted:
                    out[name] = value & 0xFFFFFF
            best = max(best, out, key=len)
        return best

    def worked_out(self, values, scripted):
        done = [both for name, both in self.worth if values.get(name) == 1 and name not in scripted]
        return sum(a for a, _ in done), sum(b for _, b in done)


def main(disc, directory, number, state):
    results, playing = [], {}
    check, init = watch_gameplay_common.Claims.check, watch_gameplay_mission.Mission.__init__

    def mine(psp):
        equity, influence = struct.unpack("<Ii", psp.read(EQUITY, 8))
        return equity & 0xFFFFFF, influence

    def say(ok, what):
        results.append(ok)
        print(f"  {'ok ' if ok else 'BAD'} {what}", flush=True)

    def started(self, psp, *rest, **more):
        init(self, psp, *rest, **more)
        playing["mission"], playing["points"], playing["before"] = self, Points(self.data), mine(psp)

    def checked(self, ok, what):
        check(self, ok, what)
        mission = playing.get("mission")
        if mission is not None and mission.level_there():
            values = playing["points"].values(bytes(mission.psp.read(0x08800000, 0x1800000)))
            got, want = (values.get(SCORE), values.get(IMPACT)), playing["points"].worked_out(values, SCRIPTED.get(number, ()))
            playing["last"] = want
            say(got == want, f"equity and influence {got}, worked out {want}")
        elif mission is not None:
            playing["after"] = mine(mission.psp)

    watch_gameplay_mission.Mission.__init__ = started
    watch_gameplay_common.Claims.check = checked
    importlib.import_module(f"watch_gameplay_mission{number}").main(disc, directory, state)
    risen = tuple(a - b for a, b in zip(playing["after"], playing["before"])) if "after" in playing else None
    say(risen == playing.get("last"), f"the player's two numbers rose by {risen}")
    say(playing.get("last", (0, 0))[0] > 0, "something was earned")
    print(f"{sum(results)} of {len(results)} fit")
    return 0 if results and all(results) else 1


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit("usage: watch_ui_equity.py ISO DIR N STATE")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]).resolve(), int(sys.argv[3]), pathlib.Path(sys.argv[4]).resolve()))
