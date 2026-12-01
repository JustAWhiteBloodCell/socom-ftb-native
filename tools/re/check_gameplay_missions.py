#!/usr/bin/env python3
"""usage: check_gameplay_missions.py DIRECTORY

Check every claim marked confirmed and static in docs/re/gameplay-missions.md on all MSNd entries of FTB2. Wrong strides
are tried too, and must fail.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
import check_gameplay_collision as collision  # noqa: E402
from check_gameplay_zrdr import entries  # noqa: E402

HEADER, SECTIONS = 0x90, 7
OBJECTIVES, TASKS, AREAS, GROUPS = 1, 2, 3, 4
STRIDES = {OBJECTIVES: 0xA0, TASKS: 0xF0, AREAS: 0x44, GROUPS: 0x100}
# Named for what the tasks of a kind name, and in one mission for what completes them.
KINDS = {0: "script", 1: "1", 2: "2", 3: "restrain", 5: "pick up", 6: "photograph", 7: "destroy", 8: "demolish", 11: "eliminate", 12: "region"}
ELIMINATE, REGION = 11, 12
TASK_KIND, TASK_REGIONS, TASK_AREAS = 0x78, 0x54, 0xD8

AFTER = 0x84  # of an objective
NODE_KINDS, TASK_NODE = (5, 6, 7, 8), 0x7C


def u32(entry, at):
    return struct.unpack_from("<I", entry, at)[0]


def sections(entry):
    """(begin, end, whole size) of each section."""
    out = []
    for i in range(SECTIONS):
        begin, end, capacity, size = struct.unpack_from("<4I", entry, 0x1C + 16 * i)
        if not 0 < begin <= end == capacity <= len(entry) or begin + size > len(entry) or end > begin + size:
            raise ValueError("section")
        out.append((begin, end, size))
    return out


def vector(entry, at):
    """Words of a vector: begin, end, capacity, size."""
    begin, end = struct.unpack_from("<2I", entry, at)
    return list(struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin)) if begin <= end <= len(entry) and (end - begin) % 4 == 0 else None


def nested(entry, at):
    """Words of a vector of vectors."""
    begin, end = struct.unpack_from("<2I", entry, at)
    if not begin <= end <= len(entry) or (end - begin) % 16:
        return None
    return [vector(entry, k) for k in range(begin, end, 16)]


def records(entry, section, stride):
    begin, end, _ = sections(entry)[section]
    return range(begin, end, stride)


def objectives(entry):
    """name hash, title hash, activating hash, (x, z), flags, sets of task numbers"""
    for at in records(entry, OBJECTIVES, STRIDES[OBJECTIVES]):
        yield (u32(entry, at + 0x30), u32(entry, at + 0x34), u32(entry, at + 0x38), struct.unpack_from("<2f", entry, at + 0x3C),
               u32(entry, at + 0x44), nested(entry, at + 0x60))


def tasks(entry):
    """offset, kind, regions, areas"""
    for at in records(entry, TASKS, STRIDES[TASKS]):
        yield at, u32(entry, at + TASK_KIND) & 31, vector(entry, at + TASK_REGIONS), vector(entry, at + TASK_AREAS)


def areas(entry):
    """number, sets of groups"""
    for at in records(entry, AREAS, STRIDES[AREAS]):
        yield u32(entry, at + 4), nested(entry, at + 0x10)


def groups(entry):
    for at in records(entry, GROUPS, STRIDES[GROUPS]):
        yield entry[at + 4:at + 28].split(b"\0")[0]


def level_nodes(path):
    """Hashes of the nodes of the level beside a mission's file."""
    out = set()
    for level in sorted(path.parent.glob("*")):
        if level.name.upper().startswith("ISLAND") and level.suffix.lower() == ".zdb":
            for tag, _, entry in collision.entries(level.read_bytes()):
                if tag == "ISLE":
                    out |= {collision.word(entry, node + 4) for root in collision.worlds(entry) for node, _ in collision.nodes(entry, root)}
    return out


