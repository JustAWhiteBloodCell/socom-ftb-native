#!/usr/bin/env python3
"""Check how air strikes and supply drops are called through the binoculars, and what comes of a drop (docs/re/gameplay-missions.md).

Takes an FTB2 ISO, its extracted files, the start of the fifth mission, and how many places to try a call at (30 if not given).
"""
import math
import pathlib
import random
import re
import struct
import sys
import time

import watch_gameplay_collision as collision
from psp import launch
from watch_gameplay_common import Claims, buttons, f32, position, stick, u32
from watch_gameplay_mission import Mission
from watch_gameplay_mission5 import unhurt

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
import check_ai_grid as grid  # noqa: E402
from check_gameplay_collision import nodes as grid_nodes, word as level_word, worlds as grid_worlds  # noqa: E402
from check_gameplay_zrdr import entries  # noqa: E402

FOLDER = "AIRPORT_SP"
# Of the binoculars: how many strikes are left, how much of the bar is filled, for how long the button is held, how long it has to be, and
# what the range says. The drop's follow the strike's.
TEXT, LEFT, BAR, HELD, WHOLE = 0x08D3EB24, 0x08D3EB48, 0x08D3EB50, 0x08D3EB60, 0x08D3EB64
DROP, DROP_BAR = 8, 12  # more in the words for a drop
TABLE, ROW, FIRE = 0x09B94640, 20, 0x40
ROOFED, FLOOR = 1 << 26, 1
HEALTH_AT = 0xA48
CRATE, SHOWN, LOCAL = 0x3C5470BE, 0x98, 0x10  # the node of a drop's crate: animated_supplycrate; where a node says if it is shown, and its matrix


