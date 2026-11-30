#!/usr/bin/env python3
"""usage: check_gameplay_script.py DIRECTORY

Check every claim marked confirmed and static in docs/re/gameplay-script.md on all ZANM and ACTN entries of FTB2. Wrong
readings of the layout are tried too, and must fail.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_zrdr import entries  # noqa: E402

BLOCK_HEADER, COMMANDS = 0x1C, 172
IF, ELSEIF, ELSE, ENDIF, WHILE, END_WHILE, VALVE, WAIT_UNTIL = 0x04, 0x05, 0x06, 0x07, 0x2C, 0x2D, 0x63, 0x12
RECORD = 100
ACTIVE_STATE, ITSELF = 0x14, (0xF9, 0xFA)


def u32(entry, at):
    return struct.unpack_from("<I", entry, at)[0]


def u16(entry, at):
    return struct.unpack_from("<H", entry, at)[0]


def header(entry):
    """A function from header word number to value. One form has an extra word at 4."""
    shift = 4 if u32(entry, 4) == 0x18 else 0
    return lambda i: u32(entry, 4 * i + shift)


def animations(entry):
    word = header(entry)
    begin, end = word(16), word(17)
    return struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin) if begin < end <= len(entry) else ()


def symbols(entry):
    word = header(entry)
    begin, end = word(8), word(9)
    return struct.unpack_from(f"<{(end - begin - 8) // 4}I", entry, begin + 8) if begin + 8 <= end <= len(entry) else ()


def locals_of(entry, animation):
    begin, count = u32(entry, animation + 0x28), u32(entry, animation + 0x2C)
    return struct.unpack_from(f"<{count}H", entry, begin)


def blocks(entry, animation):
    """(start, length) of the blocks of an animation's code."""
    at = u32(entry, animation + 0x60)
    end = at + u32(entry, animation + 0x64)
    if end > len(entry):
        raise ValueError("code is outside")
    while at < end:
        length = u32(entry, at + 12)
        if length < BLOCK_HEADER or at + length > end:
            raise ValueError("a block is outside")
        yield at, length
        at += length


def objects_of(entry, animation):
    """The symbol numbers of an animation's objects, or None."""
    count, at = entry[animation + 0x3A], u32(entry, animation + 0x44)
    if count and at + 8 * count > len(entry):
        return None
    return [u32(entry, at + 8 * i) >> 8 & 0xFF for i in range(count)]


def commands(entry, at, end, bits=4):
    """(offset, command, words, flags) from one place to another."""
    while at < end:
        size = u16(entry, at + 2)
        words = size >> bits
        if words == 0 or at + 4 * words > end:
            raise ValueError("a command is outside")
        yield at, u16(entry, at), words, size & 15
        at += 4 * words


