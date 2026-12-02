#!/usr/bin/env python3
"""usage: check_dsl_zanm.py DIRECTORY

R1 of docs/design/mission-dsl.md for ZANM: every entry on the disc is read into its parts and written anew, with every offset,
length, count, IF depth and WHILE jump worked out again and the words nobody knows kept, and must come out byte for byte.
Then the move test: each is written again with room put in front of each part that can grow, read back, and must be the
same but for what moved; the tracks of things that move (docs/re/scenes.md), at the start of the part after the symbols,
must have their keys inside that part and at a multiple of 16 still. Words of the parts that are kept whole and look like
places inside the entry are counted, as such a word would be wrong once things move. The layout is in
docs/re/gameplay-script.md.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_zrdr import entries  # noqa: E402

BLOCK = 0x1C
IF, ELSEIF, ELSE, ENDIF, WAIT_UNTIL, WHILE, END_WHILE, EXPRESSION = 0x04, 0x05, 0x06, 0x07, 0x12, 0x2C, 0x2D, 0x30
WITH_CONDITIONS = {IF: 8, ELSEIF: 8, WHILE: 8, WAIT_UNTIL: 12}
LIST_FIELDS = (0x44, 0x48, 0x50, 0x54, 0x58)  # of a script's record: places of lists after its symbols


class Bad(Exception):
    pass


def u32(data, at):
    if at < 0 or at + 4 > len(data):
        raise Bad(f"word at {at:X} outside")
    return struct.unpack_from("<I", data, at)[0]


def u16(data, at):
    return struct.unpack_from("<H", data, at)[0]


def put(data, at, value):
    struct.pack_into("<I", data, at, value & 0xFFFFFFFF)


# Commands: (number, flags, operand words before the conditions, conditions, words after). A condition is a command too.
def read_commands(data, at, end):
    out = []
    while at < end:
        number, size = u16(data, at), u16(data, at + 2)
        words = size >> 4
        if words == 0 or at + 4 * words > end:
            raise Bad("a command is outside")
        inner = WITH_CONDITIONS.get(number & 0xFF)
        if inner is not None and 4 * words > inner:
            head = bytes(data[at + 4:at + inner])
            conditions = read_commands(data, at + inner, at + 4 * words)
            out.append((number, size & 15, head, conditions))
        else:
            out.append((number, size & 15, bytes(data[at + 4:at + 4 * words]), None))
        at += 4 * words
    return out


def write_commands(commands, block_at, out, depth=None):
    """Appends commands to out, working out lengths, IF depths and WHILE jumps; block_at is where the block begins."""
    depth = [0] if depth is None else depth
    whiles = []
    for number, flags, head, conditions in commands:
        start = len(out)
        out += b"\0\0\0\0" + head
        if conditions is not None:
            write_commands(conditions, block_at, out, [0])
        words = (len(out) - start) // 4
        struct.pack_into("<HH", out, start, number, words << 4 | flags)
        kind = number & 0xFF
        if kind == IF:
            depth[0] += 1
            put(out, start + 4, depth[0])
        elif kind in (ELSEIF, ELSE):
            if len(out) - start > 4:
                put(out, start + 4, depth[0])
        elif kind == ENDIF:
            if len(out) - start > 4:
                put(out, start + 4, depth[0])
            depth[0] -= 1
        elif kind == WHILE:
            whiles.append(start)
        elif kind == END_WHILE and whiles:
            opening = whiles.pop()
            low = u32(out, opening + 4) & 0xFFFF
            put(out, opening + 4, (start - block_at) << 16 | low)
            put(out, start + 4, (opening - block_at) << 16 | (u32(out, start + 4) & 0xFFFF))
    return out


class Script:
    """One record of the list of scripts, with what follows it up to the next."""

    def __init__(self, data, at, following):
        locals_at, count = u32(data, at + 0x28), u32(data, at + 0x2C)
        code_at, code_length = u32(data, at + 0x60), u32(data, at + 0x64)
        # Two scripts have no code: both words are 0, and what follows its symbols runs to the next.
        self.coded = (code_at, code_length) != (0, 0)
        if not self.coded:
            code_at = following
        if not at < locals_at <= code_at or code_at + code_length > following:
            raise Bad("a script's parts are out of order")
        self.record = bytearray(data[at:locals_at])
        self.locals = bytes(data[locals_at:locals_at + 2 * count])
        self.count = count
        lists_at = locals_at + 2 * count
        # The lists between the symbols and the code are kept whole; the record's places in them are kept relative to it.
        self.lists = bytes(data[lists_at:code_at])
        self.places = {}
        for field in LIST_FIELDS:
            value = u32(data, at + field)
            if value:
                if not locals_at <= value <= code_at:
                    raise Bad(f"a script's field {field:X} points elsewhere")
                self.places[field] = value - locals_at
        self.inner = u32(data, at + 0x34) - at if len(self.record) > 0x70 and u32(data, at + 0x34) else None
        self.blocks = []
        block = code_at
        while block < code_at + code_length:
            length = u32(data, block + 12)
            if length < BLOCK or block + length > code_at + code_length:
                raise Bad("a block is outside")
            self.blocks.append((bytes(data[block:block + BLOCK]), read_commands(data, block + BLOCK, block + length)))
            block += length
        self.after = bytes(data[code_at + code_length:following])

    def write(self, out, more=0):
        """more: symbols of its own added at the end of its list, as a list only grows there."""
        at = len(out)
        out += self.record
        locals_at = len(out)
        out += self.locals + bytes(2 * more)
        out += self.lists
        code_at = len(out)
        for head, commands in self.blocks:
            block = len(out)
            out += head
            write_commands(commands, block, out)
            put(out, block + 12, len(out) - block)
        put(out, at + 0x28, locals_at)
        put(out, at + 0x2C, self.count + more)
        for field, offset in self.places.items():
            put(out, at + field, locals_at + offset + (2 * more if offset >= len(self.locals) else 0))
        if self.inner is not None:
            put(out, at + 0x34, at + self.inner)
        put(out, at + 0x60, code_at if self.coded else 0)
        put(out, at + 0x64, len(out) - code_at)
        out += self.after
        return at


TRACK_KEYS, TRACK_HEAD = 0x24, 0x28


def tracks_from(part, list_end, part_at):
    """The part after the symbols with the places of its tracks (its list at the start) and of their keys (at 24 of each)
    from the part's own start, so that they move with it."""
    part, done = bytearray(part), set()
    for item in range(0, list_end, 4):
        own = u32(part, item) - part_at
        if not list_end <= own <= len(part) - TRACK_HEAD:
            raise Bad("a track outside the part after the symbols")
        put(part, item, own)
        if own not in done:
            done.add(own)
            keys = u32(part, own + TRACK_KEYS) - part_at
            if not 0 <= keys <= len(part):
                raise Bad("the keys of a track outside the part after the symbols")
            put(part, own + TRACK_KEYS, keys)
    return bytes(part)


