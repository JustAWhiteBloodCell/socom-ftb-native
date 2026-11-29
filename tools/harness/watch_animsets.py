#!/usr/bin/env python3
"""Check docs/re/animsets.md against a running game. Takes as watch_levels.py: an FTB2 ISO, its extracted files and a
save state. Compares the clip that the game filled in beside each clip number with the number stored in that clip.
"""
import collections
import pathlib
import struct
import sys

from psp import USER_RAM, USER_RAM_SIZE, launch

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_animsets import CHOICE, NONE, USES, animsets, choices, numbers, record, table  # noqa: E402


def filled(entry, ram, base):
    """Yields (clip number, file, place) of every place the game filled in, and (number, None, None) of the others."""
    for at in sorted(set(table(entry, USES)[0].values())):
        styles, clip, _, n = record(entry, at)
        # A record with styles has its own clip too; the styles' files are in their own heads.
        place, = struct.unpack_from("<H", ram, base + at + 6)
        yield (clip, ram[base + at + 13], place) if place != NONE else (clip, None, None)
        if styles:
            for _, picks in choices(entry, styles, n):
                file = ram[base + styles + 1]
                for k, (number, _) in enumerate(picks):
                    place, = struct.unpack_from("<H", ram, base + styles + 4 + CHOICE * k + 2)
                    yield (number, file, place) if place != NONE else (number, None, None)
                styles += 4 + CHOICE * len(picks)


def main(disc, directory, state):
    entry, = animsets(directory)
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        psp.run_for(100_000)
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
    # The last lists have no pointers, so they are the same in memory.
    tail = struct.unpack_from("<I", entry, 0x74)[0]
    at = ram.find(entry[tail:tail + 128])
    if at < 0:
        sys.exit("the animation set is not in memory")
    disc_clips = numbers(directory)
    pairs = list(filled(entry, ram, at - tail))
    files = {}
    for number, file, _ in pairs:
        for name, _, _ in disc_clips.get(number, []):
            if file is not None:
                files.setdefault(file, collections.Counter())[name] += 1
    files = {file: names.most_common(1)[0][0] for file, names in files.items()}
    right = wrong = empty = absent = elsewhere = 0
    for number, file, place in pairs:
        if file is None:
            empty += 1
            absent += number not in disc_clips
            elsewhere += number in disc_clips and not {f for f, _, _ in disc_clips[number]} & set(files.values())
        elif any((name, spot) == (files[file], place) for name, spot, _ in disc_clips.get(number, [])):
            right += 1
        else:
            wrong += 1
    print(f"filled in {right + wrong}: {right} are the clip with that number, {wrong} are not; files {files}")
    print(f"not filled in {empty}, of them {absent} with a number that no clip on the disc has and {elsewhere} whose clip is in a file not used")
    return 0 if right and not wrong else 1


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_animsets.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
