#!/usr/bin/env python3
"""Check docs/re/textures.md against state blocks a running game has loaded. Takes an FTB2 ISO (not a CSO).

Each block's texture commands, zero on disc, must have become the address, size, format and palette of the
record its hash names. Compares numbers only and never decodes an image.
"""
import collections
import pathlib
import struct
import sys

from psp import launch
from watch_meshes import data_areas
from watch_zdb import SECTOR, zdb_sectors

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_meshes import BLOCK, objects  # noqa: E402
from check_textures import BITS, records  # noqa: E402


def main(disc, seconds=16):
    by_hash, blocks, seen = collections.defaultdict(list), [], collections.Counter()
    with open(disc, "rb") as iso, launch(disc, stopped=True) as psp:
        psp.pause()
        sectors = zdb_sectors(iso)
        for sector, address, size in data_areas(psp, sectors, seconds):
            iso.seek(sector * SECTOR)
            head = iso.read(0xC8)
            base, = struct.unpack_from("<I", head, 0x10)
            table = iso.read(struct.unpack_from("<I", head, 0xC4)[0] * 0x58)
            iso.seek(sector * SECTOR + base)
            data, ram = iso.read(size), psp.read(address, size)
            for at in range(0, len(table), 0x58):
                offset, length = struct.unpack_from("<2I", table, at + 0x48)
                if table[at + 0x40:at + 0x44] not in (b"ASST", b"ISLE"):
                    continue
                entry = data[offset:offset + length]
                for record, _ in records(entry):
                    words = struct.unpack_from("<12I", entry, record)
                    by_hash[words[2]].append((address + offset + record, words))
                for begin, _, _ in objects(entry):
                    counts, = struct.unpack_from("<I", entry, begin + 0x70)
                    for i in range((counts & 0xFFFF) + (counts >> 16)):
                        where = begin + 0x80 + BLOCK * i
                        blocks.append((struct.unpack_from("<I", entry, where + 0x74)[0],
                                       struct.unpack_from("<80I", ram, offset + where)))
    for name, loaded in blocks:
        texture = loaded[14] & 0xFFFFFF | (loaded[15] >> 16 & 0xFF) << 24
        match = [r for r in by_hash[name] if r[0] + 0x30 == texture]
        seen["address is a record of that hash"] += bool(match)
        if not match:
            continue
        address, words = match[0]
        form, width, height = words[4], words[5] & 0xFFFF, words[5] >> 16
        palette = loaded[18] & 0xFFFFFF | (loaded[19] >> 16 & 0xFF) << 24
        # The scale and offset commands hold the top 24 bits of the block's floats. The game moves some offsets.
        seen["texture scale"] += all(loaded[8 + i] & 0xFFFFFF == loaded[64 + i] >> 8 for i in (0, 1))
        seen["texture offset"] += all(loaded[10 + i] & 0xFFFFFF == loaded[66 + i] >> 8 for i in (0, 1))
        color = loaded[63]
        seen["color"] += loaded[28] & 0xFFFFFF == (color & 255) << 16 | color & 0xFF00 | color >> 16 & 255
        seen["swizzled"] += loaded[12] & 1
        seen["format"] += loaded[13] & 0xFFFFFF == form
        seen["size"] += loaded[16] & 0xFFFF == (width.bit_length() - 1) | (height.bit_length() - 1) << 8
        seen["row width"] += loaded[15] & 0xFFFF == max(width, 128 // BITS[form])
        if words[7]:
            seen["paletted"] += 1
            seen["palette address"] += palette == address + words[7]
            seen["palette format"] += loaded[17] & 3 == words[8]
            seen["palette load"] += loaded[20] & 0xFFFFFF == words[9] & 0xFF
    print(f"{len(blocks)} blocks, {seen['paletted']} paletted")
    ok = bool(blocks)
    for what in ("address is a record of that hash", "swizzled", "format", "size", "row width", "texture scale", "texture offset", "color"):
        print(f"  {what}: {seen[what]} of {len(blocks)}")
        ok &= seen[what] == len(blocks)
    for what in ("palette address", "palette format", "palette load"):
        print(f"  {what}: {seen[what]} of {seen['paletted']}")
        ok &= seen[what] == seen["paletted"]
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: watch_textures.py ISO")
    sys.exit(main(pathlib.Path(sys.argv[1])))
