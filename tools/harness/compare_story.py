#!/usr/bin/env python3
"""Compare the scripts of four missions in the engine with the same ones in the game, and check docs/re/story.md on the way. Takes
an FTB2 ISO, the folder with the states that the watch_gameplay_* scripts make (mission-stand, mission2, mission3, mission4), the
extracted disc, and the disc_story program, which it runs in the Flatpak SDK.

The game says of every script whether it runs, and of every block which command it is at. The engine runs the same scripts for as
long, with a player who stays where the mission starts.
"""
import collections
import pathlib
import struct
import subprocess
import sys

import watch_gameplay_common as game
from psp import ROOT, launch
from watch_gameplay_mission import CHARACTERS, name_hash
from watch_levels import level_in

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
import check_gameplay_missions as missions  # noqa: E402
import check_gameplay_script as scripts  # noqa: E402
from check_characters import every_entry, list_of, word  # noqa: E402
from check_story import name_of, own_symbols  # noqa: E402

RAM, SIZE = 0x08800000, 0x01800000
# The state, its directory, the file that all of its level's kinds of game share, and how many scripts may stand elsewhere: what depends
# on choices and on missions before.
MISSIONS = [("mission-stand", "MOUNTAIN_SP", "MOUNTAIN.ZDB", 1), ("mission2", "POPPY_FIELD_SP", "POPPY_FI.ZDB", 0),
            ("mission3", "HEROIN_COMPLEX_SP", "HEROIN_C.ZDB", 0), ("mission4", "VILLA_SP", "VILLA_SP.ZDB", 2)]
CALLED, RUNNING, ENDED = 1, 4, 5  # states of a script, and the last two of a block
AUTOMATIC, WAITS = 1, 0x104


