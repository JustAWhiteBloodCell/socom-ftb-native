#!/usr/bin/env python3
"""Check docs/re/gameplay-script.md against the running game. Takes an FTB2 ISO, its extracted files, and the states that
watch_gameplay_state.py makes. Sets one variable of the mission and changes one wait, and sees which command runs when.
"""
import pathlib
import struct
import sys
import time
import zlib

from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_gameplay_common import STAND, Claims, start

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_script import (BLOCK_HEADER, COMMANDS, VALVE, WAIT_UNTIL, animations, blocks, commands, entries,  # noqa: E402
                                   locals_of, symbols)

TABLE, HANDLER = 0x09B94640, 20
CALL_SEQUENCE, WAIT = 0x37, 0x11
NAMES = {0x04: "IF", 0x05: "ELSEIF", 0x06: "ELSE", 0x07: "ENDIF", 0x0C: "RANDOM_WEIGHT", 0x10: "LOOP", 0x11: "WAIT", 0x12: "WAIT_UNTIL",
         0x2C: "WHILE", 0x2D: "END_WHILE", 0x30: "EXPRESSION", 0x37: "CALL_SEQUENCE", 0x63: "VALVE"}


def memory(psp):
    return b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))


def when(psp, handler, command, microseconds):
    """Emulated microseconds until a handler is called for the command at an address, or None. The CPU stays stopped."""
    psp.pause()
    begin = psp.status()["us"]
    psp.client.call("cpu.breakpoint.add", address=handler, enabled=True, log=False, condition=f"a0 == 0x{command:08x}")
    try:
        psp.client.call("cpu.runUntilTime", us=begin + microseconds)
        deadline = time.monotonic() + 120
        while not (now := psp.status())["stepping"]:
            if time.monotonic() > deadline:
                raise TimeoutError
            time.sleep(0.0005)
        return now["us"] - begin if now["pc"] == handler else None
    finally:
        psp.pause()
        psp.client.call("cpu.breakpoint.remove", address=handler)


