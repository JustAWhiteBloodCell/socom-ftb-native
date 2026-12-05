#!/usr/bin/env python3
"""usage: check_sound_overrides.py IMAGE [BUILD]

Sounds of a set heard in the engine, on the player's disc: `disc_sounds IMAGE --stream NAME` plays the sound of the list
whose stream is NAME as the engine plays it, with the player's overrides, and tells a digest of the samples heard. A set
that replaces 645_001.AT3 of VAGSTORE.ZAR with the bytes of 645_002.AT3 must be heard as 645_002.AT3 is. Then a copy of the
image whose VAGSTORE.ZAR has 645_001.AT3 renamed in its strings, so that no entry has that name: nothing is heard, and with
a set that adds a 645_001.AT3 of those bytes, the new entry is heard as 645_002.AT3 is. BUILD is the directory of the
programs, build/release without it. The copy and sets are made below a temporary directory in .harness and removed at the end.
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent / "harness"))
from overrides_iso import record  # noqa: E402
from watch_sound_music import archive  # noqa: E402

sys.dont_write_bytecode = True
ARCHIVE = "PSP_GAME/USRDIR/RUN/SOUNDS/VAGSTORE.ZAR"
FIRST, SECOND = "645_001.AT3", "645_002.AT3"
WORK = pathlib.Path(__file__).resolve().parent.parent / ".harness"


def heard(build, image, env, name, overrides=None):
    """The digest of what is heard of a stream, or None if nothing is."""
    words = [build / "disc_sounds", image, "--stream", name] + (["--overrides", overrides] if overrides else ["--no-overrides"])
    done = subprocess.run([str(w) for w in words], env=env, capture_output=True, text=True, timeout=600)
    found = re.search(r"(\d+) of \d+ samples heard in \d+ s, loudest \S+, samples ([0-9a-f]+)$", done.stdout, re.M)
    if found and done.returncode == (0 if int(found.group(1)) > 0 else 1):
        return found.group(2) if int(found.group(1)) > 0 else None
    sys.exit(f"{' '.join(map(str, words))}: ended with {done.returncode}\n{done.stdout}{done.stderr}")


def set_of(root, name, data):
    """A set named name that has data as FIRST of VAGSTORE.ZAR."""
    folder = root / "UCUS-98645" / name / ARCHIVE
    folder.mkdir(parents=True)
    (folder / FIRST).write_bytes(data)
    return root


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    image = pathlib.Path(sys.argv[1]).resolve()
    build = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "build/release").resolve()
    with open(image, "rb") as disc:
        def read_at(place, count):
            disc.seek(place)
            return disc.read(count)
        _, sector, size = record(read_at, image.stat().st_size, ARCHIVE)
        data = read_at(sector * 2048, size)
    entries = {name: (at, length) for name, at, length in archive(data)}
    if FIRST not in entries or SECOND not in entries:
        sys.exit(f"{ARCHIVE} has no {FIRST} or {SECOND}")
    second = data[entries[SECOND][0]:entries[SECOND][0] + entries[SECOND][1]]
    names = int.from_bytes(data[8:12], "little")
    at = data[0x64:0x64 + names].find(b"\0" + FIRST.encode() + b"\0") + 1
    del data
    if at <= 0:
        sys.exit(f"{ARCHIVE} has {FIRST} in no string")
    results = []

    def claim(ok, what):
        results.append(ok)
        print(("ok  " if ok else "BAD ") + what)

    WORK.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as temporary:
        root = pathlib.Path(temporary)
        env = {**os.environ, "XDG_CACHE_HOME": str(root / "cache"), "XDG_DATA_HOME": str(root / "data")}
        first, wanted = heard(build, image, env, FIRST), heard(build, image, env, SECOND)
        claim(first is not None and wanted is not None and first != wanted, f"the disc's {FIRST} and {SECOND} are heard, and differ: {first} {wanted}")
        replaced = heard(build, image, env, FIRST, set_of(root / "replaced", "replaced", second))
        claim(replaced == wanted, f"{FIRST} replaced by {SECOND}'s bytes is heard as {SECOND}: {replaced}")
        copy = root / "renamed.iso"
        shutil.copyfile(image, copy)
        with open(copy, "r+b") as out:
            out.seek(sector * 2048 + 0x64 + at)
            out.write(b"X")
        gone = heard(build, copy, env, FIRST)
        claim(gone is None, f"with {FIRST} renamed on the disc, it is not heard: {gone}")
        added = heard(build, copy, env, FIRST, set_of(root / "added", "added", second))
        claim(added == wanted, f"{FIRST} added by a set is heard as {SECOND}: {added}")
    print(f"{sum(results)} of {len(results)} claims hold")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