def running_scripts(memory, run, folder, common):
    """(name, starts itself, state, seconds since it began, [(kind, state, command's offset in words)]) of all scripts."""
    island = next(p.name for p in (run / folder).iterdir() if p.name.upper().startswith("ISLAND"))
    for file in ["SP.ZDB", *sorted([island, common])]:
        for tag, e in every_entry((run / folder / file).read_bytes()):
            starts = scripts.animations(e) if tag == "ZANM" else ()
            if not starts:
                continue
            first = scripts.header(e)(8) + 8
            at = memory.find(e[first:first + min(64, 4 * len(scripts.symbols(e)))])
            base = at - first
            live = lambda place: struct.unpack_from("<I", memory, base + place)[0]  # noqa: E731
            for a in starts:
                parts = []
                for block, _ in scripts.blocks(e, a):
                    here = live(block + 8)
                    parts.append((word(e, block + 4), live(block + 4) >> 8 & 0xFF, (here - RAM - base - block - scripts.BLOCK_HEADER) // 4 if here else 0))
                yield name_of(e, a), word(e, a + 4) & 15 == AUTOMATIC, live(a) >> 24, struct.unpack_from("<f", memory, base + a + 8)[0], parts, own_symbols(e, a)


def engine(disc, program, folder, seconds):
    out = subprocess.run(["flatpak", "run", "--allow=devel", f"--filesystem={ROOT}", f"--filesystem={disc}:ro", "--env=XDG_CACHE_HOME=/tmp", f"--command={program}",
                          "org.freedesktop.Sdk", str(disc), folder, f"{seconds:.3f}"], check=True, capture_output=True, text=True).stdout
    blocks, people, nodes = collections.defaultdict(list), set(), {}
    for line in out.splitlines():
        if line.startswith("person "):
            people.add(int(line.split()[1], 16))
        if line.startswith("node "):
            _, name, shown, why = line.split(" ", 3)
            nodes[int(name, 16)] = (int(shown), why)
        if line.startswith("block "):
            _, number, name, _, runs, status, position = line.split()
            blocks[int(number)].append((int(name, 16), int(runs), int(status), int(position)))
    return blocks, people, nodes


def main(disc, states, extracted, program):
    claims = game.Claims()
    run = next(p for p in extracted.rglob("*") if p.name.upper() == "RUN")
    begun = started = kinds = waits = 0
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for state, folder, common, allowed in MISSIONS:
            game.start(psp, states / f"{state}.ppst", 100_000)
            live = list(running_scripts(psp.read(RAM, SIZE), run, folder, common))
            # A loop rests at its WHILE for a frame, so the game is looked at twice.
            psp.run_for(50_000)
            later = list(running_scripts(psp.read(RAM, SIZE), run, folder, common))
            automatic = [x for x in live if x[1]]
            begun += len(automatic)
            started += sum(x[2] in (RUNNING, ENDED) for x in automatic)
            d = next(e for t, e in every_entry((run / folder / "SP.ZDB").read_bytes()) if t == "MSNd")
            own = {word(d, t + 0x74) for t in missions.records(d, missions.TASKS, 0xF0) if word(d, t + 0x78) & 31 == 0} - {0}
            claims.check(all(x[2] in (RUNNING, ENDED) for x in live if x[0] in own), f"{folder}: the scripts of its {len(own)} tasks of kind 0 have started")
            idle = [x for x in live if not x[1] and x[2] == CALLED]
            claims.check(len(idle) > len(live) // 2, f"{folder}: control, {len(idle)} of {len(live)} scripts have not")
            for x in automatic:
                if x[2] == RUNNING:
                    for kind, at, _ in x[4]:
                        kinds += kind != WAITS
                        waits += kind != WAITS and at in (RUNNING, ENDED)
            seconds = max(x[3] for x in automatic)
            ours, people, nodes = engine(disc, program, folder, seconds)
            first, last = game.u32(psp, CHARACTERS), game.u32(psp, CHARACTERS + 4)
            there = {name_hash(psp, at) for at in struct.unpack(f"<{(last - first) // 4}I", psp.read(first, last - first))}
            right = total = 0
            elsewhere = set()
            for number, (name, _, at, _, parts, _) in enumerate(live):
                mine = ours.get(number, [])
                assert not mine or mine[0][0] == name, "other scripts than the engine's"
                if at != RUNNING:
                    if mine and mine[0][1]:
                        elsewhere.add(number)
                    continue
                if not mine or not mine[0][1]:
                    elsewhere.add(number)
                    continue
                for block, (_, _, status, position) in enumerate(mine):
                    total += 1
                    same = any((there == RUNNING) == bool(status) and (there != RUNNING or place == position) for _, there, place in (parts[block], later[number][4][block]))
                    right += same
                    if not same:
                        elsewhere.add(number)
            # Who is in a run is chosen when it starts, and what asks about people who are in only one of the two goes different ways.
            chance = {n for n in elsewhere if (there ^ people) & set(live[n][5])}
            elsewhere -= chance
            print(f"      left out, as they name people who are in one of the two runs only: {len(chance)}")
            claims.check(len(chance) < 6, f"{folder}: control, those are few")
            claims.check(len(elsewhere) <= allowed and total > 15,
                         f"{folder}: after {seconds:.1f} s {right} of {total} blocks are at the same command; scripts that differ: {len(elsewhere)} of {len(live)}")
            # What of the level is shown: a node is, if it and all above it are. Which of a choice is in a run is chosen too.
            _, entry, _, at, base = level_in(psp.read(RAM, SIZE), extracted)
            live_nodes, ram = {}, psp.read(RAM, SIZE)
            stack = [(n, True) for n in list_of(entry, at + 0x50)]
            while stack:
                n, above = stack.pop()
                here = above and bool(struct.unpack_from("<I", ram, base - RAM + n + 0x98)[0] & 1)
                live_nodes.setdefault(word(entry, n + 4), int(here))
                stack += [(c, here) for c in list_of(entry, n + 0x50)]
            same = [(h, why) for h, (shown, why) in nodes.items() if why != "choice" and live_nodes.get(h) == shown]
            others = [h for h, (_, why) in nodes.items() if why != "choice" and h in live_nodes]
            switched_right, switched_all = sum(why == "switched" for _, why in same), sum(why == "switched" for _, why in nodes.values())
            # One hangs on missions before, in the fourth.
            claims.check(len(others) - len(same) <= allowed // 2 and others, f"{folder}: {len(same)} of {len(others)} nodes that scripts can show or hide are as in the game, {switched_right} of {switched_all} of them switched by then")
            print("      not: " + " ".join(f"{h:08x}" for h in others if h not in {x for x, _ in same}))
            shifted, *_ = engine(disc, program, folder, 0)
            moved = sum(a[1:] != b[1:] for n in ours for a, b in zip(ours[n], shifted.get(n, [])))
            claims.check(moved > 5, f"{folder}: control, at the start {moved} of the engine's blocks are elsewhere")
    claims.check(started == begun > 40, f"{started} of {begun} scripts with 1 in word 4 have started by themselves")
    claims.check(waits == kinds > 100, f"{waits} of {kinds} blocks of them that are not of kind 104 have started")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit("usage: compare_story.py ISO STATES DIRECTORY PROGRAM")
    sys.exit(main(pathlib.Path(sys.argv[1]).resolve(), pathlib.Path(sys.argv[2]).resolve(), pathlib.Path(sys.argv[3]).resolve(), pathlib.Path(sys.argv[4]).resolve()))
