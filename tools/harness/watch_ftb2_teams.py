#!/usr/bin/env python3
"""Check what docs/re/missions-ftb1.md, "Team counts, and who lives", says of FTB2's aiteam_00 to aiteam_31 and NAME_valve_alive. Takes an
FTB2 ISO, the extracted disc's directory and a state of POPPY_FIELD_SP just begun (as mission2.ppst). Each variable's record is found
in memory by its hash; each team is compared with how many of the mission's people have its bit in their side (the word at D8 of their
object), and each named person's NAME_valve_alive with 1. Then the enemies are killed, four villagers restrained, the teammate killed
and the player, and the variables read after each. The game was seen to count anew at a
death, from the sides people have then, so the restrained, whose side a script changes, leave a team at the next death.
"""
import math
import pathlib
import struct
import sys
import zlib

from psp import ROOT, launch
from watch_gameplay_common import Claims, stick, u32
from watch_gameplay_mission import Mission
from watch_gameplay_mission2 import hostages

sys.path.insert(0, str(ROOT / "tools" / "re"))
from check_gameplay_zrdr import entries  # noqa: E402

LEVEL = "POPPY_FIELD_SP"
TEAMS = {zlib.crc32(f"aiteam_{n:02d}".encode()): n for n in range(32)}
RECORD, SIDE = 0x1BC, 0xD8  # FTB2's MSNv record; a side in an object
ENEMY, TEAM_OF_FOUR, BIT_30 = 4, 4, 0x40000000  # the top four bits of an enemy's side; the named who are the two teams
TAGS = (9, 0xA)  # the top byte of the word after the hash, as seen for these
MEMORY = 0x08800000, 0x0A000000
CHUNK = 0x100000


def named(directory):
    """The names of the named people of the level's MSNv."""
    data = (directory / "PSP_GAME" / "USRDIR" / "RUN" / LEVEL / "SP.ZDB").read_bytes()
    for _, entry in entries(data, b"MSNv"):
        begin, end = struct.unpack_from("<2I", entry, 0)
        return [entry[at:at + 32].split(b"\0")[0].decode("latin1") for at in range(begin, end, RECORD)]
    sys.exit(f"no MSNv in {LEVEL}'s SP.ZDB")


def places(psp, variables):
    memory = b"".join(psp.read(base, CHUNK) for base in range(*MEMORY, CHUNK))
    out = {}
    for at in range(0, len(memory) - 8, 4):
        word, value = struct.unpack_from("<2I", memory, at)
        if word in variables and value >> 24 in TAGS and variables[word] not in out:
            out[variables[word]] = MEMORY[0] + at + 4
    return out


def values(psp, at):
    return {n: u32(psp, where) & 0xFFFF for n, where in at.items()}


def bits(sides):
    return {n: sum(1 for side in sides if side >> n & 1) for n in range(32)}


def less(before, after, sides):
    """Whether each team has fallen by as many of these sides as have its bit, and no other changed."""
    gone = bits(sides)
    return all(after[n] == before[n] - gone[n] for n in range(32))


def main(disc, directory, state):
    claims = Claims()
    people = named(directory)
    alive = {zlib.crc32(f"{name}_valve_alive".encode()): name for name in people}
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(500_000)
        mission = Mission(psp, directory, LEVEL)
        objects = range(max(mission.indices.values()) + 1)
        sides = {k: u32(psp, mission.object_at(k) + SIDE) for k in objects}
        at = places(psp, TEAMS)
        claims.check(len(at) == 32, f"all 32 team variables are in memory: {len(at)}")
        before = values(psp, at)
        print(f"      {before}")
        claims.check(before == bits(sides.values()), f"each is how many of the {len(sides)} people have its bit in their side")
        lives = places(psp, alive)
        print(f"      alive: {sorted(lives)}")
        claims.check(set(lives) == {people[0]} | set(people[TEAM_OF_FOUR:]), "the player and every named person not of the teams has NAME_valve_alive, the other three of the teams none")
        claims.check(set(values(psp, lives).values()) == {1}, "and each is 1")

        enemies = [k for k in objects if k > 1 and sides[k] >> 28 == ENEMY]
        for k in enemies:
            mission.kill(k)
            psp.run_for(20_000)
        psp.run_for(1_000_000)
        after = values(psp, at)
        claims.check(less(before, after, [sides[k] for k in enemies]), f"{len(enemies)} enemies killed: each team has as many fewer as of them had its bit")
        gone = sorted(name for name, value in values(psp, lives).items() if value == 0)
        print(f"      no longer alive: {gone}")
        named_enemies = {mission.indices.get(zlib.crc32(name.encode())) for name in gone}
        claims.check(bool(gone) and named_enemies <= set(enemies), "the named among them have NAME_valve_alive 0")

        men = hostages(mission)[:4]
        was = {k: u32(psp, mission.object_at(k) + SIDE) for k in men}
        bound = 0
        for man in men:
            x, y, z = mission.where(man)
            for k in range(16):
                px, pz = x + 12 * math.sin(k * math.pi / 8), z + 12 * math.cos(k * math.pi / 8)
                if mission.room(px, pz, y, 10) > 0:
                    break
            mission.go(px, pz, y, 300_000)
            mission.heal()
            mission.face(x, z)
            lying = mission.stance(man)
            mission.tap(square=True)
            psp.run_for(4_000_000)
            bound += mission.stance(man) != lying
        held = values(psp, at), values(psp, lives)
        now = {k: u32(psp, mission.object_at(k) + SIDE) for k in men}
        print(f"      their sides: {[f'{was[k]:08X} to {now[k]:08X}' for k in men]}")
        claims.check(bound == 4, f"four villagers restrained, by their stance: {bound}")
        claims.check(all(now[k] == was[k] & ~BIT_30 and was[k] & BIT_30 for k in men), "each restrained loses bit 30 of their side")
        claims.check(held[0] == after, "yet no team changes")
        claims.check(all(held[1][name] == (0 if name in gone else 1) for name in held[1]), "nor any NAME_valve_alive")

        dead = set(enemies)

        def recounted():
            return bits([u32(psp, mission.object_at(k) + SIDE) for k in objects if k not in dead])

        mission.kill(1)
        dead.add(1)
        psp.run_for(1_000_000)
        mate = values(psp, at)
        print(f"      changed: {({n: (after[n], mate[n]) for n in range(32) if mate[n] != after[n]})}")
        claims.check(mate == recounted(), "the teammate killed: each team is then how many of the living have its bit in their side now, so team 30 loses the four restrained too")
        mission.kill(0)
        dead.add(0)
        psp.run_for(1_000_000)
        player = values(psp, at)
        print(f"      changed: {({n: (mate[n], player[n]) for n in range(32) if player[n] != mate[n]})}")
        claims.check(player == recounted() and less(mate, player, [sides[0]]), f"the player killed: each of their teams ({sides[0]:08X}) has one fewer")
        claims.check(values(psp, lives)[people[0]] == 0, f"and {people[0]}_valve_alive is 0")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_ftb2_teams.py ISO EXTRACTED-DISC STATE")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