def main():
    seen, bad, totals, wrong = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    count = 0
    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for _, entry in entries(path.read_bytes(), b"MSNd"):
            count += 1
            try:
                found = sections(entry)
            except (ValueError, struct.error):
                claim(False, "seven sections, each begin, end, the end again and a size")
                continue
            claim(True, "seven sections, each begin, end, the end again and a size")
            claim(found[0][0] == HEADER and all(b + s == following[0] for (b, _, s), following in zip(found, found[1:]))
                  and found[-1][0] + found[-1][2] == len(entry), "a section's size reaches the next section, the last one the end")
            for section, stride in STRIDES.items():
                begin, end, _ = found[section]
                claim((end - begin) % stride == 0, "a section holds whole records: objectives A0, tasks F0, areas 44, groups 100")
                for other in (stride - 4, stride + 4):
                    wrong[f"section {section}, records of {other:X}"] += (end - begin) % other == 0 and end > begin
            task_list, area_list, group_list = list(tasks(entry)), list(areas(entry)), list(groups(entry))
            totals["objectives"] += len(list(objectives(entry)))
            totals["tasks"] += len(task_list)
            totals["areas"] += len(area_list)
            totals["groups"] += len(group_list)
            for *_, sets in objectives(entry):
                claim(sets is not None and all(s is not None and all(t < len(task_list) for t in s) for s in sets), "objectives name tasks that exist")
            at_all = list(records(entry, OBJECTIVES, STRIDES[OBJECTIVES]))
            known = {u32(entry, at + offset) for at in at_all for offset in (0x8, 0x30)}
            for at in at_all:
                before = vector(entry, at + AFTER)
                claim(before is not None and all(h in known - {u32(entry, at + 8), u32(entry, at + 0x30)} for h in before),
                      "the words of the vector at 84 of an objective are other objectives', by their variable (30) or by 08")
                if before:
                    totals["objectives that come after others"] += 1
                    claim(not u32(entry, at + 0x98) & 4, "an objective with such a vector has not bit 2 of the word at 98")
            for _, kind, regions, own in task_list:
                totals[f"tasks of kind {kind:2} ({KINDS.get(kind, 'unknown')})"] += 1
                claim(bool(regions) == (kind == REGION), "a task names regions exactly if its kind is 12")
                claim(bool(own) == (kind == ELIMINATE), "a task names areas exactly if its kind is 11")
                claim(regions is not None and own is not None and all(a < len(area_list) for a in own), "tasks name areas that exist")
            # A mission for one player is beside its level, and its tasks for that are then all there.
            if path.name.upper() in ("SP.ZDB", "SP1.ZDB", "SP2.ZDB"):
                nodes = level_nodes(path)
                for at, kind, *_ in task_list:
                    if kind in NODE_KINDS:
                        claim(u32(entry, at + TASK_NODE) in nodes, "a task of kind 5, 6, 7 or 8 has the hash of a node of the level at 7C")
                        wrong["the node is at 80"] += u32(entry, at + TASK_NODE + 4) in nodes
                for *_, sets in objectives(entry):
                    for numbers in sets or ():
                        titles = {u32(entry, task_list[t][0] + 0x80) for t in numbers if task_list[t][1] in (5, 6)}
                        if len(numbers) > 1 and len(titles) == 1 and all(task_list[t][1] in (5, 6) for t in numbers):
                            totals[f"sets of {len(numbers)} things to find with {'one title' if 0 not in titles else 'no title'}"] += 1
            for _, sets in area_list:
                claim(sets is not None and all(s is not None and all(g < len(group_list) for g in s) for s in sets), "areas name groups that exist")
            claim(all(g and all(32 < c < 127 for c in g) for g in group_list), "groups have a name")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        ok = n <= count // 3
        bad["control"] += not ok
        print(f"  {'ok ' if ok else 'BAD'} control, {what}: whole in {n} of {count}")
    print(f"  reported: {count} entries")
    for what, n in sorted(totals.items()):
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_gameplay_missions.py DIRECTORY")
    sys.exit(main())
