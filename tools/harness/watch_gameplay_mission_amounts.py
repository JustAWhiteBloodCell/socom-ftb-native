#!/usr/bin/env python3
"""Check how many tasks of each objective are in a run, and of which sets, at starts of missions (docs/re/gameplay-missions.md).

Takes an FTB2 ISO, its extracted files, and triples of a folder, its mission's file and a state of a start, as FORT_SP SP.ZDB chain11.ppst.
"""
import pathlib
import struct
import sys
import zlib

from psp import launch
from watch_gameplay_ai import CHARACTERS, name_hash
from watch_gameplay_common import Claims, u32
from watch_gameplay_mission import entries, groups, objectives, tasks
from watch_gameplay_script import memory

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_missions import OBJECTIVES, STRIDES, records  # noqa: E402

PEOPLE, THINGS = (1, 2, 3), (5, 6, 7, 8)  # kinds
CHOSEN = 0x100000  # in the word at 44 of a dynamic mission's, as loaded


def variable_there(ram, hashed):
    found, at = 0, ram.find(struct.pack("<I", hashed), 0x1000000)
    while at >= 0:
        found += at % 4 == 0 and ram[at + 5] == ram[at + 6] == 0 and 0 < ram[at + 7] < 0x40
        at = ram.find(struct.pack("<I", hashed), at + 1)
    return found == 1


def main(disc, directory, triples):
    claims, checked, wrong, uneven, dealt = Claims(), 0, [], [], 0
    other = 0
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for folder, file, state in triples:
            psp.load(pathlib.Path(state).resolve())
            psp.run_for(200_000)
            ram = memory(psp)
            data = next(p for p in sorted(directory.rglob(file)) if p.parent.name == folder).read_bytes()
            entry = next(e for _, e in entries(data, b"MSNd"))
            every, names = list(tasks(entry)), list(groups(entry))
            begin, end = u32(psp, CHARACTERS), u32(psp, CHARACTERS + 4)
            here = {name_hash(psp, at) for at in struct.unpack(f"<{(end - begin) // 4}I", psp.read(begin, end - begin))}

            def there(task):
                at, kind = every[task][0], every[task][1]
                if kind in PEOPLE:
                    group = names[struct.unpack_from("<I", entry, at + 0x50)[0] & 0xFFFF]
                    return any(zlib.crc32(group + b"_Dyn_%d" % k) in here for k in range(6))
                return variable_there(ram, struct.unpack_from("<I", entry, at + 0xA4)[0])

            rows = list(records(entry, OBJECTIVES, STRIDES[OBJECTIVES]))
            for i, (at, objective) in enumerate(zip(rows, objectives(entry))):
                sets = objective[5]
                kinds = {every[t][1] for one in sets for t in one}
                if not variable_there(ram, objective[0]) or not kinds or not kinds <= set(PEOPLE + THINGS):
                    continue
                least, more = struct.unpack_from("<2H", entry, at)
                counts = [sum(there(t) for t in one) for one in sets]
                whole = sum(len(one) for one in sets)
                low, high = min(least, whole), min(least + more, whole)
                checked += 1
                if not low <= sum(counts) <= high:
                    wrong.append((folder, i, (least, more), counts))
                # A set gets a second one only if every set that has any left has one.
                top = max(counts)
                if any(count < top - 1 and count < len(one) for count, one in zip(counts, sets)):
                    uneven.append((folder, i, counts))
                dealt += top > 1 and len(sets) > 1
                other += sum(counts) != len(sets)  # control: one of each set
    claims.check(not wrong and checked > 20, f"{checked - len(wrong)} of {checked} objectives have as many tasks in the run as the word at 00 says: {wrong}")
    claims.check(not uneven and dealt >= 2, f"none has two of one set while another has none, with {dealt} that have two of one: {uneven}")
    claims.check(other > 3, f"control, one of each set: {other} of {checked} are otherwise")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) < 6 or len(sys.argv) % 3 != 0:
        sys.exit("usage: watch_gameplay_mission_amounts.py ISO DIRECTORY FOLDER FILE STATE [FOLDER FILE STATE...]")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), list(zip(sys.argv[3::3], sys.argv[4::3], sys.argv[5::3]))))
