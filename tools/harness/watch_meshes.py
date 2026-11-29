#!/usr/bin/env python3
"""Check docs/re/meshes.md against meshes a running game has loaded. Takes an FTB2 ISO (not a CSO).

Boots, notes where each ZDB's data area lands, and compares every mesh in RAM with the disc: the vertex
addresses that are zero on disc must have become consecutive ones, and the first must be the vertex data in
place or a copy in video memory. Prints layout facts only.
"""
import collections
import pathlib
import struct
import sys

from psp import launch
from watch_zdb import CLOSE, OPEN, READ, SECTOR, zdb_sectors

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_meshes import BLOCK, bone_bytes, draw_lists, objects, up, vertex_layout  # noqa: E402

ADDRESS, BASE = 0x01, 0x10


def data_areas(psp, sectors, seconds):
    """(sector, RAM address, size) of each ZDB data area read while the game runs."""
    logs, handles, areas = [], {}, []
    psp.client.call("log.channel.set", channel="sceIo", level="debug", enabled=True)
    receive = psp.client.recv

    def recording(deadline):
        message = receive(deadline)
        if message.get("event") == "log":
            logs.append(message["message"].strip())
        return message

    psp.client.recv = recording
    for _ in range(seconds):
        psp.run_for(1_000_000)
    psp.client.recv = receive
    for line in logs:
        if m := OPEN.search(line):
            handles.pop(m[1], None)
            if int(m[2], 16) in sectors:
                handles[m[1]] = (int(m[2], 16), [])
        elif (m := READ.search(line)) and m[1] in handles:
            sector, reads = handles[m[1]]
            reads.append((int(m[2], 16), int(m[3])))
            if len(reads) == 3:
                areas.append((sector, *reads[2]))
        elif m := CLOSE.search(line):
            handles.pop(m[1], None)
    return areas


def check_mesh(disc, ram, address, seen, changed):
    counts, = struct.unpack_from("<I", disc, 0x70)
    blocks = (counts & 0xFFFF) + (counts >> 16)
    start = 0x80 + BLOCK * blocks
    on_disc, end = draw_lists(disc, start, blocks)
    loaded, _ = draw_lists(ram, start, blocks)
    seen["box unchanged"] += ram[0xC:0x6C] == disc[0xC:0x6C]
    seen["vertex data unchanged"] += ram[up(end):] == disc[up(end):]
    following = 0
    for a, b in zip(on_disc, loaded):
        seen["lists"] += 1
        seen["list length unchanged"] += len(a) == len(b)
        for x, y in zip(a, b):
            if x != y:
                changed[x >> 24] += 1
        size, *_ = vertex_layout(a[0] & 0xFFFFFF)
        count = sum(w & 0xFFFF for w in a if w >> 24 == 0x04)
        first = following
        following += size * count
        base = [w & 0xFFFFFF for w in b if w >> 24 == BASE]
        low = [w & 0xFFFFFF for w in b if w >> 24 == ADDRESS]
        if base and low:
            seen["lists with an address"] += 1
            actual = base[0] << 8 & 0xFF000000 | low[0]
            # The game moves some vertices to video memory. Where is its choice; how lists follow is not.
            if first == 0:
                origin = actual
                seen["first list: in place"] += actual == address + up(end) + bone_bytes(on_disc)
                seen["first list: video memory"] += 0x04000000 <= actual < 0x04200000
                seen["first lists"] += 1
            seen["address as predicted"] += actual == origin + first


def main(disc, seconds=16):
    seen, changed, meshes = collections.Counter(), collections.Counter(), 0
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
                for begin, end, _ in objects(entry):
                    meshes += 1
                    where = offset + begin
                    check_mesh(entry[begin:end], ram[where:offset + end], address + where, seen, changed)
    print(f"{meshes} meshes, {seen['lists']} lists")
    for what in ("box unchanged", "vertex data unchanged"):
        print(f"  {what}: {seen[what]} of {meshes}")
    for what in ("list length unchanged", "lists with an address"):
        print(f"  {what}: {seen[what]} of {seen['lists']}")
    print(f"  address as predicted: {seen['address as predicted']} of {seen['lists with an address']}")
    print(f"  first list's vertices: in place {seen['first list: in place']}, in video memory "
          f"{seen['first list: video memory']}, of {seen['first lists']}")
    print("  words the game changed, by command:", {f"{k:02X}": n for k, n in sorted(changed.items())})
    placed = seen["first list: in place"] + seen["first list: video memory"] == seen["first lists"]
    return 0 if meshes and placed and seen["address as predicted"] == seen["lists with an address"] > 0 else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: watch_meshes.py ISO")
    sys.exit(main(pathlib.Path(sys.argv[1])))