def tracks_at(part, list_end, part_at):
    """And back, where the part now is."""
    part, done = bytearray(part), set()
    for item in range(0, list_end, 4):
        own = u32(part, item)
        put(part, item, own + part_at)
        if own not in done:
            done.add(own)
            put(part, own + TRACK_KEYS, u32(part, own + TRACK_KEYS) + part_at)
    return bytes(part)


def keys_aligned(data, shift):
    """Whether every track's keys lie in the part after the symbols, at a multiple of 16."""
    begin, end, list_at = u32(data, 36 + shift), u32(data, 40 + shift), u32(data, 64 + shift)
    for item in range(begin, end, 4):
        keys = u32(data, u32(data, item) + TRACK_KEYS)
        if not (begin <= keys <= list_at) or keys % 16:
            return False
    return True


class Zanm:
    def __init__(self, data):
        self.size = len(data)
        self.shift = 4 if u32(data, 4) == 0x18 else 0
        word = lambda i: u32(data, 4 * i + self.shift)  # noqa: E731
        self.symbols_at, symbols_end = word(8), word(9)
        # Without scripts there is no list of symbols, and word 8 is 0.
        self.listed = self.symbols_at != 0
        if self.listed:
            if u32(data, self.symbols_at) != self.symbols_at + 8:
                raise Bad("symbols")
            self.symbols = struct.unpack_from(f"<{u32(data, self.symbols_at + 4)}I", data, self.symbols_at + 8)
            if self.symbols_at + 8 + 4 * len(self.symbols) != symbols_end:
                raise Bad("the symbols' end")
        else:
            self.symbols = ()
        self.header = bytearray(data[:self.symbols_at if self.listed else symbols_end])
        list_at, list_end, first = word(16), word(17), word(18)
        # Between the symbols and the list of scripts: kept whole, with the header's places in it kept relative to it.
        self.middle = bytes(data[symbols_end:list_at])
        self.middle_places = (word(10) - symbols_end, word(11) - symbols_end)
        if word(12) not in (0, len(self.middle)) or not (0 <= self.middle_places[0] <= len(self.middle)) or self.middle_places[0] % 4:
            raise Bad("the part after the symbols")
        self.middle = tracks_from(self.middle, self.middle_places[0], symbols_end)
        starts = struct.unpack_from(f"<{(list_end - list_at) // 4}I", data, list_at)
        if starts and starts[0] != first:
            raise Bad("the first script")
        self.gap = bytes(data[list_end:first]) if starts else bytes(data[list_end:])
        self.first_after_header = first - len(self.header) if not starts else None  # without scripts, word 18 is kept relative to the header
        self.tail_at = word(5) if self.shift else None
        ends = list(starts[1:]) + [self.tail_at if self.tail_at else len(data)]
        self.scripts = [Script(data, a, b) for a, b in zip(starts, ends)]
        self.tail = bytes(data[self.tail_at:]) if self.tail_at else b""

    def write(self, more=False):
        """The entry anew; more: with four more symbols at the end of its list, so that what follows keeps its place in 16 bytes as
        the compiler keeps it, and two at the end of each script's, so that all moves."""
        out = bytearray(self.header)
        symbols_at = len(out)
        symbols = self.symbols + ((0, 0, 0, 0) if more else ())
        if self.listed:
            out += struct.pack(f"<II{len(symbols)}I", symbols_at + 8, len(symbols), *symbols)
        symbols_end = len(out)
        out += tracks_at(self.middle, self.middle_places[0], symbols_end)
        list_at = len(out)
        out += bytes(4 * len(self.scripts))
        list_end = len(out)
        out += self.gap
        starts = [script.write(out, 2 if more else 0) for script in self.scripts]
        struct.pack_into(f"<{len(starts)}I", out, list_at, *starts)
        tail_at = len(out)
        out += self.tail
        base = self.shift
        # Words 0 to 3 are the same in both forms; the longer one has the place of its tail at 14.
        put(out, 12, len(out) - 0x10)
        if self.tail_at:
            put(out, 20, tail_at)
        put(out, base + 32, symbols_at if self.listed else 0)
        put(out, base + 36, symbols_end)
        if self.middle:
            put(out, base + 40, symbols_end + self.middle_places[0])
            put(out, base + 44, symbols_end + self.middle_places[1])
            put(out, base + 48, len(self.middle))
        else:
            for i, value in ((40, self.middle_places[0]), (44, self.middle_places[1])):
                put(out, base + i, symbols_end + value)
        put(out, base + 64, list_at)
        put(out, base + 68, list_end)
        put(out, base + 72, starts[0] if starts else len(self.header) + self.first_after_header)
        return bytes(out)

    def shape(self, more=False):
        """What a move must leave as it is: all but the places that were worked out, and what was added."""
        def record(s):
            kept = bytearray(s.record)
            for field in (0x28, 0x2C, 0x34, 0x60, 0x64) + LIST_FIELDS:
                if field + 4 <= len(kept):
                    kept[field:field + 4] = bytes(4)
            return bytes(kept)
        cut = (lambda t: t[:-4]) if more else (lambda t: t)
        # Places past the symbols are where they were after them.
        after_locals = lambda s: {f: (o - len(s.locals), "after") if o >= len(s.locals) else (o, "in") for f, o in s.places.items()}  # noqa: E731
        return (cut(self.symbols), self.middle, self.middle_places, self.gap, self.tail,
                [(record(s), s.locals[:len(s.locals) - (4 if more else 0)], s.lists, after_locals(s), s.after, s.blocks) for s in self.scripts])