class Glass:
    def __init__(self, psp, directory, state):
        self.psp, self.state = psp, state
        self.again()
        self.mission = Mission(psp, directory, FOLDER)
        for path in sorted(directory.rglob("*.ZDB")):
            if path.parent.name == FOLDER:
                for _, entry in entries(path.read_bytes(), b"AIMi"):
                    self.entry, self.map = entry, next(grid.maps(entry))
        at, end, self.box, self.width, self.depth, cells = self.map
        self.table = grid.rows(self.entry, at, end, self.width, self.depth, cells)
        self.enemies = [i for i in sorted(self.mission.indices.values()) if i > 1 and u32(psp, self.mission.object_at(i) + 0xD8) >> 28 == 4]

    def again(self):
        self.psp.load(self.state)
        stick(self.psp)
        self.psp.run_for(400_000)

    def look(self):
        psp = self.psp
        buttons(psp, left=True)
        psp.run_for(500_000)
        buttons(psp, triangle=True)
        psp.run_for(120_000)
        buttons(psp, triangle=False, left=True)
        psp.run_for(200_000)
        buttons(psp, left=False)
        psp.run_for(1_500_000)

    def range(self):
        said = re.match(r"\s*([\d.]+)m", self.psp.read(TEXT, 12).split(b"\0")[0].decode("latin-1"))
        return float(said[1]) * 10 if said else None

    def cell(self, x, z):
        cx, cz = int((x - self.box[0]) // 10), int((z - self.box[2]) // 10)
        return grid.cell(self.entry, self.table[0], self.table[1], cx, cz) if 0 <= cx < self.width and 0 <= cz < self.depth else None

    def target(self):
        here, turn, away = position(self.psp), collision.yaw(self.psp), self.range()
        return (here[0] + away * math.sin(turn), here[2] + away * math.cos(turn)) if away else None


def time_of_call(glass, claims):
    psp = glass.psp
    glass.again()
    glass.look()
    claims.check(u32(psp, LEFT) == 1 and f32(psp, WHOLE) == 3.0 and f32(psp, WHOLE + DROP) == 3.0, "one is left, and the button is to be held for 3 s, for either")
    target = glass.target()
    buttons(psp, cross=True)
    filled = []
    for _ in range(5):
        psp.run_for(500_000)
        filled.append((f32(psp, HELD), f32(psp, BAR)))
    claims.check(all(abs(b - h / 3) < 0.01 for h, b in filled) and abs(filled[-1][0] - 2.5) < 0.1, f"held, the bar fills with the time: {[(round(h, 2), round(b, 2)) for h, b in filled]}")
    buttons(psp, cross=False)
    psp.run_for(300_000)
    claims.check(u32(psp, LEFT) == 1, "let go of sooner nothing is spent")
    glass.again()
    glass.look()
    buttons(psp, cross=True)
    psp.run_for(3_080_000)
    buttons(psp, cross=False)
    begun = psp.status()["us"]
    claims.check(u32(psp, LEFT) == 0 and -17.1 < f32(psp, HELD) < -16.5, f"then it is spent, and the time goes back to {f32(psp, HELD):.1f}")
    return target, begun


def shots(glass, claims, begun):
    psp, address = glass.psp, struct.unpack("<5I", glass.psp.read(TABLE + ROW * FIRE, ROW))[3]
    psp.client.call("cpu.breakpoint.add", address=address, enabled=True, log=False)
    end, out = begun + 18_000_000, []
    while psp.status()["us"] < end:
        psp.client.call("cpu.runUntilTime", us=end)
        while not psp.status()["stepping"]:
            time.sleep(0.0005)
        if psp.status()["pc"] == address:
            out.append((psp.status()["us"] - begun) / 1e6)
            psp.run_for(200)
    psp.client.call("cpu.breakpoint.remove", address=address)
    gaps = [b - a for a, b in zip(out, out[1:])]
    claims.check(len(out) > 60 and 5.5 < out[0] < 6.5 and all(0.08 < g < 0.15 for g in gaps), f"this mission's kind fires {len(out)} times, from {out[0] if out else 0:.1f} to {out[-1] if out else 0:.1f} s after")


def killed(glass, claims):
    psp, mission = glass.psp, glass.mission
    glass.again()
    glass.look()
    target, here, turn = glass.target(), position(psp), collision.yaw(psp)
    buttons(psp, cross=True)
    psp.run_for(3_080_000)
    buttons(psp, cross=False)
    spots, free = {}, list(glass.enemies)
    for away in (60, 120, 180, 240, 320):
        for degrees in range(0, 360, 45):
            x, z = target[0] + away * math.sin(math.radians(degrees)), target[1] + away * math.cos(math.radians(degrees))
            ground = mission.ground(x, z)
            if free and ground is not None:
                spots[free.pop(0)] = away, (x, ground + 1, z)
    back = here[0] - 250 * math.sin(turn), here[1] + 3, here[2] - 250 * math.cos(turn)
    begun, died = psp.status()["us"], {}
    while psp.status()["us"] - begun < 13_000_000:
        unhurt(mission)
        for index, (_, place) in spots.items():
            if index not in died:
                psp.write(mission.object_at(index) + 0x18, struct.pack("<3f", *place))
        psp.write(mission.object_at(0) + 0x18, struct.pack("<3f", *back))
        psp.run_for(100_000)
        for index in spots:
            if index not in died and f32(psp, mission.object_at(index) + HEALTH_AT) <= 0:
                died[index] = (psp.status()["us"] - begun) / 1e6
    by = {away: (sum(spots[i][0] == away for i in died), sum(s[0] == away for s in spots.values())) for away in (60, 120, 180, 240, 320)}
    near = [sum(by[a][k] for a in (60, 120)) for k in (0, 1)]
    claims.check(near[0] >= 0.7 * near[1] and by[240][0] <= 2 and by[320][0] == 0, f"enemies put round the target, and dead of them, by how far off: {by}")


def dropped(glass, claims):
    """A drop: its own bar, and its crate, which falls to the target; when it is down nobody moves."""
    psp, mission = glass.psp, glass.mission
    entry, base = mission.level[1], mission.level[2]
    crate = next(node for root in grid_worlds(entry) for node, _ in grid_nodes(entry, root) if level_word(entry, node + 4) == CRATE)
    glass.again()
    glass.look()
    target = glass.target()
    buttons(psp, square=True)
    psp.run_for(3_080_000)
    buttons(psp, square=False)
    psp.run_for(100_000)
    claims.check(-17.1 < f32(psp, HELD + DROP) < -16.5 and f32(psp, HELD) == 0, f"a drop has its own time, {f32(psp, HELD + DROP):.1f}; the strike's is {f32(psp, HELD):.1f}")
    begun, seen, moved = psp.status()["us"], [], []
    people = sorted(mission.indices.values())
    before = {i: mission.where(i) for i in people}
    while psp.status()["us"] - begun < 21_000_000:
        psp.run_for(250_000)
        at = struct.unpack("<3f", psp.read(base + crate + LOCAL + 48, 12))
        seen.append(((psp.status()["us"] - begun) / 1e6, u32(psp, base + crate + SHOWN) & 1, at))
        now = {i: mission.where(i) for i in people}
        moved.append((seen[-1][0], sum(math.dist(before[i], now[i]) > 1 for i in people)))
        before = now
    shown = [t for t, on, _ in seen if on]
    high = max((at[1] for _, on, at in seen if on), default=0)
    last = next((at for _, on, at in reversed(seen) if on), None)
    off = math.hypot(last[0] - target[0], last[2] - target[1]) if last and target else 1e9
    claims.check(shown and 8.5 < shown[0] < 9.6 and 16.2 < shown[-1] < 17.4, f"the crate is shown from {shown[0] if shown else 0:.1f} to {shown[-1] if shown else 0:.1f} s after the call")
    claims.check(high > 600 and off < 60, f"it falls from {high:.0f} up to {off:.0f} from the target")
    still = [n for t, n in moved if t > (shown[-1] if shown else 99) + 0.6]
    claims.check(still and not any(still), f"once it is down nobody moves, in {len(still)} looks")


def refused(glass, claims, count):
    psp, rng, seen = glass.psp, random.Random(1), []
    for index in glass.enemies:
        glass.mission.kill(index)
    psp.run_for(2_000_000)
    quiet = glass.state.with_name("mission5-quiet.ppst")
    psp.save(quiet)
    floors = [(x, z) for z in range(glass.depth) for x in range(glass.width) if (v := grid.cell(glass.entry, glass.table[0], glass.table[1], x, z)) is not None and v >> 10 & 15 == FLOOR and v >> 27 >= 2]
    for _ in range(4 * count):
        if len(seen) >= count:
            break
        x, z = rng.choice(floors)
        x, z = glass.box[0] + 10 * x + 5, glass.box[2] + 10 * z + 5
        ground = glass.mission.ground(x, z)
        if ground is None:
            continue
        psp.load(quiet)
        stick(psp)
        psp.run_for(60_000)
        glass.mission.go(x, z, ground, 300_000)
        if abs(position(psp)[1] - ground) > 6:
            continue
        collision.face(psp, rng.uniform(-3, 3))
        glass.look()
        target = glass.target()
        if target is None:
            continue
        here = position(psp)
        bars = []
        for button, word in (("cross", BAR), ("square", BAR + DROP_BAR)):
            buttons(psp, **{button: True})
            psp.run_for(400_000)
            bars.append(f32(psp, word) > 0.05)
            buttons(psp, **{button: False})
            psp.run_for(300_000)
        roofed = [(v := glass.cell(*at)) is None or bool(v & ROOFED) for at in (target, (here[0], here[2]))]
        seen.append((*bars, *roofed))
    quiet.unlink()
    right, own = sum(a != t for a, _, t, _ in seen), sum(a != o for a, _, _, o in seen)
    claims.check(len(seen) >= 0.8 * count and all(a == b for a, b, _, _ in seen), f"at {len(seen)} places a strike and a drop are both taken or both not: {sum(a for a, *_ in seen)} taken")
    claims.check(right >= 0.95 * len(seen) and own < right, f"not where the cell of the target has bit 26, or there is none: right for {right}; control, the player's own cell: {own}")


def main(disc, directory, state, count=30):
    claims = Claims()
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        glass = Glass(psp, directory, state)
        _, begun = time_of_call(glass, claims)
        shots(glass, claims, begun)
        killed(glass, claims)
        dropped(glass, claims)
        glass.again()
        refused(glass, claims, count)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission_called.py ISO DIRECTORY STATE [PLACES]")
    sys.exit(main(*(pathlib.Path(x).resolve() for x in sys.argv[1:4]), *map(int, sys.argv[4:])))
