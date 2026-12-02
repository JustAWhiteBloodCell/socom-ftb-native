#!/usr/bin/env python3
"""Check how often steps are heard, and what landing sounds like (docs/re/sound-list.md). A sound of a bank is seen as it begins by a watch on reads of its record
of 12 bytes in the bank's block in RAM, the level's bank here; reads less than 0.12 s apart are one step. The player runs, then crawls,
in the fifth mission, the teammate asleep, and is put above the ground at some heights.

Takes an FTB2 ISO, its extracted files, and the start of the fifth mission.
"""
import pathlib
import statistics
import struct
import sys
import time

from psp import launch
from watch_gameplay_common import Claims, buttons, position, stick
from watch_gameplay_mission import Mission

FOLDER, BANK = "AIRPORT_SP", "SOUNDS/A_P3A.BNK"
SOUND, NAMES_AT, NAME = 12, 0x98, 20
REGISTERS = ['zero', 'at', 'v0', 'v1', 'a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3', 't4', 't5', 't6', 't7', 's0', 's1', 's2', 's3', 's4', 's5', 's6', 's7',
             't8', 't9', 'k0', 'k1', 'gp', 'sp', 'fp', 'ra']
ASLEEP, STANCE_AT, PRONE = 5, 0x618, 3
SAME, STEPS = 0.12, ('.STEP_', '.STEALTH_', '.CRAWL_')


class Bank:
    """Reads of the records of a bank's sounds, as names."""

    def __init__(self, psp, path):
        data = path.read_bytes()
        at, size = struct.unpack_from("<2I", data, 8)
        block = data[at:at + size]
        count, names = struct.unpack_from("<H", block, 0x16)[0], struct.unpack_from("<I", block, 0x38)[0]
        self.names = {}
        for place in range(names + NAMES_AT, len(block) - NAME + 1, NAME):
            text, index = struct.unpack_from("<16sI", block, place)
            if text.split(b"\0")[0]:
                self.names[index] = text.split(b"\0")[0].decode()
        ram = psp.read(0x08800000, 0x01800000)
        found = [i for i in range(len(ram)) if ram.startswith(b"SBlk", i) and ram[i + 0xC:i + 0x10] == block[0xC:0x10] and ram[i + 0x16:i + 0x1C] == block[0x16:0x1C]] if b"SBlk" in ram else []
        self.psp, self.base, self.size = psp, 0x08800000 + found[0] + 0x40 if found else None, count * SOUND
        if self.base:
            self.on()

    def on(self):
        self.psp.client.call("memory.breakpoint.add", address=self.base, size=self.size, read=True, write=False, enabled=True, log=False)

    def off(self):
        self.psp.client.call("memory.breakpoint.remove", address=self.base, size=self.size)

    def run(self, microseconds):
        psp, out = self.psp, []
        end = psp.status()["us"] + microseconds
        while True:
            psp.client.call("cpu.runUntilTime", us=end)
            while not psp.status()["stepping"]:
                time.sleep(0.0005)
            now = psp.status()
            if now["us"] >= end:
                return out
            word = struct.unpack("<I", psp.read(now["pc"], 4))[0]
            offset = word & 0xFFFF
            offset -= 0x10000 if offset & 0x8000 else 0
            base = word >> 21 & 31
            address = (psp.register(REGISTERS[base]) if base else 0) + offset
            if self.base <= address < self.base + self.size:
                out.append((now["us"] / 1e6, self.names.get((address - self.base) // SOUND, "")))
            self.off()
            psp.run_for(20)
            self.on()


def steps(heard, kinds=STEPS):
    """Times of steps: what is read close together is one."""
    out = []
    for when, name in heard:
        if name.startswith(kinds):
            if out and when - out[-1][0] < SAME:
                out[-1][1].add(name)
            else:
                out.append((when, {name}))
    return out


def main(disc, directory, state):
    claims = Claims()
    runs = {}
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        for taps, name in ((2, "upright"), (1, "prone")):
            psp.load(state)
            stick(psp)
            psp.run_for(300_000)
            mission = Mission(psp, directory, FOLDER)
            mission.set_param(1, ASLEEP, 1)
            psp.run_for(300_000)
            bank = Bank(psp, directory / BANK)
            for _ in range(taps):
                buttons(psp, triangle=True)
                bank.run(100_000)
                buttons(psp, triangle=False)
                bank.run(1_200_000)
            stance = struct.unpack("<I", psp.read(mission.player + STANCE_AT, 4))[0]
            bank.run(300_000)
            stick(psp, 0, 1)
            heard = bank.run(5_000_000)
            stick(psp)
            bank.off()
            # Going down to the ground has steps of its own; a crawl is what is heard of it.
            found = steps(heard, ('.CRAWL_',) if name == "prone" else STEPS)
            gaps = [b[0] - a[0] for a, b in zip(found, found[1:])]
            runs[name] = (stance, gaps, sorted({n for _, names in found for n in names}))
        drops = {}
        for height in (3, 8, 30, 60):
            psp.load(state)
            stick(psp)
            psp.run_for(300_000)
            mission = Mission(psp, directory, FOLDER)
            mission.set_param(1, ASLEEP, 1)
            psp.run_for(200_000)
            x, y, z = position(psp)
            bank = Bank(psp, directory / BANK)
            bank.run(500_000)
            psp.write(mission.player + 0x18, struct.pack("<3f", x, y + height, z))
            heard = bank.run(2_000_000)
            bank.off()
            drops[height] = steps([(t, n) for t, n in heard if not n.startswith("~")], (".",))
    for height, found in drops.items():
        print(f"      down from {height}: {[sorted(names) for _, names in found]}")
    for name, (stance, gaps, names) in runs.items():
        print(f"      {name} (stance {stance}): {len(gaps)} gaps, median {statistics.median(gaps) if gaps else 0:.2f} s; {[round(g, 2) for g in gaps]} {names}")
    upright, prone = runs["upright"], runs["prone"]
    claims.check(upright[0] != PRONE and prone[0] == PRONE, "control: the player is upright, then prone")
    claims.check(len(upright[1]) >= 10 and 0.27 <= statistics.median(upright[1]) <= 0.33, "running, a step every 0.3 s")
    claims.check(len(prone[1]) >= 3 and 0.7 <= statistics.median(prone[1]) <= 0.86, "crawling, every 0.78 s, by its own sounds")
    landed = [height for height, found in drops.items() if len(found) == 1 and any(n.endswith("_JUMP") for n in found[0][1]) and not any(n.startswith(".FALL_") for n in found[0][1])]
    claims.check(landed == [8, 30, 60] and not drops[3], f"coming down is heard once, as the jumping sound and not the falling one, from {landed}; from 3 nothing")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_sound_steps.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