def places_inside(blob, size):
    """Aligned words of a part kept whole whose value could be a place inside the entry."""
    return sum(1 for i in range(0, len(blob) - 3, 4) if 0x60 <= struct.unpack_from("<I", blob, i)[0] < size and struct.unpack_from("<I", blob, i)[0] % 4 == 0)


def main():
    counts, failures, suspects = collections.Counter(), collections.Counter(), collections.Counter()
    for path in sorted(p for p in pathlib.Path(sys.argv[1]).rglob("*") if p.suffix.lower() == ".zdb"):
        for name, entry in entries(path.read_bytes(), b"ZANM"):
            counts["entries"] += 1
            try:
                zanm = Zanm(entry)
            except (Bad, struct.error) as error:
                failures[f"not read: {error}"] += 1
                continue
            counts["scripts"] += len(zanm.scripts)
            counts["blocks"] += sum(len(s.blocks) for s in zanm.scripts)
            again = zanm.write()
            if again != entry:
                first = next((i for i, (a, b) in enumerate(zip(again, entry)) if a != b), min(len(again), len(entry)))
                failures[f"R1: not the same bytes (first at {first:X} of {len(entry):X})"] += 1
                if failures["shown"] < 3:
                    failures["shown"] += 1
                    print(f"  {path.parent.name}/{path.name} {name}: differs at {first:X}: {again[first:first + 8].hex()} for {entry[first:first + 8].hex()}")
                continue
            counts["R1"] += 1
            if not zanm.scripts:
                continue
            moved = zanm.write(more=True)
            try:
                back = Zanm(moved)
            except (Bad, struct.error) as error:
                failures[f"move: not read back: {error}"] += 1
                continue
            if back.shape(more=True) != zanm.shape():
                failures["move: not the same but for what moved"] += 1
                continue
            if not keys_aligned(moved, zanm.shift):
                failures["move: keys of tracks not at a multiple of 16"] += 1
                continue
            counts["moved"] += 1
            suspects["places in the part after the symbols"] += places_inside(zanm.middle, len(entry))
            suspects["places in the lists of scripts"] += sum(places_inside(s.lists, len(entry)) for s in zanm.scripts)
            suspects["places in the tail"] += places_inside(zanm.tail, len(entry))
    print(dict(counts))
    for what, n in sorted(suspects.items()):
        print(f"  words kept whole that could be places: {what}: {n}")
    for what, n in failures.most_common():
        if what != "shown":
            print(f"  FAIL {n}: {what}")
    ok = not (set(failures) - {"shown"}) and counts["R1"] == counts["entries"]
    print("R1 and the move test hold for all" if ok else "R1 does not hold")
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main())
