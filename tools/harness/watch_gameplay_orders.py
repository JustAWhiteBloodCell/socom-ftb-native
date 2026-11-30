#!/usr/bin/env python3
"""Check OBJECT_ACTIVE_STATE, TEAM and MAP (docs/re/gameplay-script.md, gameplay-ai.md). Takes an FTB2 ISO, its extracted
files, and two states of the fourth mission: its start, and the one before the capture that watch_gameplay_mission4.py saves.

OBJECT_ACTIVE_STATE is run in the frame of the script that has the objects. TEAM and MAP are run on operands made here,
and memory is compared right before and after the routine, in one frame.
"""
import array
import pathlib
import struct
import sys
import zlib

from psp import USER_RAM, launch
from watch_gameplay_common import Claims, stick, u32
from watch_gameplay_gates import who
from watch_gameplay_mission import SAVED, SCRATCH, Mission, command, memory
from watch_gameplay_operands import HANDLER, TABLE
from watch_gameplay_script import when

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_script import (BLOCK_HEADER, WHILE, animations, blocks, commands, entries, header, locals_of, symbols)  # noqa: E402

ACTIVE_STATE, TEAM, MAP = 0x14, 0x9C, 0x8B
TEAM_WORD = 0xD8
TEAM_BIT = 0x10000000
EXTRACTION = 0x05681940
STASH_SCRIPT = 0xDEA797DF  # waits for the player, in a WHILE
STASH_OBJECT = 2  # of the script's own list, gn_C4_A


def routine(psp, number):
    return struct.unpack("<5I", psp.read(TABLE + HANDLER * number, HANDLER))[3]


def writes(mission, order):
    """(what it answers, [(address, before, after)]) of a command run in a script's frame."""
    psp = mission.psp
    number, = struct.unpack_from("<H", order)
    psp.run_to(mission.waiter)
    saved = {r: psp.register(r) for r in SAVED}
    old = psp.read(SCRATCH, 128)
    psp.write(SCRATCH, order)
    psp.set_register("a0", SCRATCH)
    psp.set_register("pc", routine(psp, number))
    before = array.array("I", memory(psp))
    psp.run_to(saved["ra"])
    answer, after = psp.register("v0"), array.array("I", memory(psp))
    psp.write(SCRATCH, old)
    for register, value in saved.items():
        psp.set_register(register, value)
    psp.set_register("pc", mission.waiter)
    low, stack = (SCRATCH - USER_RAM) // 4, (saved["sp"] - USER_RAM) // 4
    return answer, [(USER_RAM + 4 * i, before[i], after[i]) for i in range(len(before))
                    if before[i] != after[i] and not low <= i < low + 32 and not stack - 0x800 <= i < stack + 0x40]


def begin(psp, directory, state):
    psp.load(state)
    stick(psp)
    psp.run_for(300_000)
    return Mission(psp, directory, "VILLA_SP")


def objects(psp, directory, state, claims):
    path = next(p for p in sorted(directory.rglob("*")) if str(p).upper().replace("\\", "/").endswith("/VILLA_SP/SP.ZDB"))
    entry = next(e for _, e in entries(path.read_bytes(), b"ZANM"))
    names = symbols(entry)
    script = next(a for a in animations(entry) if len(locals_of(entry, a)) > 1 and names[locals_of(entry, a)[1]] == STASH_SCRIPT)
    mission = begin(psp, directory, state)
    ram = memory(psp)
    at = header(entry)(8) + 8
    base = USER_RAM + ram.find(entry[at:at + 64]) - at
    loop = next(c for b, length in blocks(entry, script) for c, op, *_ in commands(entry, b + BLOCK_HEADER, b + length) if op == WHILE)
    stash = lambda: mission.shown(["gn_C4_A"])["gn_C4_A"][0]
    claims.check(stash(), "the stash is shown")
    for which, state, want in ((STASH_OBJECT, 0, False), (STASH_OBJECT, 1, True), (1, 0, True), (STASH_OBJECT, 0, False), (STASH_OBJECT, 1, True)):
        entered = when(psp, routine(psp, WHILE), base + loop, 3_000_000)
        if entered is None:
            claims.check(False, "the script was not at its loop")
            return
        saved = {r: psp.register(r) for r in SAVED}
        pc = routine(psp, WHILE)
        old = psp.read(SCRATCH, 32)
        psp.write(SCRATCH, command(ACTIVE_STATE, 2, which << 16 | state))
        psp.set_register("a0", SCRATCH)
        psp.set_register("pc", routine(psp, ACTIVE_STATE))
        psp.run_to(saved["ra"])
        psp.write(SCRATCH, old)
        for register, value in saved.items():
            psp.set_register(register, value)
        psp.set_register("pc", pc)
        psp.run_for(200_000)
        claims.check(stash() == want, f"object {which} of the script, state {state}: the stash is {'shown' if want else 'hidden'}")


