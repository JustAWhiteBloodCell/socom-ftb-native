#!/usr/bin/env python3
"""Watch a game load ZDB files and check it against docs/re/zdb.md. Takes an ISO (not a CSO).

For every ZDB opened during boot: the reads must be header, table, then the whole data area, and RAM must
then hold the header and table. Whether a data area is seen intact is only reported: the game rewrites
some in place, sometimes before the first sample. Prints layout facts only, never contents.
"""
import collections
import pathlib
import re
import struct
import sys

from psp import launch

SECTOR = 2048
SEEN = "RAM seen holding the data area as stored (reported only)"
STEP_US = 250
# The game fills word 54 of each entry once the table is in RAM, and may then change word 48.
RUNTIME_WORDS = (0x48, 0x54)


def stored(table):
    """A table without the fields the game rewrites."""
    kept = bytearray(table)
    for at in range(0, len(kept), 0x58):
        for word in RUNTIME_WORDS:
            kept[at + word:at + word + 4] = b"\0" * 4
    return bytes(kept)


OPEN = re.compile(r"^(\w+)=sceIoOpen(?:Async)?\(disc0:/sce_lbn0x([0-9a-f]+)_size0x([0-9a-f]+)", re.I)
READ = re.compile(r"=sceIoRead(?:Async)?\((\w+), ([0-9a-f]{8}), (\d+)\)")
# Not the async call's own line: that returns 0 at once, and the position comes in the ASYNC line.
SEEK = re.compile(r"^(?:ASYNC (?=.*Async)|(?!.*Async))(\d+) ?= ?sceIoLseek(?:32|Async)?\((\w+),")
CLOSE = re.compile(r"=sceIoClose(?:Async)?\((\w+)\)")


def zdb_sectors(iso):
    """First sector -> (name, size) of each ZDB, from the disc's directory."""
    found = {}

    def walk(lba, size):
        iso.seek(lba * SECTOR)
        data, at = iso.read(size), 0
        while at < len(data):
            length = data[at]
            if length == 0:
                at = (at // SECTOR + 1) * SECTOR
                continue
            record = data[at:at + length]
            where, count = struct.unpack_from("<I", record, 2)[0], struct.unpack_from("<I", record, 10)[0]
            name = record[33:33 + record[32]]
            if record[25] & 2:
                if name not in (b"\0", b"\1"):
                    walk(where, count)
            elif name.upper().split(b";")[0].endswith(b".ZDB"):
                found[where] = (name.split(b";")[0].decode("latin1"), count)
            at += length

    iso.seek(16 * SECTOR)
    root = iso.read(SECTOR)[156:190]
    walk(struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0])
    return found


def main(disc, seconds):
    iso = open(disc, "rb")
    sectors = zdb_sectors(iso)
    handles, loads, pending, results = {}, [], [], collections.Counter()
    logs = []
    with launch(disc, stopped=True) as psp:
        psp.pause()
        for channel in ("sceIo", "FileSystem"):
            psp.client.call("log.channel.set", channel=channel, level="debug", enabled=True)
        receive = psp.client.recv

        def recording(deadline):
            message = receive(deadline)
            if message.get("event") == "log":
                logs.append(message["message"].strip())
            return message

        psp.client.recv = recording
        for _ in range(int(seconds * 1_000_000) // STEP_US):
            psp.run_for(STEP_US)
            # Reads seen in an earlier step have landed by now, or land in this one.
            for load, offset, address, size in list(pending):
                iso.seek(load["lba"] * SECTOR + offset)
                got, want = psp.read(address, size), iso.read(size)
                if offset == 0xC8:
                    got, want = stored(got), stored(want)
                # Given up after a while: by then the game may have reused the memory.
                load["tries"][offset] += 1
                if got == want or load["tries"][offset] > 200:
                    pending.remove((load, offset, address, size))
                if got == want:
                    load["ram"].add(offset)
            for line in logs:
                if m := OPEN.search(line):
                    handles.pop(m[1], None)
                    lba, size = int(m[2], 16), int(m[3], 16)
                    if lba in sectors:
                        load = {"lba": lba, "size": size, "pos": 0, "reads": [], "ram": set(), "tries": collections.Counter()}
                        handles[m[1]] = load
                        loads.append(load)
                elif (m := READ.search(line)) and m[1] in handles:
                    load, size = handles[m[1]], int(m[3])
                    load["reads"].append((load["pos"], size))
                    pending.append((load, load["pos"], int(m[2], 16), size))
                    load["pos"] += size
                elif (m := SEEK.search(line)) and m[2] in handles:
                    handles[m[2]]["pos"] = int(m[1])
                elif m := CLOSE.search(line):
                    handles.pop(m[1], None)
            logs.clear()
    for load in loads:
        name, size = sectors[load["lba"]]
        iso.seek(load["lba"] * SECTOR)
        head = iso.read(0xC8)
        base, span = struct.unpack_from("<2I", head, 0x10)
        count, = struct.unpack_from("<I", head, 0xC4)
        wanted = [(0, 0xC8), (0xC8, count * 0x58), (base, span)]
        checks = {"opened with the size in the directory": load["size"] == size,
                  "reads are header, table, whole data area": load["reads"] == wanted,
                  "RAM held the header as stored": 0 in load["ram"],
                  "RAM held the table, but for runtime words": 0xC8 in load["ram"],
                  SEEN: base in load["ram"]}
        for what, ok in checks.items():
            results[what, ok] += 1
        wrong = [what for what, ok in checks.items() if not ok and what != SEEN]
        print(f"{name}: {count} entries, {span} data bytes", "ok" if not wrong else wrong, "" if checks[SEEN] else "(data not seen intact)")
        if load["reads"] != wanted:
            print("  reads", load["reads"], "wanted", wanted)
    print(f"{len(loads)} ZDB loads")
    for what in sorted({w for w, _ in results}):
        print(f"  {what}: {results[what, True]} of {len(loads)}")
    return 0 if loads and not any(n for (what, ok), n in results.items() if not ok and what != SEEN) else 1


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit("usage: watch_zdb.py ISO [EMULATED_SECONDS]")
    sys.exit(main(pathlib.Path(sys.argv[1]), float(sys.argv[2]) if len(sys.argv) == 3 else 4))
