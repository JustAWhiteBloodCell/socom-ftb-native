#!/usr/bin/env python3
"""usage: check_story.py DIRECTORY

Check every claim marked confirmed and static in docs/re/story.md on all ZANM and MSNd entries of FTB2.
"""
import collections
import pathlib
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
import check_gameplay_missions as missions  # noqa: E402
import check_gameplay_script as scripts  # noqa: E402
from check_characters import every_entry, word  # noqa: E402

CALL_SEQUENCE, VALVE = 0x37, 0x63
SCRIPT, REGION, LAST = 0, 12, 8
OTHERS = ("DYNAMIC", "VCOMMON", "Z", "SP")


def own_symbols(e, animation):
    names = scripts.symbols(e)
    return [names[i] for i in scripts.locals_of(e, animation)]


def name_of(e, animation):
    """The symbol that the low byte of word 0 says."""
    own = own_symbols(e, animation)
    number = word(e, animation) & 0xFF
    return own[number] if number < len(own) else None


def conditions(e, begin, end):
    """Every command from one place to another, with those inside of others."""
    for at, op, words, _ in scripts.commands(e, begin, end):
        yield at, op, words
        inside = {scripts.IF: 8, scripts.ELSEIF: 8, scripts.WHILE: 8, scripts.WAIT_UNTIL: 12}.get(op)
        if inside:
            yield from conditions(e, at + inside, at + 4 * words)


def main():
    run = next(p for p in pathlib.Path(sys.argv[1]).rglob("*") if p.name.upper() == "RUN")
    seen, bad, totals, wrong = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    paths = sorted(p for p in run.rglob("*") if p.suffix.lower() == ".zdb")
    for path in paths:
        for tag, e in every_entry(path.read_bytes()):
            if tag != "ZANM":
                continue
            for a in scripts.animations(e):
                totals["scripts"] += 1
                claim(name_of(e, a) is not None, "the low byte of a script's word 0 is the number of one of its symbols")
                low = word(e, a + 4) & 15
                totals[f"scripts with {low} in the low half byte of word 4"] += 1
                called = set()
                parts = list(scripts.blocks(e, a))
                for at, length in parts:
                    for c, op, words in conditions(e, at + scripts.BLOCK_HEADER, at + length):
                        if op == CALL_SEQUENCE:
                            called.add(word(e, c + 4))
                        if op == VALVE and word(e, c + 12) >> 8 & 0xFF == 3:
                            totals["uses of the variable a script is for"] += 1
                            claim(word(e, c + 4) == 0, "which is named by symbol 0")
                for at, _ in parts:
                    kind = word(e, at + 4)
                    totals[f"blocks of kind {kind:X}"] += 1
                    totals[f"blocks of kind {kind:X} that their script calls"] += word(e, at) in called
    for path in paths:
        found = dict(reversed([(t, e) for t, e in every_entry(path.read_bytes())]))
        if "MSNd" not in found:
            continue
        d = found["MSNd"]
        names = {name_of(e, a) for other in paths if other.parent == path.parent and (other == path or not other.name.upper().startswith(OTHERS))
                 for t, e in every_entry(other.read_bytes()) if t == "ZANM" for a in scripts.animations(e)}
        task_list = list(missions.records(d, missions.TASKS, missions.STRIDES[missions.TASKS]))
        for at in missions.records(d, missions.OBJECTIVES, missions.STRIDES[missions.OBJECTIVES]):
            if word(d, at + 0x7C):
                totals["objectives with a word 7C"] += 1
                totals["of those, a script of the mission or its level"] += word(d, at + 0x7C) in names
            if word(d, at + 0x74):
                totals["objectives with a word 74"] += 1
                totals["of those with a word 74, a script"] += word(d, at + 0x74) in names
            wrong["an objective's word 78"] += word(d, at + 0x78) in names
            if word(d, at + 0x44) & LAST:
                sets = missions.nested(d, at + 0x60)
                tasks = [t for s in sets for t in s]
                claim(len(tasks) == 1 and word(d, task_list[tasks[0]] + 0x78) & 31 == REGION, "an objective with bit 3 of word 44 has one task, a region")
        for at in task_list:
            if word(d, at + 0x78) & 31 == SCRIPT and word(d, at + 0x74):
                claim(word(d, at + 0x74) in names, "word 74 of a task of kind 0, where there is one, is a script")
            elif word(d, at + 0x74):
                totals["tasks of other kinds with a word 74"] += 1
            if word(d, at + 0x6C):
                totals["tasks with a word 6C"] += 1
                totals["of those, such a script"] += word(d, at + 0x6C) in names
            wrong["a task's word 70"] += word(d, at + 0x70) in names
    claim(totals["of those, a script of the mission or its level"] >= totals["objectives with a word 7C"] - 1, "word 7C of an objective is a script, but for one")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        ok = n == 0
        bad["control"] += not ok
        print(f"  {'ok ' if ok else 'BAD'} control, {what}: {n}")
    for what, n in sorted(totals.items()):
        print(f"  {n} {what}")
    return 1 if any(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_story.py DIRECTORY")
    sys.exit(main())