def teams(psp, directory, state, claims):
    mission = begin(psp, directory, state)
    man = mission.indices[zlib.crc32(b"Hangman1_Dyn_0")]
    for index, name in ((man, "the man"), (1, "the teammate")):
        mission = begin(psp, directory, state)
        at = mission.object_at(index) + TEAM_WORD
        before, other = u32(psp, at), u32(psp, mission.object_at(0) + TEAM_WORD)
        answer, changed = writes(mission, command(TEAM, 0, 0, TEAM_BIT, 0, *who(index)))
        claims.check(answer == 1 and (at, before, before | TEAM_BIT) in changed and before & TEAM_BIT == 0,
                     f"TEAM {TEAM_BIT:x} on {name}: word {TEAM_WORD:x} of it goes from {before:08x} to {before | TEAM_BIT:08x}")
        claims.check(u32(psp, mission.object_at(0) + TEAM_WORD) == other, "control, the player's does not change")
    mission = begin(psp, directory, state)
    at = mission.object_at(man) + TEAM_WORD
    _, changed = writes(mission, command(TEAM, 0, 0, 2 * TEAM_BIT, 0, *who(man)))
    claims.check(any(a == at and after == before | 2 * TEAM_BIT for a, before, after in changed), "another number adds another bit")
    mission = begin(psp, directory, state)
    _, changed = writes(mission, command(TEAM, 0, 0, 0xC0000000, 1, *who(man)))
    claims.check(any(a == at and after == before & ~0xC0000000 and after != before for a, before, after in changed), "with 1 after it the bits are cleared")
    answers = []
    for index, bits in ((man, 0x40000000), (man, 0x80000000), (man, 0xC0000000), (1, 0x80000000), (1, 0x40000000)):
        mission = begin(psp, directory, state)
        answers.append(writes(mission, command(TEAM, 0, 0, bits, 2, *who(index)))[0])
    claims.check(answers == [1, 0, 1, 1, 0], f"with 2 it answers whether any of them is set, for the man and the teammate: {answers}")


def markers(psp, directory, state, claims):
    mission = begin(psp, directory, state)
    _, off = writes(mission, command(MAP, 0, 0, 2, 0, EXTRACTION))
    claims.check(not off, f"MAP 2 0 of a region that has no marker writes nothing: {len(off)}")
    _, on = writes(mission, command(MAP, 0, 0, 2, 1, EXTRACTION))
    claims.check(len(on) >= 8, f"MAP 2 1 writes {len(on)} words")
    text = b"".join(struct.pack("<I", after) for _, _, after in sorted(on))
    claims.check(sum(32 <= c < 127 for c in text) > len(text) // 3, "among them a text, the marker's name")
    _, again = writes(mission, command(MAP, 0, 0, 2, 0, EXTRACTION))
    claims.check(len(again) > 0, f"MAP 2 0 then takes it back, {len(again)} words")
    _, none = writes(mission, command(MAP, 0, 0, 2, 0, EXTRACTION))
    claims.check(not none, "and once more writes nothing")


def main(disc, directory, first, capture):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for part, state in ((objects, first), (teams, capture), (markers, capture)):
            print(part.__name__, flush=True)
            part(psp, directory, state, claims)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit("usage: watch_gameplay_orders.py ISO DIRECTORY FOURTH CAPTURE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