def main():
    seen, bad, totals, wrong = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()
    used = collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    files = [p for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.suffix.lower() == ".zdb"]
    for path in files:
        data = path.read_bytes()
        for _, entry in entries(data, b"VALV"):
            claim(len(entry) % 8 == 0, "VALV: 8-byte records")
            totals["VALV records"] += len(entry) // 8
            for i in range(0, len(entry) - 7, 8):
                totals[f"VALV records with tag {entry[i + 7]:02X}"] += 1
        for _, entry in entries(data, b"ACTN"):
            count = (u32(entry, 4) - 0x14) // 4
            table = struct.unpack_from(f"<{count}I", entry, 0x14)
            totals["ACTN records"] += count
            claim(u32(entry, 0) == 0x14 and u32(entry, 4) == u32(entry, 8) and u32(entry, 12) == 0, "ACTN: words 0 to C are 14, a place, the same, and 0")
            claim(all(a == u32(entry, 4) + RECORD * i for i, a in enumerate(table)) and u32(entry, 4) + RECORD * count == len(entry),
                  "ACTN: a list of offsets, then 100-byte records in order, to the end")
        for _, entry in entries(data, b"ZANM"):
            starts = animations(entry)
            totals["ZANM entries"] += 1
            totals["ZANM entries with animations"] += bool(starts)
            names = symbols(entry)
            claim(u32(entry, 0) == 0x10, "ZANM: the first word is 10")
            if not starts:
                continue
            claim(all(a < b for a, b in zip(starts, starts[1:])) and starts[0] == header(entry)(18), "animations ascend, the first where word 48 says")
            word = header(entry)
            claim(u32(entry, word(8)) == word(8) + 8 and u32(entry, word(8) + 4) == len(names), "symbols: offset of the list, number, then that many hashes")
            for animation, following in zip(starts, starts[1:] + (None,)):
                totals["animations"] += 1
                own = locals_of(entry, animation)
                claim(all(i < len(names) for i in own) and len(set(own)) == len(own), "an animation's symbols are different and in the entry's list")
                objects = objects_of(entry, animation)
                claim(objects is not None and all(o < len(own) for o in objects), "an animation's objects are in the entry and name its symbols")
                try:
                    parts = list(blocks(entry, animation))
                except ValueError:
                    claim(False, "blocks use up an animation's code")
                    continue
                claim(True, "blocks use up an animation's code")
                if following is not None:
                    end = u32(entry, animation + 0x60) + u32(entry, animation + 0x64)
                    totals["animations where the next starts right after the code"] += end == following
                block_names = {u32(entry, at) for at, _ in parts}
                for at, length in parts:
                    claim(not any(struct.unpack_from("<I3I", entry, at + 8)[0:1]) and not any(struct.unpack_from("<3I", entry, at + 16)),
                          "a block's header words 8, 10, 14 and 18 are zero")
                    claim(u32(entry, at) < len(own), "a block's first word is one of its animation's symbols")
                    try:
                        found = list(commands(entry, at + BLOCK_HEADER, at + length))
                    except ValueError:
                        claim(False, "commands use up a block")
                        continue
                    claim(True, "commands use up a block")
                    nest, balanced, starts_at = [], True, []
                    for c, op, words, _ in found:
                        used[op] += 1
                        claim(op < COMMANDS, "a command number is below 172")
                        if op in (IF, WHILE):
                            nest.append(op)
                        if op == IF:
                            claim(u32(entry, c + 4) == nest.count(IF), "word 4 of IF is how deep it is nested in IFs")
                        if op == WHILE:
                            starts_at.append(c)
                        if op == END_WHILE and starts_at:
                            begun = starts_at.pop()
                            claim(u32(entry, begun + 4) >> 16 == c - at and u32(entry, c + 4) >> 16 == begun - at,
                                  "WHILE and END_WHILE hold each other's offset in the block")
                        if op == 0x37:
                            claim(u32(entry, c + 4) < len(own), "CALL_SEQUENCE names one of the animation's symbols")
                            totals["CALL_SEQUENCE naming a block of the animation"] += u32(entry, c + 4) in block_names
                            totals["CALL_SEQUENCE"] += 1
                        elif op in (ELSEIF, ELSE):
                            balanced &= bool(nest) and nest[-1] == IF
                        elif op in (ENDIF, END_WHILE):
                            balanced &= bool(nest) and nest.pop() == (IF if op == ENDIF else WHILE)
                        if op in (IF, ELSEIF, WHILE, WAIT_UNTIL):
                            try:
                                inside = list(commands(entry, c + (12 if op == WAIT_UNTIL else 8), c + 4 * words))
                            except ValueError:
                                inside = None
                            claim(inside is not None, "the conditions of IF, ELSEIF, WHILE and WAIT_UNTIL are commands that use it up")
                            for _, kind, _, _ in inside or ():
                                totals[f"conditions that are VALVE"] += kind == VALVE
                        if op == ACTIVE_STATE and objects is not None:
                            which, state = u32(entry, c + 4) >> 16, u32(entry, c + 4) & 0xFFFF
                            claim(state in (0, 1), "OBJECT_ACTIVE_STATE is given 0 or 1")
                            claim(which in ITSELF or which < len(objects) and names[own[objects[which]]] != 0,
                                  "OBJECT_ACTIVE_STATE names an object of its animation, or F9 or FA")
                            totals["OBJECT_ACTIVE_STATE of the animation's objects"] += which < len(objects)
                        if op == VALVE:
                            claim(u32(entry, c + 4) < len(own), "VALVE names one of the animation's symbols")
                    claim(balanced and not nest, "IF and WHILE nest properly in a block")
                    for what, bits, skip in (("5 bits of flags", 5, 0), ("3 bits of flags", 3, 0), ("a block header of 20", 4, 4), ("a block header of 18", 4, -4)):
                        try:
                            trial = list(commands(entry, at + BLOCK_HEADER + skip, at + length, bits))
                            wrong[what] += all(op < COMMANDS for _, op, _, _ in trial) and bool(trial)
                        except (ValueError, struct.error):
                            wrong[what] += 0
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        ok = n < seen["commands use up a block"] // 10
        bad["control"] += not ok
        print(f"  {'ok ' if ok else 'BAD'} control, {what}: {n} of {seen['commands use up a block']} blocks")
    for what, n in totals.items():
        print(f"  reported: {what}: {n}")
    print(f"  reported: {len(used)} different commands, most used: {[(hex(o), n) for o, n in used.most_common(8)]}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_gameplay_script.py DIRECTORY")
    sys.exit(main())
