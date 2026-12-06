#!/usr/bin/env python3
"""Check what docs/re/missions-ftb1.md, "Team counts, and who lives", says of the variables aiteam_00 to aiteam_31 and NAME_valve_alive. Takes an FTB1 ISO, a state of
CHILE_VILLAGE in which the player has the rifle raised (as watch_combat_ftb1.py does) and that mission's P331.ZDB, extracted from the
same disc. Each variable's record is found in memory by its hash; its value is compared with how many of the mission's named people
have that bit in the word at 154 of their MSNv record, and each named person's NAME_valve_alive with 1. Then an enemy is put ahead and
shot in the head, and the variables are read again.
"""
import pathlib
import struct
import sys
import zlib

from psp import ROOT, launch
from watch_gameplay_common import Claims
import watch_combat_ftb1 as combat

sys.path.insert(0, str(ROOT / "tools" / "re"))
from check_gameplay_zrdr import entries  # noqa: E402

FRIEND, WITH_FRIENDS = 0x80000000, 0x04000000  # a friend is counted in team 26 too
TEAMS = {zlib.crc32(f"aiteam_{n:02d}".encode()): n for n in range(32)}
RECORD, MASK = 0x1A0, 0x154
ENEMIES, STRIDE, HEALTH = 32, 0x5C90, 0x48  # CHILE_VILLAGE's enemy objects from combat.ENEMY (missions-ftb1.md)
MEMORY = 0x08800000, 0x0A000000
CHUNK = 0x100000


def named(mission):
    """The names and the words at 154 of the named people of the mission's MSNv."""
    data = mission.read_bytes()
    for _, entry in entries(data, b"MSNv"):
        begin, end = struct.unpack_from("<2I", entry, 0)
        return [(entry[at:at + 32].split(b"\0")[0].decode("latin1"), struct.unpack_from("<I", entry, at + MASK)[0]) for at in range(begin, end, RECORD)]
    sys.exit(f"no MSNv in {mission}")


def places(psp, variables):
    """Where each variable is, by hash to key: its hash, then a word whose top byte is 1."""
    memory = b"".join(psp.read(base, CHUNK) for base in range(*MEMORY, CHUNK))
    out = {}
    for at in range(0, len(memory) - 8, 4):
        word, value = struct.unpack_from("<2I", memory, at)
        if word in variables and value >> 24 == 1 and variables[word] not in out:
            out[variables[word]] = MEMORY[0] + at + 4
    return out


def values(psp, at):
    return {n: struct.unpack("<I", psp.read(where, 4))[0] & 0xFFFF for n, where in at.items()}


def healths(psp):
    return [struct.unpack("<f", psp.read(combat.ENEMY + k * STRIDE + HEALTH, 4))[0] for k in range(ENEMIES)]


def main(disc, state, mission):
    claims = Claims()
    people = named(mission)
    masks = [mask | (WITH_FRIENDS if mask & FRIEND else 0) for _, mask in people]
    counts = {n: sum(1 for mask in masks if mask >> n & 1) for n in range(32)}
    alive = {zlib.crc32(f"{name}_valve_alive".encode()): name for name, _ in people}
    with launch(disc, stopped=True) as psp:
        psp.load(state)
        psp.run_for(33_000)
        at = places(psp, TEAMS)
        claims.check(len(at) == 32, f"all 32 team variables are in memory: {len(at)}")
        lives = places(psp, alive)
        claims.check(len(lives) == len(people), f"every named person has NAME_valve_alive in memory: {len(lives)} of {len(people)}")
        claims.check(set(values(psp, lives).values()) == {1}, "and each is 1")
        before = values(psp, at)
        print(f"      {before}")
        claims.check(before == counts, "each is how many of the named have its bit at 154, friends also 26")
        claims.check(counts[30] == sum(1 for mask in masks if mask & 0x40000000), "bit 30, every enemy's, counts them all")

        alive = healths(psp)
        combat.shots(psp, state, 450, 1)
        psp.run_for(500_000)
        dead = [k for k, (was, now) in enumerate(zip(alive, healths(psp))) if was > 0 and now <= 0]
        claims.check(len(dead) == 1, f"a shot kills one enemy: objects {dead}")
        after = values(psp, at)
        fell = {n for n in range(32) if after[n] != before[n]}
        print(f"      changed: {({n: (before[n], after[n]) for n in sorted(fell)})}")
        claims.check(all(after[n] == before[n] - 1 for n in fell), "a team the dead was in has one fewer")
        gone = [name for name, value in values(psp, lives).items() if value != 1]
        print(f"      no longer alive: {gone}")
        claims.check(len(gone) == 1 and values(psp, lives)[gone[0]] == 0, "one NAME_valve_alive is 0")
        claims.check(len(gone) == 1 and fell == {n for n in range(32) if masks[[name for name, _ in people].index(gone[0])] >> n & 1}, "and it is of the one whose teams have one fewer")
        claims.check(any(fell == {n for n in range(32) if mask >> n & 1} for mask in masks), "and those are exactly the teams of one of the named")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_ftb1_teams.py ISO STATE P331.ZDB")
    sys.exit(main(*(pathlib.Path(a).resolve() for a in sys.argv[1:])))
