#!/usr/bin/env python3
"""Play the first mission to its end from what the disc says about it, and check docs/re/gameplay-missions.md on the way.

Takes an FTB2 ISO, its extracted files, and the states that watch_gameplay_state.py makes. Moves the player, kills the
enemies a task names with a script command, and plants the charge with the game's own button.
"""
import math
import pathlib
import struct
import sys
import zlib

import watch_gameplay_collision as collision
from psp import USER_RAM, launch
import watch_gameplay_common
from watch_gameplay_ai import CHARACTERS, name_hash
from watch_gameplay_common import STAND, Claims, buttons, position, start, stick, u32
from watch_gameplay_operands import HANDLER, TABLE, WAIT_UNTIL, bits, command
from watch_gameplay_script import memory

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
import check_gameplay_collision as level_nodes  # noqa: E402
from check_gameplay_missions import ELIMINATE, REGION, areas, groups, objectives, tasks  # noqa: E402
from check_gameplay_zrdr import entries  # noqa: E402

DEMOLISH, SCRIPT = 8, 0
SCRATCH = USER_RAM + 0x17FF000  # the last page, unused by the game
SAVED = ("a0", "a1", "a2", "a3", "ra", "sp", "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "fp", "gp")
PARAM, HEALTH, SET, BY_INDEX = 0x8E, 2, 0xB, 2
REACH = 20  # from 26 units the charge was not offered
SCORE = 0x0986D4DC
AMBUSH = 0x05E85EC0  # the region that the script of the ambush waits for the player in
PRIMARY = [f"pobj{i}" for i in (1, 2, 3, 4)]


class Mission:
    def __init__(self, psp, directory, folder, file=None):
        self.psp, self.directory = psp, directory
        # A folder may have another mission's file: VILLAGE_SP1 has SP1.ZDB.
        names = {f"{folder}/{file}"} if file else {f"{folder}/SP{n}.ZDB" for n in ("", "1", "2")}
        path = next(p for p in sorted(directory.rglob("*")) if any(str(p).upper().replace("\\", "/").endswith(n) for n in names))
        data = path.read_bytes()
        self.data = next(e for _, e in entries(data, b"MSNd"))
        self.level = collision.loaded_level(psp, directory)
        self.world = collision.World(self.level[1])
        ram = memory(psp)
        self.variables = {}
        for hashes in objectives(self.data):
            for value in hashes[:1]:
                at = [i for i in range(0x1000000, len(ram) - 8, 4) if ram[i:i + 4] == struct.pack("<I", value) and ram[i + 7] in (9, 0x29, 0xA) and ram[i + 6] == 0]
                if len(at) == 1:
                    self.variables[value] = USER_RAM + at[0] + 4
        self.parked = None  # where heal() puts the teammate back to, so that it does not join a fight
        self.handler = struct.unpack("<5I", psp.read(TABLE + HANDLER * PARAM, HANDLER))[3]
        self.waiter = struct.unpack("<5I", psp.read(TABLE + HANDLER * WAIT_UNTIL, HANDLER))[3]
        self.player = u32(psp, u32(psp, CHARACTERS))
        watch_gameplay_common.use_player(self.player)
        region = next(e for _, e in entries(data, b"AIMm"))
        boxes = [struct.unpack_from("<6f", region, 0x50 + 0x20 * i) for i in range(8)]
        self.maps = []
        for box in boxes:
            if not all(math.isfinite(v) and (v == 0 or abs(v) > 1e-3) and abs(v) < 1e5 for v in box) or box[0] >= box[3] or box[2] >= box[5]:
                break
            self.maps.append(box[:3])
        self.regions = {}
        for at in range(0, len(region) - 32, 4):
            number, size, flags = struct.unpack_from("<3I", region, at)
            named = region[at + 16:at + 32].split(b"\0")[0]
            wide, deep = size & 0xFFFF, size >> 16
            if number & 63 < len(self.maps) and (flags == 0 or flags >> 28 == 0xF and not flags & 0x0FFFFF00) and 0 < wide < 400 and 0 < deep < 400 and len(named) > 2 and named.isascii() and named.decode().isprintable():
                self.regions.setdefault(number, (wide, deep))
        self.indices = {}
        begin, end = u32(psp, CHARACTERS), u32(psp, CHARACTERS + 4)
        for i, at in enumerate(struct.unpack(f"<{(end - begin) // 4}I", psp.read(begin, end - begin))):
            self.indices[name_hash(psp, at)] = i

    def level_there(self):
        """Whether corners of some polygons are where they were. They are never changed by loading."""
        entry, base = self.level[1], self.level[2]
        sample = self.world.polygons[:: max(1, len(self.world.polygons) // 20)]
        places = [struct.unpack_from("<I", entry, p[0] + 0x14)[0] for p in sample]
        return sum(self.psp.read(base + at, 48) == entry[at:at + 48] for at in places) > len(places) // 2

    def value(self, hashed):
        return u32(self.psp, self.variables[hashed]) & 0xFFFFFF

    def campaign_value(self, hashed):
        """A variable by the hash of its name, whoever owns it."""
        ram = memory(self.psp)
        at = [i for i in range(0x1000000, len(ram) - 8, 4) if ram[i:i + 4] == struct.pack("<I", hashed) and ram[i + 7] in (9, 0x29, 0xA) and ram[i + 6] == 0]
        return struct.unpack_from("<I", ram, at[0] + 4)[0] & 0xFFFFFF if len(at) == 1 else None

    def all_values(self):
        return {h: self.value(h) for h in self.variables}

    def ground(self, x, z, near=None):
        found = [f for f in self.world.under(x, z) if f[1] > 0.85 and collision.material(f[2]) != collision.WADED]
        if not found:
            return None
        return (max(found, key=lambda f: f[0]) if near is None else min(found, key=lambda f: abs(f[0] - near)))[0]

    def room(self, x, z, near, steep=3):
        """Distance from the body's middle to the nearest wall, or 0 where there is no floor at about that height."""
        y = self.ground(x, z, near)
        if y is None or abs(y - near) > steep:
            return 0.0
        return min((collision.closest((x, y + 6.0 + up, z), p[3]) for p in self.world.near(x, z, 16) for up in (0, 8)
                    if abs((collision.normal(p[3]) or (0, 1, 0))[1]) < 0.7), default=99.0)

    def go(self, x, z, near=None, microseconds=1_500_000):
        y = self.ground(x, z, near)
        # More than once: after a long way down the body is swept from where it was, and lands on what is above.
        for _ in range(8):
            self.psp.write(self.player + 0x18, struct.pack("<3f", x, y + 0.5, z))
            self.psp.run_for(40_000)
        # A body put at the floor sometimes hangs 2.6 above it and cannot walk. Dropped from higher, it lands.
        for up in (8, 14, 20, 30):
            self.psp.run_for(250_000)
            if position(self.psp)[1] - y < 1.5:
                break
            self.psp.write(self.player + 0x18, struct.pack("<3f", x, y + up, z))
            self.psp.run_for(500_000)
        stick(self.psp, 0, 0.3)
        self.psp.run_for(microseconds // 2)
        stick(self.psp)
        self.psp.run_for(microseconds // 2)

    def region_middle(self, number, near=None):
        """A place in a region with ground under it. The low six bits of its number say on which map it is."""
        wide, deep = self.regions[number]
        x0, z0 = (number & 0x7FFFF) >> 6, number >> 19
        left, _, top = self.maps[number & 63]
        spots = [(abs(i - 6) + abs(j - 6), left + 10 * (x0 + wide * i / 12), top + 10 * (z0 + deep * j / 12)) for i in range(1, 12) for j in range(1, 12)]
        return next((x, z) for _, x, z in sorted(spots) if self.ground(x, z, near) is not None)

    def kill(self, index):
        """Runs the script command that sets health to 0, inside a script's own frame, on a character."""
        psp = self.psp
        psp.run_to(self.waiter)
        saved = {r: psp.register(r) for r in SAVED}
        old = psp.read(SCRATCH, 64)
        psp.write(SCRATCH, command(PARAM, 0, 0, SET << 16 | HEALTH, bits(0.0), BY_INDEX, index))
        psp.set_register("a0", SCRATCH)
        psp.set_register("pc", self.handler)
        psp.run_to(saved["ra"])
        psp.write(SCRATCH, old)
        for register, value in saved.items():
            psp.set_register(register, value)
        psp.set_register("pc", self.waiter)

    def members(self, task):
        """Characters that a task of kind 11 names, as they are in this run."""
        names, found = list(groups(self.data)), []
        for area in list(tasks(self.data))[task][3]:
            for group in {g for one in list(areas(self.data))[area][1] for g in one}:
                found += [self.indices[h] for k in range(12) if (h := zlib.crc32(names[group] + b"_Dyn_%d" % k)) in self.indices]
        return sorted(found)


    def set_param(self, index, number, value):
        """The script command PARAM, on a character by its index."""
        psp = self.psp
        psp.run_to(self.waiter)
        saved = {r: psp.register(r) for r in SAVED}
        old = psp.read(SCRATCH, 64)
        psp.write(SCRATCH, command(PARAM, 0, 0, SET << 16 | number, value, BY_INDEX, index))
        psp.set_register("a0", SCRATCH)
        psp.set_register("pc", self.handler)
        psp.run_to(saved["ra"])
        psp.write(SCRATCH, old)
        for register, number_there in saved.items():
            psp.set_register(register, number_there)
        psp.set_register("pc", self.waiter)

    def heal(self):
        """The player and the teammate, whose death also ends the mission."""
        self.set_param(0, HEALTH, bits(1.0))
        self.set_param(1, HEALTH, bits(1.0))
        if self.parked:
            self.psp.write(self.object_at(1) + 0x18, struct.pack("<3f", *self.parked))

    def shown(self, names):
        """{name: (shown now, place)} of nodes of the level, as the game has them."""
        entry, wanted, out = self.level[1], {zlib.crc32(n.encode()): n for n in names}, {}
        for root in level_nodes.worlds(entry):
            for node, matrix in level_nodes.nodes(entry, root):
                name = wanted.get(level_nodes.word(entry, node + 4))
                if name:
                    out[name] = bool(u32(self.psp, self.level[2] + node + 0x98) & 1), matrix[12:15]
        return out

    def stand_by(self, place, distances, ticks=24):
        """Goes to the roomiest spot of those around a place, and faces it."""
        x, y, z = place
        around = [(x + r * math.sin(k * 2 * math.pi / ticks), z + r * math.cos(k * 2 * math.pi / ticks)) for k in range(ticks) for r in distances]
        room, px, pz = max((self.room(px, pz, y), px, pz) for px, pz in around)
        self.go(px, pz, y, 800_000)
        self.face(x, z)

    def pick_up(self, name):
        """Taps Square at several heights from the roomiest places around a shown node, until it is no longer shown."""
        x, y, z = self.shown([name])[name][1]
        around = [(x + r * math.sin(k * math.pi / 6), z + r * math.cos(k * math.pi / 6)) for k in range(12) for r in (8, 12, 15)]
        for room, px, pz in sorted(((self.room(px, pz, y - 8), px, pz) for px, pz in around), reverse=True)[:8]:
            if room <= 0:
                break
            self.go(px, pz, y - 8, 800_000)
            self.heal()
            self.face(x, z)
            self.turn_free_look()
            self.pitch(-20)
            for _ in range(4):
                self.tap(square=True)
                self.psp.run_for(1_500_000)
                if not self.shown([name])[name][0]:
                    break
                self.pitch(-12)
            self.turn_free_look()
            if not self.shown([name])[name][0]:
                return True
        return False

    def face(self, x, z):
        here = position(self.psp)
        collision.face(self.psp, math.atan2(x - here[0], z - here[2]))
        self.psp.run_for(400_000)

    def tap(self, **button):
        """150 ms. A press of 200 ms or more of Square does not plant a charge (watch_gameplay_ranges.py)."""
        buttons(self.psp, **button)
        self.psp.run_for(150_000)
        buttons(self.psp, **{k: False for k in button})

    def turn_free_look(self):
        buttons(self.psp, right=True)
        self.psp.run_for(120_000)
        buttons(self.psp, right=False)
        self.psp.run_for(250_000)

    def pitch(self, degrees):
        stick(self.psp, 0, math.copysign(1, degrees))
        self.psp.run_for(int(abs(degrees) / 60 * 1e6))
        stick(self.psp)
        self.psp.run_for(200_000)

    def restrain(self, index):
        """Walks up to a character and restrains it. Tries places until it lies down, around where it is at the time."""
        for attempt in range(14):
            x, y, z = self.where(index)
            around = [(x + r * math.sin(k * math.pi / 8), z + r * math.cos(k * math.pi / 8)) for k in range(16) for r in (11, 14, 17)]
            places = sorted(((-self.room(px, pz, y, 10), px, pz) for px, pz in around if self.room(px, pz, y, 10) > 0))
            if not places:
                self.psp.run_for(1_000_000)
                continue
            _, px, pz = places[attempt % len(places)]
            self.go(px, pz, y, 700_000)
            self.heal()
            x, y, z = self.where(index)
            if math.dist(position(self.psp), (x, y, z)) > 24:
                # It has run on while the player was put down.
                turn = collision.yaw(self.psp)
                if self.room(x - 12 * math.sin(turn), z - 12 * math.cos(turn), y, 10) <= 0:
                    continue
                self.ahead(index)
            else:
                self.face(x, z)
            self.heal()
            self.tap(square=True)
            for _ in range(8):  # it takes its time, and the character may shoot meanwhile
                self.psp.run_for(600_000)
                self.heal()
                if self.stance(index) == 3:
                    return True
                # An armed one is struck down by the first press, thrown up to 40 away, and gets up after 1.8 s.
                if self.stance(index) == 16:
                    for _ in range(4):
                        if self.stance(index) != 16:
                            break
                        self.ahead(index)
                        self.tap(square=True)
                        self.psp.run_for(200_000)
        return False

    def ahead(self, index, distance=12):
        """Puts the player where the character is straight ahead, which needs no time for turning."""
        x, y, z = self.where(index)
        turn = collision.yaw(self.psp)
        px, pz = x - distance * math.sin(turn), z - distance * math.cos(turn)
        floor = self.ground(px, pz, y)
        for _ in range(2):
            self.psp.write(self.player + 0x18, struct.pack("<3f", px, (y if floor is None or abs(floor - y) > 10 else floor) + 0.5, pz))
            self.psp.run_for(40_000)

    def object_at(self, index):
        return u32(self.psp, u32(self.psp, CHARACTERS) + 4 * index)

    def where(self, index):
        return struct.unpack("<3f", self.psp.read(self.object_at(index) + 0x18, 12))

    def stance(self, index):
        return u32(self.psp, self.object_at(index) + 0x618)

    def score(self):
        """The number that rises with every step done. Found by comparing memory around two photos."""
        return u32(self.psp, SCORE)

    def photograph(self, place, done, distance=45):
        """Binoculars, and Circle at several heights, from each side with a floor near the place's height, until done()."""
        x, y, z = place
        sides = []
        for k in range(8):
            px, pz = x + distance * math.sin(k * math.pi / 4), z + distance * math.cos(k * math.pi / 4)
            floor = self.ground(px, pz, y - 20)
            if floor is not None and abs(floor - (y - 20)) < 25:
                sides.append((abs(floor - (y - 20)), px, pz, floor))
        for _, px, pz, floor in sorted(sides):
            self.go(px, pz, floor, 700_000)
            self.heal()
            self.face(x, z)
            buttons(self.psp, left=True)
            self.psp.run_for(500_000)
            self.tap(triangle=True)
            self.psp.run_for(200_000)
            buttons(self.psp, left=False)
            self.psp.run_for(1_500_000)
            here = position(self.psp)
            self.pitch(math.degrees(math.atan2(y - here[1] - 14, math.hypot(x - here[0], z - here[2]))) + 20)
            for _ in range(6):
                self.tap(circle=True)
                self.psp.run_for(1_800_000)
                if done():
                    break
                self.pitch(-5)
            buttons(self.psp, triangle=True)
            self.psp.run_for(1_200_000)
            buttons(self.psp, triangle=False)
            self.psp.run_for(1_200_000)
            if done():
                return True
        return False


def squad(mission, prefix):
    return sorted(mission.indices[h] for k in range(12) if (h := zlib.crc32(b"gr_Pop_%s_Dyn_%d" % (prefix, k))) in mission.indices)


def deploy_next(psp, next_state):
    """From the screen that says a mission was saved to the start of the one the menus offer first."""
    for _ in range(4):
        psp.press("cross", 6, 4_000_000)
    for _ in range(3):
        psp.press("right", 6, 1_500_000)
    psp.press("cross", 6, 45_000_000)
    psp.save(next_state)
    print(f"  reported: the next mission's start is in {next_state}")


def named_node(mission, hashed):
    for root in level_nodes.worlds(mission.level[1]):
        for node, matrix in level_nodes.nodes(mission.level[1], root):
            if level_nodes.word(mission.level[1], node + 4) == hashed:
                return matrix[12:15]
    return None


def main(disc, directory, next_state=None):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        mission = Mission(psp, directory, "MOUNTAIN_SP")
        task_list = list(tasks(mission.data))
        listed = {name: next(o for o in objectives(mission.data) if o[0] == zlib.crc32(name.encode())) for name in PRIMARY}
        first = {name: task_list[o[5][0][0]] for name, o in listed.items()}
        kinds = [first[n][1] for n in PRIMARY]
        claims.check(kinds == [REGION, ELIMINATE, DEMOLISH, SCRIPT], f"the disc says the four primary objectives are tasks of kind {kinds}")
        h = {n: zlib.crc32(n.encode()) for n in PRIMARY}
        claims.check(mission.level_there(), "the level is in memory")
        claims.check(all(mission.value(v) == 0 for v in h.values()), "all four start at 0")

        before = mission.all_values()
        mission.go(position(psp)[0] + 30, position(psp)[2] + 30)
        psp.run_for(3_000_000)
        claims.check(mission.all_values() == before, "control, moving a little elsewhere changes no objective")
        mission.go(*mission.region_middle(first["pobj1"][2][0]))
        psp.run_for(3_000_000)
        claims.check(mission.value(h["pobj1"]) == 1 and mission.value(h["pobj2"]) == 0, "kind 12: in its region, pobj1 is done, the others are not")

        village = mission.members(listed["pobj2"][5][0][0])
        claims.check(len(village) >= 4, f"kind 11: pobj2 names {len(village)} characters of this run: {village}")
        for index in village[:-1]:
            mission.kill(index)
            psp.run_for(700_000)
        psp.run_for(2_000_000)
        claims.check(mission.value(h["pobj2"]) == 0, "with one left it is not done")
        mission.kill(village[-1])
        psp.run_for(3_000_000)
        claims.check(mission.value(h["pobj2"]) == 1, "with the last one dead it is done")

        x, y, z = named_node(mission, zlib.crc32(b"gn_C4_A"))
        # On the floor of the crates, where a wall is least near: put inside one, the player ends on the roof.
        around = [(x + r * math.sin(k * math.pi / 12), z + r * math.cos(k * math.pi / 12)) for k in range(24) for r in (16, 18, REACH)]
        room, px, pz = max((mission.room(px, pz, y), px, pz) for px, pz in around)
        claims.check(room > 6.0, f"a place {math.hypot(px - x, pz - z):.0f} from the crates with {room:.1f} to the nearest wall")
        mission.go(px, pz, y, 800_000)
        here = position(psp)
        claims.check(abs(here[1] - y) < 4, f"the player stands at the crates, at height {here[1]:.1f}")
        collision.face(psp, math.atan2(x - here[0], z - here[2]))
        psp.run_for(6_000_000)
        claims.check(mission.value(h["pobj3"]) == 0, "kind 8: standing there does nothing")
        buttons(psp, square=True)
        psp.run_for(150_000)
        buttons(psp, square=False)
        psp.run_for(3_000_000)
        claims.check(mission.value(h["pobj3"]) == 0, "nor has the planted charge yet")
        mission.go(-270.0, -55.0, -24.0)
        psp.run_for(12_000_000)
        claims.check(mission.value(h["pobj3"]) == 1, "after the charge has gone off, pobj3 is done")

        end = next(o for o in objectives(mission.data) if o[5] and o[5][0] and task_list[o[5][0][0]][1] == REGION and o[0] != h["pobj1"])
        mission.go(*mission.region_middle(AMBUSH))
        for prefix in (b"O01", b"P01"):
            for index in squad(mission, prefix):
                mission.kill(index)
                psp.run_for(700_000)
            psp.run_for(8_000_000)
            done = mission.value(h["pobj4"])
            claims.check(done == (prefix == b"P01"), f"kind 0, after squad {prefix.decode()} is dead, pobj4 is {done}")
        claims.check(mission.value(end[0]) == 0, "extraction is not done while the player is elsewhere")
        psp.run_for(6_000_000)
        mission.go(*mission.region_middle(task_list[end[5][0][0]][2][0]))
        psp.run_for(4_000_000)
        claims.check(mission.value(end[0]) == 1, "in its region, the extraction objective is done")
        claims.check(mission.level_there(), "control, the level is still in memory")
        psp.run_for(25_000_000)
        claims.check(not mission.level_there(), "25 s later the level is gone from memory: the mission has ended")
        if next_state:
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit("usage: watch_gameplay_mission.py ISO DIRECTORY [STATE to save at the start of the second mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
