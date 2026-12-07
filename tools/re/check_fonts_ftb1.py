#!/usr/bin/env python3
"""usage: check_fonts_ftb1.py DIRECTORY

Check the claims marked confirmed in docs/re/ftb1.md (the title's words, the main menu) on every FONT entry and every text record,
button and list of buttons of the UI__ entries of Fireteam Bravo 1's files: the font's table of codes (101 buckets), its glyphs and
pages, where a text record keeps its characters and its alignment, and where a list keeps its buttons and they their slots. FONT
entries are read before UI__ ones: GLOBAL.ZDB sorts before RUN/UI. Then the keyboards on the screen (the screen keyboard): UI.ZDB's
UIParams.rdr and the nodes of their keys in UISP.ZDB's scene.
Reads layouts only. It never decodes an image.
"""
import collections
import pathlib
import struct
import sys
import zlib

from check_gameplay_zrdr import parse
from check_levels import parts, tree, world

TAG = 0x8D288C  # the word that ends each list head
TEXTS = (0x5C6A450F, 0x5E6A383A)  # the two kinds of text record
LINKED = 0xEEC2DA6D
BUTTON, MENU = 0xFAD226AE, 0xF20E10B8  # a button of the title's kind, a list of buttons
SLOT = 0x50


def entries(data, kinds):
    base, = struct.unpack_from("<I", data, 0x10)
    for i in range(struct.unpack_from("<I", data, 0xC4)[0]):
        at = 0xC8 + i * 0x58
        kind = data[at + 64:at + 68].decode("latin-1")
        offset, size = struct.unpack_from("<2I", data, at + 72)
        if kind in kinds:
            yield kind, data[base + offset:base + offset + size]


def named(data, wanted):
    base, = struct.unpack_from("<I", data, 0x10)
    for i in range(struct.unpack_from("<I", data, 0xC4)[0]):
        at = 0xC8 + i * 0x58
        name = data[at:at + 64].split(b"\0")[0].decode("latin-1")
        offset, size = struct.unpack_from("<2I", data, at + 72)
        if name == wanted or data[at + 64:at + 68].decode("latin-1") == wanted:
            return data[base + offset:base + offset + size]
    return None


def value(keys, key):
    for i in range(0, len(keys) - 1, 2):
        if keys[i] == key:
            return keys[i + 1]
    return None


# The two keyboards of the scene that the profile page's keyboard is drawn with, KEYBOARD and KEYBOARD2: each node's child `keys` holds
# a node for each key of KEYBOARD, and each of those one child, where the program writes the key's label.
DRAWN = (0xED595888, 0xDF51252F)


def keyboards(root, claim):
    params = named((root / "PSP_GAME/USRDIR/RUN/UI/UI.ZDB").read_bytes(), "UIParams.rdr")
    if not claim(params is not None, "UI.ZDB has UIParams.rdr"):
        return
    boards = value(parse(params)[0], "SoftKeyboards")
    names = [value(board, "Name") for board in boards]
    for board in boards:
        grid, props = value(board, "Grid"), value(board, "KeyProps")
        claim(all(len(row) == len(grid[0]) for row in grid), "a keyboard's rows of cells are all as long")
        keys = {str(prop[1][0]) for prop in props}
        cells = {str(cell) for row in grid for cell in row}
        claim(cells - {"null"} == keys, "a keyboard's cells name its KeyProps, each, and null")
        target = value(board, "SwitchTargets")
        claim(target is None or (target in names and value(boards[names.index(target)], "SwitchTargets") == value(board, "Name")),
              "SwitchTargets names a keyboard that switches back")
        places = collections.defaultdict(list)
        for y, row in enumerate(grid):
            for x, cell in enumerate(row):
                places[str(cell)].append((x, y))
        for cell, at in places.items():
            if cell != "null":
                xs, ys = [x for x, _ in at], [y for _, y in at]
                claim((max(xs) - min(xs) + 1) * (max(ys) - min(ys) + 1) == len(at), "the cells of a key are one rectangle")
    first = boards[names.index(["KEYBOARD"])]
    scene = named((root / "PSP_GAME/USRDIR/RUN/UI/UISP.ZDB").read_bytes(), "ISLE")
    below, at = collections.defaultdict(list), {}  # children by their parent's offset; offsets by hash
    for hashes, _meshes, second, _end in parts(scene):
        nodes = world(scene, hashes, second)
        if not nodes:
            continue
        for node, parent in tree(scene, nodes).items():
            at.setdefault(struct.unpack_from("<I", scene, node + 4)[0], node)
            if parent is not None:
                below[parent].append(node)
    wanted = {str(cell) for row in value(first, "Grid") for cell in row}
    for drawn in DRAWN:
        keys = [k for k in below[at.get(drawn)] if struct.unpack_from("<I", scene, k + 4)[0] == zlib.crc32(b"keys")]
        if claim(len(keys) == 1, "each keyboard of the scene has a child keys"):
            claim(len(below[keys[0]]) == len(wanted), "keys has a node for each key of KEYBOARD")
            claim(all(len(below[key]) == 1 for key in below[keys[0]]), "each key's node has one child")