def main(disc, directory):
    claims, entry = Claims(), None
    path = next(p for p in sorted(directory.rglob("*")) if p.name.upper() == "MOUNTAIN.ZDB")
    entry = next(e for _, e in entries(path.read_bytes(), b"ZANM"))
    names = symbols(entry)
    # An animation whose code waits for one of its variables to be 1, and then calls a sequence.
    target = None
    for animation in animations(entry):
        for at, length in blocks(entry, animation):
            code = list(commands(entry, at + BLOCK_HEADER, at + length))
            for (c, op, words, _), (d, after, *_) in zip(code, code[1:]):
                if op == WAIT_UNTIL and after == CALL_SEQUENCE and words == 7 and struct.unpack_from("<H", entry, c + 12)[0] == VALVE \
                        and struct.unpack_from("<2I", entry, c + 20) == (1, 0x202):
                    target = target or (animation, c, d)
    if target is None:
        print("no animation of the wanted shape")
        return 1
    animation, wait, call = target
    valve = names[locals_of(entry, animation)[struct.unpack_from("<I", entry, wait + 16)[0]]]
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND, 100_000)
        ram = memory(psp)
        # Not from the wait itself: the game keeps its state in the command's words.
        code = entry[wait + 12:call + 8]
        found = [i for i in range(0, len(ram) - len(code), 4) if ram[i:i + 4] == code[:4] and ram[i:i + len(code)] == code]
        # Loading turns the header's offsets into addresses.
        found = [i for i in found if struct.unpack_from("<I", ram, i - wait - 12)[0] == USER_RAM + i - wait - 12 + 0x10]
        base = USER_RAM + found[0] - wait - 12 if found else 0
        claims.check(len(found) == 1, f"the entry's code is in memory, once; entry at {base:08x}")
        if len(found) != 1:
            return claims.done()
        rows = [struct.unpack("<5I", psp.read(TABLE + HANDLER * i, HANDLER)) for i in range(COMMANDS)]
        claims.check(all(row[1] == i for i, row in enumerate(rows)), f"the command table has {COMMANDS} rows, each with its number")
        claims.check(all(rows[i][0] == zlib.crc32(n.encode()) for i, n in NAMES.items()), f"a row starts with the CRC-32 of the command's name: {len(NAMES)} of {len(NAMES)} tried")
        shifted = sum(rows[i + 1][0] == zlib.crc32(n.encode()) for i, n in NAMES.items())
        claims.check(shifted == 0, f"control, names moved one row: {shifted}")
        # Records of 8 bytes: the hash of a name, and a value with a tag in its top byte.
        records = [USER_RAM + i for i in range(0x1000000, len(ram) - 8, 4) if ram[i:i + 4] == struct.pack("<I", valve) and ram[i + 7] == 0x0A]
        claims.check(len(records) == 1, f"one record of the variable in memory: {[hex(r) for r in records]}")
        place, handler = records[0], rows[CALL_SEQUENCE][3]
        other = place - 8
        for what, at, value, want in (("unchanged", None, 0, False), ("set to 1", place, 1, True), ("set to 2", place, 2, False),
                                      ("another variable set to 1", other, 1, False), ("set to 1 again", place, 1, True)):
            start(psp, STAND, 100_000)
            if at:
                psp.write(at + 4, struct.pack("<I", 0x0A000000 | value))
            took = when(psp, handler, base + call, 700_000)
            claims.check((took is not None) == want and (took is None or took < 40_000),
                         f"variable {what}: the command after the wait {'runs after %d us' % took if took is not None else 'does not run in 0.7 s'}")
        # A sequence of the same animation is in the middle of a WAIT of 30 s in the state. One run shows how much of it
        # is left; a different length must end that much earlier or later, or at once if it has passed.
        for at, length in blocks(entry, animation):
            listed = list(commands(entry, at + BLOCK_HEADER, at + length))
            if len(listed) > 1 and listed[0][1] == WAIT and listed[1][1] == VALVE:
                first, then = listed[0][0], listed[1][0]
        claims.check(struct.unpack_from("<f", entry, first + 8)[0] == 30.0, "the wait in the entry is 30 s")
        start(psp, STAND, 100_000)
        left = when(psp, rows[VALVE][3], base + then, 6_000_000)
        claims.check(left is not None, f"as it is, what follows the wait runs after {(left or 0) / 1e6:.3f} s")
        if left is None:
            return claims.done()
        for seconds in (0.25, 29.0, 31.0, 33.0):
            start(psp, STAND, 100_000)
            psp.write(base + first + 8, struct.pack("<f", seconds))
            took = when(psp, rows[VALVE][3], base + then, 8_000_000)
            want = max(0.0, left / 1e6 + seconds - 30.0)
            claims.check(took is not None and abs(took / 1e6 - want) < 0.04, f"wait made {seconds} s: what follows runs after {(took or 0) / 1e6:.3f} s, expected {want:.3f}")
        start(psp, STAND, 100_000)
        psp.write(base + first + 8, struct.pack("<f", 60.0))
        took = when(psp, rows[VALVE][3], base + then, 6_000_000)
        claims.check(took is None, f"control, wait made 60 s: what follows {'runs' if took is not None else 'does not run in 6 s'}")
        # That sequence sets a second variable, on which the first code sets the variable back to 0.
        for seconds, want in ((30.0, 0), (60.0, 1)):
            start(psp, STAND, 100_000)
            psp.write(base + first + 8, struct.pack("<f", seconds))
            psp.write(place + 4, struct.pack("<I", 0x0A000001))
            psp.run_for(3_000_000)
            value = struct.unpack("<I", psp.read(place + 4, 4))[0] & 0xFFFF
            claims.check(value == want, f"variable set to 1, wait {seconds} s: after 3 s it is {value}, expected {want}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_script.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
