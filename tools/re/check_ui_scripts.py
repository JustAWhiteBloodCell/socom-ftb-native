#!/usr/bin/env python3
"""usage: check_ui_scripts.py DIRECTORY

Check every claim marked confirmed and static in docs/re/ui-scripts.md on the scripts of FTB2.
"""
import collections
import pathlib
import sys
import zlib

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_script import BLOCK_HEADER, animations, blocks, commands, locals_of, symbols, u32  # noqa: E402
from check_gameplay_zrdr import entries  # noqa: E402
from check_ui_movies import GET_URL, Movie, instructions, library  # noqa: E402

CALL_SEQUENCE, PROGRAM, FLASH_PLAY, FLASH_STOP, REGION = 0x37, 0x44, 0x55, 0x56, 0x5A
WITH_SCRIPT, WHEN_CALLED = 2, 4
MISSIONS = 14


def crc(name):
    return zlib.crc32(name.encode())


def main():
    seen, bad, wrong, total = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    files = [p for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.suffix.lower() == ".zdb"]
    movies, asked, missions = set(), collections.Counter(), set()
    for _, entry in entries(next(p for p in files if p.name.upper() == "FLASH_SP.ZDB").read_bytes(), b"FSHl"):
        for at in library(entry)[1]:
            movie = Movie(entry, at)
            movies.add(movie.hash)
            for code in movie.codes():
                for _, op, values, _ in instructions(code):
                    if op == GET_URL:
                        what, argument = (movie.strings[v:].split(b"\0")[0].decode("latin1") for v in values)
                        if what == "FSCommand:zanim_Play":
                            asked[argument] += 1
                        elif what == "FSCommand:OpsMap_SetMission":
                            missions.add(crc(argument.split(" ")[0]))
    by_load = collections.Counter()
    for path in files:
        menu = path.name.upper() == "UI_FLASH.ZDB"
        for _, entry in entries(path.read_bytes(), b"ZANM"):
            names = symbols(entry)
            scripts = {}
            for animation in animations(entry):
                own = [names[i] for i in locals_of(entry, animation)]
                claim(own[0] == crc("NA") and len(own) > 1, "symbol 0 of a script is NA, and there is another")
                wrong["symbol 2 is NA"] += len(own) > 2 and own[2] == crc("NA")
                scripts[own[1]] = own
                by_load[menu, u32(entry, animation + 4) & 0xF] += 1
                parts = list(blocks(entry, animation))
                called = set()
                for at, length in parts:
                    for c, op, words, _ in commands(entry, at + BLOCK_HEADER, at + length):
                        operands = [u32(entry, c + 4 + 4 * k) for k in range(words - 1)]
                        if op == CALL_SEQUENCE and operands[0] < len(own):
                            called.add(own[operands[0]])
                        elif op == REGION and menu:
                            claim(operands[0] in missions, "REGION_CMD of the menus names a mission of the map")
                            wrong["the next word does"] += operands[1] in missions
                        elif op in (FLASH_PLAY, FLASH_STOP) and menu:
                            claim(operands[0] in movies, "FLASH_PLAY and FLASH_STOP of the menus name a movie of the menus")
                        elif op == PROGRAM and menu:
                            total["command 44 of the menus"] += 1
                            total["and begins with a symbol of its script"] += 1 < operands[0] < len(own)
                for at, _ in parts:
                    kind = u32(entry, at + 4) & 0xFF
                    claim(kind in (WITH_SCRIPT, WHEN_CALLED), "the low byte of a block's second word is 2 or 4")
                    claim(len(parts) > 1 or kind == WITH_SCRIPT, "the only block of a script has 2")
                    if len(parts) > 1 and own[u32(entry, at)] in called:
                        total["called blocks with 4"] += kind == WHEN_CALLED
                        total["called blocks with 2"] += kind == WITH_SCRIPT
                    elif len(parts) > 1 and kind == WITH_SCRIPT:
                        total["blocks with 2 that nothing in the script calls"] += 1
            if menu:
                claim(len(missions) == MISSIONS, "the map has 14 missions")
                for name in asked:
                    total["names that zanim_Play gives"] += 1
                    total["and that are no script's symbol 1 here"] += crc(name) not in scripts
                    wrong["zanim_Play names a symbol 2"] += any(len(own) > 2 and own[2] == crc(name) for own in scripts.values())
                claim(total["and that are no script's symbol 1 here"] <= total["names that zanim_Play gives"] // 20, "zanim_Play names scripts of UI_FLASH.ZDB by symbol 1")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        limit = seen["symbol 0 of a script is NA, and there is another"] // 100
        bad["control"] += n > limit
        print(f"  {'BAD' if n > limit else 'ok '} control, {what}: {n}")
    for what, n in sorted(total.items()):
        print(f"  reported: {what}: {n}")
    print("  reported: low half byte of a script's second word, menus or not:", dict(by_load))
    return 1 if sum(bad.values()) else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_ui_scripts.py DIRECTORY")
    sys.exit(main())
