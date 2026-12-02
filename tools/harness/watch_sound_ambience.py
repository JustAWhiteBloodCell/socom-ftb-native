#!/usr/bin/env python3
"""Check which loop of the ambient palette plays (docs/re/sound-list.md). GLOBAL.ZDB's APAL entry is in RAM with its fifth word filled
for the record whose loop is on: at the start of each of the 14 missions, and at places of the dam, where it is compared with the top
five bits of the word at 0C of the polygon under the player's feet, as the level has it.

Takes an FTB2 ISO, its extracted files, and the folder of states that the mission watchers save (mission.ppst, chain2 to chain14).
"""
import pathlib
import random
import struct
import sys
import zlib

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_mission import Mission

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
import check_ai_grid as grid  # noqa: E402
from check_gameplay_zrdr import entries  # noqa: E402

OUTDOOR, MOUNTAIN, WAREHOUSE = zlib.crc32(b"~OUTDOOR_AMB"), zlib.crc32(b"~MOUNTAIN_AMB"), zlib.crc32(b"~WRHSE_AMB")
FIRST = struct.pack("<3I", OUTDOOR, 0, 0x512EF130)  # the record of the outdoor loop, as GLOBAL.ZDB has it
RECORD, RECORDS, BEFORE = 24, 27, 3  # it is the fourth
OFFSET = 2  # a polygon's number for the palette counts its records from the third on: 1 is the outdoor one
ROOF, FLOOR = 1 << 26, 1
STARTS = ["mission.ppst"] + [f"chain{i}.ppst" for i in range(2, 15)]


def palette(psp):
    ram = psp.read(0x08800000, 0x01800000)
    at = ram.find(FIRST)
    return None if at < 0 else 0x08800000 + at - BEFORE * RECORD


def records(psp, start):
    return [struct.unpack("<5If", psp.read(start + RECORD * k, RECORD)) for k in range(RECORDS)]


def playing(psp, start):
    return [one[0] for one in records(psp, start) if one[4]]


def floor(world, x, y, z):
    """The number for the palette of the polygon under the feet, or None."""
    below = [(height, polygon) for height, ny, polygon in world.under(x, z) if height <= y + 2 and ny > 0.5]
    return max(below, key=lambda one: one[0])[1][1] >> 27 if below else None


def main(disc, directory, states):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        starts = {}
        for name in STARTS:
            psp.load(states / name)
            stick(psp)
            psp.run_for(500_000)
            start = palette(psp)
            starts[name] = playing(psp, start) if start else None
        psp.load(states / "chain6.ppst")
        stick(psp)
        psp.run_for(500_000)
        start = palette(psp)
        mission = Mission(psp, directory, "DAM_SP")
        world = collision.World(mission.level[1])
        sounds = [one[0] for one in records(psp, start)]
        entry = next(e for p in sorted((directory / "DAM_SP").glob("*.ZDB")) for _, e in entries(p.read_bytes(), b"AIMi"))
        at, end, box, width, depth, cells = next(grid.maps(entry))
        table = grid.rows(entry, at, end, width, depth, cells)
        floors = [(x, z) for z in range(0, depth, 3) for x in range(0, width, 3) if (v := grid.cell(entry, table[0], table[1], x, z)) is not None and v & 0xFF != 0xFF and v >> 10 & 15 == FLOOR]
        places, rng = [], random.Random(2)
        for _ in range(14):
            x, z = rng.choice(floors)
            wx, wz = box[0] + 10 * x + 5, box[2] + 10 * z + 5
            ground = mission.ground(wx, wz)
            if ground is None:
                continue
            for _ in range(4):
                psp.write(mission.player + 0x18, struct.pack("<3f", wx, ground + 1, wz))
                psp.run_for(40_000)
            psp.run_for(1_500_000)
            roofed = bool(grid.cell(entry, table[0], table[1], x, z) & ROOF)
            number = floor(world, wx, ground, wz)
            places.append(((round(wx), round(ground), round(wz)), roofed, playing(psp, start), number))
    for name, on in starts.items():
        print(f"      {name}: {[hex(s) for s in on] if on is not None else 'no palette'}")
    for place, roofed, on, number in places:
        print(f"      dam {place}{' roofed' if roofed else ''}: {[hex(s) for s in on]}, the floor's number {number}")
    claims.check(all(on is not None and len(on) == 1 for on in starts.values()), "at each start one record of the palette is on")
    mountain = sorted(name for name, on in starts.items() if on == [MOUNTAIN])
    claims.check(mountain == ["chain11.ppst", "chain6.ppst"] and all(on == [OUTDOOR] for name, on in starts.items() if name not in mountain), f"the mountain's loop at the starts of {mountain}, the outdoor one at the twelve others")
    claims.check(sum(on == [MOUNTAIN] for _, _, on, _ in places) >= 6 and any(on and on != [MOUNTAIN] for _, roofed, on, _ in places if roofed), "at the dam it changes with the place: mostly the mountain's, another under a roof")
    numbered = [(on, number) for _, _, on, number in places if number]
    claims.check(len(numbered) >= 8 and all(on == [sounds[number + OFFSET]] for on, number in numbered), f"what is on is the record of the number of the polygon under the feet, at {len(numbered)} places")
    claims.check(len({number for _, number in numbered}) >= 2, "control: places of at least two numbers")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_sound_ambience.py ISO DIRECTORY STATES")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