def main():
    seen, bad = collections.Counter(), collections.Counter()
    fonts, glyphs, records, pages, menus, buttons = {}, 0, 0, set(), 0, 0

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok
        return ok

    def word(entry, at):
        return struct.unpack_from("<I", entry, at)[0]

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for kind, entry in entries(path.read_bytes(), ("FONT", "UI__")):
            if kind == "FONT":
                begin, end, _, rest = struct.unpack_from("<4I", entry, 0)
                claim(rest == len(entry) - 0x10, "word C is the size after 10")
                for item in range(begin, end, 4):
                    font = word(entry, item)
                    codes_of = fonts.setdefault(word(entry, font), set())
                    table, codes, count = struct.unpack_from("<3I", entry, font + 0xC)
                    claim(codes == 0x101 and table + 12 * codes <= len(entry), "a table of 101 codes, 12 bytes each, that fits")
                    first, last, _, size = struct.unpack_from("<4I", entry, font + 0x28)
                    claim(size == 8 and (last - first) % 8 == 0 and first <= last <= len(entry), "pages of 8 bytes")
                    for page in range(first, last, 8):
                        pages.update(struct.unpack_from("<2I", entry, page))
                    found = 0
                    for bucket in range(codes):
                        node = table + 12 * bucket
                        claim(word(entry, node + 8) == TAG, "each bucket ends with the list word")
                        glyph, chain = word(entry, node), 0
                        while glyph != node and chain <= count:
                            chain += 1
                            code = word(entry, glyph + 8) & 0xFFFF
                            claim(code % codes == bucket, "a glyph is in the bucket of its code, modulo 101")
                            claim(word(entry, glyph + 0xC) & 0xFFFF == code, "C's low half is the code again")
                            own = word(entry, glyph + 0x18) & 0x80
                            colored = word(entry, glyph + 0x10) or word(entry, glyph + 0x14)
                            claim(bool(own) == bool(colored), "bit 7 of 18 when, and only when, 10 holds a color")
                            claim(word(entry, glyph + 0x18) & 0x7E == 0, "18 has only bits 0 and 7 in its low byte")
                            x, width = struct.unpack_from("<2H", entry, glyph + 0x2C)
                            bottom, top = struct.unpack_from("<2h", entry, glyph + 0x30)
                            claim(top < bottom <= 0, "rows from the bottom, the top above")
                            claim(width > 0, "a glyph has a width")
                            codes_of.add(code)
                            found += 1
                            glyph = word(entry, glyph)
                        claim(chain <= count, "a bucket's chain ends at the bucket")
                    claim(found == count, "14 counts the glyphs")
                    glyphs += found
            else:
                for at in range(0, len(entry) - 0xE0, 4):
                    kind_word, linked, _, first, last, end_word = struct.unpack_from("<6I", entry, at)
                    if linked != LINKED or first != at + 0xC or last != at + 0xC or end_word != TAG or kind_word not in TEXTS:
                        continue
                    records += 1
                    chars, room, length = struct.unpack_from("<3I", entry, at + 0x20)
                    claim(length <= room, "a text's length (28) is no more than its room (24)")
                    if length:
                        claim(chars + length < len(entry) and entry[chars + length] == 0 and 0 not in entry[chars:chars + length],
                              "a text's characters at 20 end with a zero after its length")
                        for c in entry[chars:chars + length]:
                            claim(c in fonts.get(word(entry, at + 0x30), ()), "each byte of a text is the code of a glyph of its font")
                    claim(word(entry, at + 0x30) in fonts, "30 names a font")
                    r, g, b, a = struct.unpack_from("<4f", entry, at + 0x60)
                    claim(all(0 <= c <= 1 for c in (r, g, b, a)), "60 to 6C are a color of floats 0 to 1")
                    claim(entry[at + 0x94] & 3 != 3, "the low two bits of 94 are 0, 1 or 2")

                def head(at, kind):
                    if at + 0x18 > len(entry):
                        return False
                    found, linked, _, first, last, end_word = struct.unpack_from("<6I", entry, at)
                    return (found, linked, first, last, end_word) == (kind, LINKED, at + 0xC, at + 0xC, TAG)

                def slots(begin, end):
                    if not claim(begin <= end <= len(entry) and (end - begin) % SLOT == 0, "a button's slots are whole, 50 bytes each"):
                        return
                    for slot in range(begin, end, SLOT):
                        state, event = word(entry, slot), word(entry, slot + 0x4C)
                        claim(state in (0, 1), "a slot's first word is 0 or 1")
                        if state:
                            claim(event in (0, 2), "a slot of a state (1) has event 2 at 4C, being highlighted, or 0")

                for at in range(0, len(entry) - 0x30, 4):
                    if head(at, BUTTON):
                        slots(word(entry, at + 0x28), word(entry, at + 0x2C))
                    if not head(at, MENU):
                        continue
                    menus += 1
                    inner = word(entry, at + 0x20)
                    if not claim(inner + 0xC <= len(entry), "a list's record of buttons (20) is in the entry"):
                        continue
                    begin, end = struct.unpack_from("<2I", entry, inner + 4)
                    if not claim(begin <= end <= len(entry) and (end - begin) % 4 == 0, "its words 4 and 8 bound the places of its buttons"):
                        continue
                    for place in range(begin, end, 4):
                        record = word(entry, place)
                        buttons += 1
                        if not claim(record + 0x218 <= len(entry), "a button of a list is in the entry"):
                            continue
                        claim(any(head(record + 0x20, kind) for kind in TEXTS), "a button of a list has its words' text record at 20")
                        colors = struct.unpack_from("<9f", entry, record + 0x1E8)
                        claim(all(0 <= c <= 255 and c == int(c) for c in colors),
                              "a button of a list has its words' colours at 1E8: three RGB, whole floats 0 to 255")
                        claim(colors[3:6] == (255, 255, 255) or not any(colors),
                              "the second colour (highlighted) is white, or a button has none")
                        slots(*struct.unpack_from("<2I", entry, record + 0x210))
    keyboards(pathlib.Path(sys.argv[1]), claim)
    print(f"{len(fonts)} fonts, {glyphs} glyphs, {len(pages)} page textures, {records} text records, {menus} lists of {buttons} buttons")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
