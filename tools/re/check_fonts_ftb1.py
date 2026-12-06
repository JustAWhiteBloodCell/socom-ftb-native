#!/usr/bin/env python3
"""usage: check_fonts_ftb1.py DIRECTORY

Check the claims marked confirmed in docs/re/ftb1.md (the title's words) on every FONT entry and every text record of the UI__
entries of Fireteam Bravo 1's files: the font's table of codes (101 buckets), its glyphs and pages, and where a text record keeps its
characters. FONT entries are read before UI__ ones: GLOBAL.ZDB sorts before RUN/UI.
Reads layouts only. It never decodes an image.
"""
import collections
import pathlib
import struct
import sys

TAG = 0x8D288C  # the word that ends each list head
TEXTS = (0x5C6A450F, 0x5E6A383A)  # the two kinds of text record
LINKED = 0xEEC2DA6D


def entries(data, kinds):
    base, = struct.unpack_from("<I", data, 0x10)
    for i in range(struct.unpack_from("<I", data, 0xC4)[0]):
        at = 0xC8 + i * 0x58
        kind = data[at + 64:at + 68].decode("latin-1")
        offset, size = struct.unpack_from("<2I", data, at + 72)
        if kind in kinds:
            yield kind, data[base + offset:base + offset + size]


def main():
    seen, bad = collections.Counter(), collections.Counter()
    fonts, glyphs, records, pages = {}, 0, 0, set()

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
    print(f"{len(fonts)} fonts, {glyphs} glyphs, {len(pages)} page textures, {records} text records")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
