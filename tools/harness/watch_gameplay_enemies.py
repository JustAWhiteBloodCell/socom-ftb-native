#!/usr/bin/env python3
"""Check where characters stand and walk on the grid, and how fast, against the running game (docs/re/gameplay-ai.md).
Takes an FTB2 ISO, its extracted files, and the starts of the second, third and fifth mission.
"""
import math
import pathlib
import random
import statistics
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_gates import asleep, sees
from watch_gameplay_mission import Mission, entries
from watch_gameplay_sight import HEALTH_AT, place, settled

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_ai_grid import BLOCKED, cell, maps, rows  # noqa: E402

WALK = 9.7  # units a second, of a patrol
RUN = 65.0
PARKED = (-1325.0, 8.0, 435.0)


def grid(directory, folder):
    for path in sorted(directory.rglob("*.ZDB")):
        if folder in str(path) and path.name.upper().startswith("ISLAND"):
            for _, entry in entries(path.read_bytes(), b"AIMi"):
                return entry, [(box, rows(entry, at, end, w, d, n)) for at, end, box, w, d, n in maps(entry)]
    raise LookupError(folder)


def walkable(entry, maps_, x, z):
    """Whether any map has a cell there that is not blocked."""
    for box, table in maps_:
        if table is None or not (box[0] <= x < box[3] and box[2] <= z < box[5]):
            continue
        found, start = table
        value = cell(entry, found, start, int((x - box[0]) / 10), int((z - box[2]) / 10))
        if value is not None and value & 0xFF != BLOCKED:
            return True
    return False


def standing(psp, directory, states, claims):
    for folder, state in states:
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        mission = Mission(psp, directory, folder)
        entry, all_maps = grid(directory, folder)
        places = [mission.where(i) for i in range(2, max(mission.indices.values()) + 1)]
        good = sum(walkable(entry, all_maps, x, z) for x, _, z in places)
        rng = random.Random(2)
        boxes = all_maps[0][0]
        control = sum(walkable(entry, all_maps, rng.uniform(boxes[0], boxes[3]), rng.uniform(boxes[2], boxes[5])) for _ in range(len(places) * 20)) / (len(places) * 20)
        claims.check(good >= 0.97 * len(places), f"{folder}: {good} of {len(places)} characters stand on a cell that is not blocked")
        claims.check(control < 0.8 and good / len(places) > control + 0.1, f"{folder}: control, of random places {control:.2f}")
    return entry, all_maps


def patrols(psp, directory, state, claims):
    """The player is put where some guards are awake and none has noticed it."""
    psp.load(state)
    stick(psp)
    mission = Mission(psp, directory, "AIRPORT_SP")
    mission.parked = PARKED
    mission.heal()
    place(mission, -338.0, 0.5, 401.0)
    psp.run_for(1_000_000)
    mission.heal()
    awake = [i for i in range(7, max(mission.indices.values()) + 1) if not asleep(mission, i)]
    claims.check(len(awake) >= 3, f"{len(awake)} guards are awake")
    tracks = {i: [mission.where(i)] for i in awake}
    begin, times = psp.status()["us"], [0.0]
    for step in range(400):
        psp.run_for(100_000)
        times.append((psp.status()["us"] - begin) / 1e6)
        for i in awake:
            tracks[i].append(mission.where(i))
        if step % 20 == 0:
            mission.heal()
    entry, all_maps = grid(directory, "AIRPORT_SP")
    walking, samples, off = [], 0, 0
    for track in tracks.values():
        for (a, b), (t0, t1) in zip(zip(track, track[1:]), zip(times, times[1:])):
            speed = math.dist(a[::2], b[::2]) / (t1 - t0)
            if 3 < speed < 15:
                walking.append(speed)
            samples += 1
            off += not walkable(entry, all_maps, b[0], b[2])
    claims.check(len(walking) > 200 and abs(statistics.median(walking) - WALK) < 0.6, f"walking guards go {statistics.median(walking):.1f} a second, {len(walking)} samples")
    claims.check(off < 0.01 * samples, f"they are on cells that are not blocked: {samples - off} of {samples}")


def closing(psp, directory, state, claims):
    """A guard that stands still sees the player, who does not move and is kept alive."""
    with_path = state.with_name("enemies.ppst")
    try:
        mission, guard = settled(psp, directory, state, with_path, Claims())
        if mission is None:
            claims.check(False, "no guard of the wanted kind")
            return
        mission.parked = PARKED
        ends, speeds, unseen = [], [], 0
        for angle in (0.0, 0.35, -0.35, 0.7, -0.7, 0.2):
            for away in (45, 80, 120):
                psp.load(with_path)
                stick(psp)
                there, turn = mission.where(guard), math.atan2(*(-v for v in struct.unpack("<3f", psp.read(mission.object_at(guard) + 0xB0, 12))[::2]))
                x, z = there[0] + away * math.sin(turn + angle), there[2] + away * math.cos(turn + angle)
                y = mission.ground(x, z, there[1])
                if y is None or abs(y - there[1]) > 6 or mission.room(x, z, y) < 4:
                    continue
                place(mission, x, y + 0.5, z)
                at, last, fast, noticed = mission.object_at(0) + HEALTH_AT, mission.where(guard), 0.0, False
                for step in range(200):
                    psp.run_for(100_000)
                    if step < 60 and step % 6 == 0:
                        noticed = noticed or sees(mission, guard, 0) == 1
                    psp.write(at, struct.pack("<f", 1.0))
                    now = mission.where(guard)
                    fast = max(fast, math.dist(last[::2], now[::2]) / 0.1)
                    last = now
                end = math.dist((x, z), last[::2])
                if not noticed:
                    unseen += 1
                    continue
                ends.append((away, round(math.dist(there[::2], (x, z))), round(end)))
                speeds.append(fast)
                if len(ends) >= 9:
                    break
        near = sum(e[2] < 30 for e in ends)
        print(f"      (asked, distance, distance after 20 s): {ends}")
        claims.check(len(ends) >= 5 and near >= 0.75 * len(ends), f"of the {len(ends)} times it noticed the player (and {unseen} not), after 20 s it is within 30 in {near}")
        claims.check(statistics.median(speeds) > 40, f"it runs, at most {statistics.median(speeds):.0f} a second (median of the runs), walking is {WALK}")
    finally:
        with_path.unlink(missing_ok=True)


def main(disc, directory, second, third, fifth):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        print("standing", flush=True)
        standing(psp, directory, (("POPPY_FIELD_SP", second), ("HEROIN_COMPLEX_SP", third), ("AIRPORT_SP", fifth)), claims)
        print("patrols", flush=True)
        patrols(psp, directory, fifth, claims)
        print("closing", flush=True)
        closing(psp, directory, fifth, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit("usage: watch_gameplay_enemies.py ISO DIRECTORY SECOND THIRD FIFTH")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
