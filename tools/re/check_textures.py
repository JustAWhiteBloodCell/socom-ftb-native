#!/usr/bin/env python3
"""usage: check_textures.py DIRECTORY [ftb2|ftb1]

Check every claim marked confirmed in docs/re/textures.md on all FTB2 texture records and state blocks, or with ftb1 on FTB1's
(docs/re/ftb1.md): another first word, mipmap levels, and blocks of 0x180 naming their texture at B0.
Compares sizes and references only. It never decodes an image.
"""
import array
import collections
import pathlib
import struct
import sys

from check_meshes import BLOCK, draw_lists, objects, vertex_layout
from check_parts import entries

MARKER = 0x907554
MARKERS = {"ftb2": MARKER, "ftb1": 0x850060}
HEADER = 0x30
# Bits per pixel by the PSP's public texture format numbers.
BITS = {0: 16, 1: 16, 2: 16, 3: 32, 4: 4, 5: 8, 8: 4}
COLORS = {4: 16, 5: 256}


def records(entry, marker=MARKER):
    """(offset, end of the record or None) of each texture record: they lie before a part's first table."""
    count, = struct.unpack_from("<I", entry, 0)
    for part in struct.unpack_from(f"<{count}I", entry, 8):
        table, = struct.unpack_from("<I", entry, part + 0x28)
        words = array.array("I", entry[part:part + (table - part) // 4 * 4])
        found = [part + 4 * i for i, w in enumerate(words)
                 if w == marker and part + 4 * i + HEADER <= table and words[i + 3] == HEADER]
        yield from zip(found, found[1:] + [None])


def main():
    seen, bad, orders, hashes, used = collections.Counter(), collections.Counter(), collections.Counter(), set(), set()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    disc = sys.argv[2] if len(sys.argv) > 2 else "ftb2"
    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for _, _, entry in entries(path.read_bytes()):
            for at, following in records(entry, MARKERS[disc]):
                words = struct.unpack_from("<12I", entry, at)
                form, width, height, palette = words[4], words[5] & 0xFFFF, words[5] >> 16, words[7]
                hashes.add(words[2])
                claim(form in BITS, "format is a known one")
                claim(words[6] & 0xFFFF == max(width, 128 // BITS.get(form, 128)), "18 is the width of a row, at least 16 bytes")
                levels = entry[at + 0x1A]
                if disc == "ftb2":
                    claim(levels == 0, "1A is zero")
                else:
                    seen["records with mipmaps"] += levels != 0
                claim(entry[at + 0x26] in (0, 1) and entry[at + 0x28] in (0, 1) and entry[at + 0x29] in (0, 1), "26, 28 and 29 are 0 or 1")
                orders[form, entry[at + 0x26]] += 1
                claim(all(n and n & (n - 1) == 0 for n in (width, height)), "width and height are powers of two")
                row = (width * BITS.get(form, 0) // 8 + 15) // 16 * 16
                # Each further level is half as wide and high, its rows padded to 16 bytes again.
                pixels = sum((max(width >> n, 1) * BITS.get(form, 0) // 8 + 15) // 16 * 16 * max(height >> n, 1) for n in range(levels + 1))
                if form in COLORS:
                    claim(palette == HEADER + pixels, "palette follows the image: rows padded to 16 bytes")
                    if following is not None:
                        size = 32 * (words[9] & 0xFF)
                        claim(at + palette + size <= following, "palette (32 bytes times word 24, low byte) fits")
                        # Some records are followed by something else, so a longer gap is only counted.
                        seen["records that end with the palette"] += at + palette + size == following
                    claim(words[8] in (0, 1, 2, 3) and 32 * (words[9] & 0xFF) == COLORS[form] * (4 if words[8] == 3 else 2),
                          "palette size agrees with its format (word 20)")
                else:
                    claim(palette == 0, "a format without a palette has no palette offset")
            # FTB1's blocks of 180 name their texture at B0, and hold no draw lists to check against.
            for start, end, _ in objects(entry) if disc == "ftb1" else ():
                blocks, = struct.unpack_from("<I", entry, start + 0x78)
                for i in range(blocks & 0xFFFF):
                    texture, = struct.unpack_from("<I", entry, start + 0x80 + 0x180 * i + 0xB0)
                    if texture:
                        used.add(texture)
            for start, end, _ in objects(entry) if disc == "ftb2" else ():
                data = entry[start:end]
                counts, = struct.unpack_from("<I", data, 0x70)
                total = (counts & 0xFFFF) + (counts >> 16)
                lists, _ = draw_lists(data, 0x80 + BLOCK * total, total)
                for i, commands in enumerate(lists):
                    block = struct.unpack_from("<80I", data, 0x80 + BLOCK * i)
                    size = vertex_layout(commands[0] & 0xFFFFFF)[0]
                    vertices = sum(c & 0xFFFF for c in commands if c >> 24 == 4)
                    claim(block[59] == sum(c >> 24 == 4 for c in commands), "block word EC is the number of draws")
                    claim(block[61] >> 16 == vertices, "block word F4, high half, is the number of vertices")
                    claim(block[62] == vertices * size, "block word F8 is the size of the vertices")
                    claim(all(block[w] & 0xFFFFFF == 0 for w in (14, 15, 16, 18, 19)),
                          "texture and palette commands in a block are zero on disc")
                    if block[29]:
                        used.add(block[29])
    claim(used <= hashes, "every block texture hash names a record")
    print(f"{len(used)} hashes used by blocks, {len(hashes)} distinct in records")
    closing = seen.pop("records that end with the palette")
    mipmapped = seen.pop("records with mipmaps", 0)
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    print(f"  reported: {closing} records end exactly with their palette")
    if disc == "ftb1":
        print(f"  reported: {mipmapped} records with mipmap levels")
    for (form, order), n in sorted(orders.items()):
        print(f"  reported: format {form}, byte 26 = {order}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
