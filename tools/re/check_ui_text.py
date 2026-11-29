#!/usr/bin/env python3
"""usage: check_ui_text.py DIRECTORY

Check every claim marked confirmed and static in docs/re/ui-text.md on FTB2: the table of texts, how movies name texts, and
the fonts of the movie libraries. Wrong readings must fail. Prints counts only, never a text.
"""
import bisect
import collections
import pathlib
import re
import struct
import sys
import zlib

from check_gameplay_zrdr import entries
from check_ui_movies import NONE, PUSH, BadMovie, Movie, Reader, instructions, library, meshes

HEADER = 0x90
# Key names are the words that some ZRDR and other entries hold in place of a text. Enough to show what the hash is of.
KEY = re.compile(rb"_[0-9]+_[0-9A-Za-z]+_UI_MSG")


class Texts:
    def __init__(self, entry):
        self.entry = entry
        self.size, _, self.table, self.end, _, self.rows_size = Reader(entry, 0x20, len(entry)).take("6I")
        self.rows = [tuple(r) for r in Reader(entry, self.table, len(entry)).many("II", (len(entry) - self.table) // 8)]
        self.hashes = [h for h, _ in self.rows]

    def get(self, name):
        at = bisect.bisect_left(self.hashes, name)
        if at == len(self.hashes) or self.hashes[at] != name:
            return None
        start = self.rows[at][1]
        end = self.entry.find(b"\0", start, self.table)
        return None if end < 0 else self.entry[start:end]


def font(entry, at):
    """(hash, size, scalable, [(code, advance, texture, (u, v, x, y), (u, v, x, y))])."""
    name, info, mesh, _ = Reader(entry, at, len(entry)).take("4I")
    r = Reader(entry, info, len(entry))
    head = r.take("10I")
    count = head[2] & 0xFFFF
    shapes = r.many("HHI", count)
    layers = r.many("IHH", count)
    advances = [a for a, in r.many("h", count)]
    r.at = info + (r.at - info + 3) // 4 * 4
    codes = [c for c, in r.many("H", count)]
    if any(first != i or n != 1 for i, (first, n, _) in enumerate(shapes)):
        raise BadMovie("a glyph's shape")
    if any(layer != (0xFFFFFFFF, NONE, 0) for layer in layers):
        raise BadMovie("a glyph's layer")
    found, _ = meshes(entry, mesh, len(entry))
    glyphs = []
    for code, advance, (_, surfaces) in zip(codes, advances, found):
        (prim, form, vertices, number, texture, color), = surfaces
        if (prim, form, number, color) != (6, 0x182, 2, 0xFFFFFFFF):
            raise BadMovie("a glyph is not one rectangle")
        corners = [struct.unpack_from("<2H2f", entry, mesh + vertices + 16 * k) for k in (0, 1)]
        glyphs.append((code, advance, texture, *corners))
    if len(found) != count:
        raise BadMovie("glyphs")
    return name, head, r.at, mesh, glyphs


def main():
    seen, bad, told = collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what, n=1):
        seen[what] += n
        bad[what] += 0 if ok else n

    files = [p.read_bytes() for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.suffix.lower() == ".zdb"]
    (_, entry), = [e for data in files for e in entries(data, b"LOCZ")]
    texts = Texts(entry)
    claim(texts.hashes == sorted(set(texts.hashes)), "the rows ascend by hash", len(texts.rows))
    claim(texts.table == (HEADER + texts.size + 15) // 16 * 16 and len(entry) == texts.end == texts.table + texts.rows_size, "the table follows the texts and ends the entry")
    offsets = sorted(o for _, o in texts.rows)
    claim(offsets[0] == HEADER and all(entry[o - 1] == 0 for o in offsets[1:]) and len(set(offsets)) == entry[HEADER:HEADER + texts.size].count(0),
          "every text has one row, every row a text", len(offsets))
    try:
        entry[HEADER:HEADER + texts.size].decode("utf-8")
        claim(True, "the texts are UTF-8")
    except UnicodeDecodeError:
        claim(False, "the texts are UTF-8")
    keys = set().union(*(KEY.findall(data) for data in files))
    hit = sum(texts.get(zlib.crc32(k)) is not None for k in keys)
    claim(hit > 0.9 * len(keys), f"the hash is the CRC-32 of a key name: {hit} of {len(keys)} of the key names found on the disc")
    lower = sum(texts.get(zlib.crc32(k.lower())) is not None for k in keys)
    claim(lower < hit // 10, f"control, of the name in lower case: {lower}")
    others = missing = 0
    for data in files:
        for _, lib in entries(data, b"FSHl"):
            _, movies, textures, fonts, _ = library(lib)
            for at in movies:
                movie = Movie(lib, at)
                missing += sum(texts.get(h) is None for h in movie.hashes)
                others += sum(texts.get(h ^ 0x80000000) is not None for h in movie.hashes)
                told["hashes in movies"] += len(movie.hashes)
                for code in movie.codes():
                    told["texts pushed by code"] += sum(op == PUSH and v[0] == 0 and v[1] > 0xFFFF for _, op, v, _ in instructions(code))
            for at in fonts:
                name, head, end, mesh, glyphs = font(lib, at)
                size, scalable = head[4] & 0xFFFF, head[5]
                claim(head[0] == 0x3BA3D70A and head[1] == NONE and head[3] == head[6] == 0 and head[4] >> 16 == 4, "constant words of a font")
                claim((size == 0) == bool(scalable) and scalable in (0, 1), "a font has a size or is scalable")
                claim(0 <= mesh - end < 16, "a font's parts end where its meshes start")
                claim([g[0] for g in glyphs] == sorted({g[0] for g in glyphs}), "codes ascend")
                claim(all(g[2] == glyphs[0][2] < len(textures) for g in glyphs), "all glyphs of a font are on one texture")
                claim(all(g[1] % (60 if scalable else 20) == 0 for g in glyphs), "advances are whole pixels")
                for code, _, texture, a, b in glyphs:
                    width, height = struct.unpack_from("<2H", lib, textures[texture] + 0x14)
                    step = 60 if scalable else 20
                    claim((b[0] - a[0]) * width / 0x8000 == (b[2] - a[2]) / step and (a[1] - b[1]) * height / 0x8000 == (b[3] - a[3]) / step,
                          "a glyph covers as many texels as pixels, with v upside down")
                told["font", size, len(glyphs), hex(name)] += 1
    claim(missing < told["hashes in movies"] / 50, f"movies' hashes are of the table but for {missing}")
    claim(others == 0, f"control, the hashes with one bit changed: {others}")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in sorted(told.items(), key=str):
        print(f"  reported: {what}: {n}")
    tokens = re.findall(rb"\{[A-Za-z0-9]+\}", entry[HEADER:HEADER + texts.size])
    print(f"  reported: {len(texts.rows)} texts, {len(tokens)} pictures in them, of {len(set(tokens))} kinds, {entry.count(b'#N')} line marks")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_ui_text.py DIRECTORY")
    sys.exit(main())
