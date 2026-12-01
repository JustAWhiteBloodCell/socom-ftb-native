#!/usr/bin/env python3
"""Check when the music of a mission plays (docs/re/sound-list.md). Takes an FTB2 ISO, its extracted files, and a state of the second mission's start.

Tracks are known by the first bytes of their data as they are handed to the decoder; the player only stands.
"""
import pathlib
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims, stick, u32

sys.dont_write_bytecode = True

RATE, SILENCE, SECONDS = 44100, 16, 100
WEIGHTS = (0x08D62E20, 0x08D62E2C)  # of the two sequences where nothing happens


def archive(data):
    """(name, offset, size) of each file, docs/re/zar.md."""
    count, names, first, align = struct.unpack_from("<4I", data, 4)
    table = 0x64 + names
    base = (table + count * 16 + align - 1) // align * align
    for i in range(1, count):
        name, offset, size, _ = struct.unpack_from("<4I", data, table + 16 * i)
        at = 0x64 + name - first
        yield data[at:data.index(b"\0", at)].decode("latin1"), base + offset, size


def tracks(path):
    data, out = path.read_bytes(), {}
    for name, at, size in archive(data):
        begin, fact = data.find(b"data", at, at + 300), data.find(b"fact", at, at + 300)
        if name.startswith("645_") and begin > 0 and fact > 0:
            out[bytes(data[begin + 8:begin + 40])] = name, struct.unpack_from("<I", data, fact + 8)[0] / RATE
    return out


def main(disc, directory, state):
    claims = Claims()
    known = tracks(next(p for p in directory.rglob("*") if p.name.upper() == "VAGSTORE.ZAR"))
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        start = next(f["address"] for f in psp.client.call("hle.func.list")["functions"] if f["name"] == "zz_sceAtracSetDataAndGetID")
        psp.client.call("cpu.breakpoint.add", address=start, enabled=True, log=False)
        begin, heard = psp.status()["us"], []
        while (left := begin + SECONDS * 1_000_000 - psp.status()["us"]) > 0:
            psp.client.call("cpu.runUntilTime", relativeUs=int(left) + 1)
            while not psp.status()["stepping"]:
                pass
            if psp.status()["pc"] == start:
                data = psp.read(psp.register("a0"), 0x140)
                at = data.find(b"data")
                if (track := known.get(bytes(data[at + 8:at + 40]))) is not None:
                    weights = tuple(struct.unpack("<f", struct.pack("<I", u32(psp, w)))[0] for w in WEIGHTS)
                    heard.append(((psp.status()["us"] - begin) / 1e6, *track, weights))
        psp.client.call("cpu.breakpoint.remove", address=start)
    gaps = [(b[0] - a[0], a[2]) for a, b in zip(heard, heard[1:])]
    claims.check(len(heard) >= 3, f"{len(heard)} tracks in {SECONDS} s")
    claims.check(gaps and all(0 < gap - length - SILENCE + 0.7 < 1.4 for gap, length in gaps), "each begins its predecessor's length and 16 s after that: " + ", ".join(f"{gap - length:.2f}" for gap, length in gaps))
    claims.check(all(abs(sum(w) - 1) < 0.01 and (abs(max(w) - 0.5) < 0.01 or abs(max(w) - 10 / 11) < 0.01) for *_, w in heard), "the chances of the two are even, or ten to one")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_sound_music.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
