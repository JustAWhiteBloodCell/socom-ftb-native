#!/usr/bin/env python3
"""Check what docs/re/gameplay-missions.md says of when objectives are active and can be done, at the starts of missions.

Takes an FTB2 ISO, its extracted files, and pairs of a mission's folder and a state of its start, as FORT_SP chain11.ppst.
"""
import pathlib
import struct
import sys

from psp import launch
from watch_gameplay_common import Claims
from watch_gameplay_mission import entries, objectives
from watch_gameplay_script import memory

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_missions import OBJECTIVES, STRIDES, records, u32, vector  # noqa: E402

ACTIVE, POSSIBLE, NOT_YET = 2, 4, 0x20  # bits of the word at 98
AFTER = 0x84


def value(ram, hashed):
    """A variable by the hash of its name, if just one is found."""
    found, at = [], ram.find(struct.pack("<I", hashed), 0x1000000)
    while at >= 0:
        if at % 4 == 0 and ram[at + 7] in (9, 0x29, 0xA) and ram[at + 6] == 0:
            found.append(at)
        at = ram.find(struct.pack("<I", hashed), at + 1)
    return struct.unpack_from("<I", ram, found[0] + 4)[0] & 0xFFFFFF if len(found) == 1 else None


def main(disc, directory, pairs):
    claims, total, wrong, others = Claims(), 0, [], [0, 0, 0]
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for folder, state in pairs:
            psp.load(pathlib.Path(state).resolve())
            psp.run_for(300_000)
            ram = memory(psp)
            path = next(p for p in sorted(directory.rglob("SP*.ZDB")) if p.parent.name == folder and p.name in ("SP.ZDB", "SP1.ZDB", "SP2.ZDB"))
            entry = next(e for _, e in entries(path.read_bytes(), b"MSNd"))
            for i, (at, objective) in enumerate(zip(records(entry, OBJECTIVES, STRIDES[OBJECTIVES]), objectives(entry))):
                word, after = u32(entry, at + 0x98), vector(entry, at + AFTER)
                same = objective[1] == objective[2]
                active = int(bool(word & ACTIVE) and not word & NOT_YET and not after)
                possible = active if same else int(bool(word & POSSIBLE))
                now = value(ram, objective[1]), value(ram, objective[2])
                total += 1
                if now != (possible, active):
                    wrong.append((folder, i, now, (possible, active), value(ram, objective[0])))
                # Controls: each part of the rule left out.
                others[0] += now[1] != int(bool(word & ACTIVE) and not after)
                others[1] += now[1] != int(bool(word & ACTIVE) and not word & NOT_YET)
                others[2] += now[0] != int(bool(word & POSSIBLE))
    failed = [w for w in wrong if w[4] == 2]
    claims.check(wrong == failed and len(failed) <= 1, f"{total - len(wrong)} of {total} objectives are active and can be done as said; the rest have failed: {wrong}")
    claims.check(all(others), f"controls: without bit 20 {others[0]} are otherwise, without the list {others[1]}, and without the variables that are the same {others[2]}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) < 5 or len(sys.argv) % 2 != 1:
        sys.exit("usage: watch_gameplay_mission_starts.py ISO DIRECTORY FOLDER STATE [FOLDER STATE...]")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), list(zip(sys.argv[3::2], sys.argv[4::2]))))
