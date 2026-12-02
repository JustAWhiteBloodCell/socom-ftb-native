#!/usr/bin/env python3
"""usage: watch_sound_names.py ISO

Whether the game finds a stream of a ZAR by its name or by its place (docs/re/zar.md). The game is booted with no saved game
and led into the menus, where it streams 645_001.AT3 of VAGSTORE.ZAR; each stream is known by the first bytes of its data
as they are handed to the decoder. Then the same on a copy of the ISO whose VAGSTORE.ZAR has the names 645_001.AT3 and
645_002.AT3 swapped in its strings, the data where it was: if the game goes by name, it streams the data that was
645_002's. The copy is made below .harness and removed at the end.
"""
import pathlib
import shutil
import struct
import sys
import tempfile

from overrides_iso import record
from psp import WORK, launch
from watch_gameplay_common import Claims
from watch_gameplay_state import SAVED, STEPS
from watch_sound_music import archive

sys.dont_write_bytecode = True
ARCHIVE = "PSP_GAME/USRDIR/RUN/SOUNDS/VAGSTORE.ZAR"
FIRST, SECOND = b"645_001.AT3", b"645_002.AT3"
MENUS = 13  # of watch_gameplay_state's steps: to the menu that plays FIRST
DECODER = "zz_sceAtracSetDataAndGetID"


def streams(disc):
    """Of each stream that the game hands to the decoder: when, and the first bytes of its data."""
    aside = SAVED.with_suffix(".aside")
    if aside.exists():
        sys.exit(f"{aside} is left from an earlier run, put it back first")
    if SAVED.exists():
        SAVED.rename(aside)
    heard = []
    try:
        with launch(disc, stopped=True, graphics="null") as psp:
            psp.run_for(1_000_000)
            start = next(f["address"] for f in psp.client.call("hle.func.list")["functions"] if f["name"] == DECODER)
            begin = psp.status()["us"]

            def run(us):
                psp.client.call("cpu.breakpoint.add", address=start, enabled=True, log=False)
                end = psp.status()["us"] + us
                while (left := end - psp.status()["us"]) > 0:
                    psp.client.call("cpu.runUntilTime", relativeUs=int(left) + 1)
                    while not psp.status()["stepping"]:
                        pass
                    if psp.status()["pc"] == start:
                        block = psp.read(psp.register("a0"), 0x140)
                        at = block.find(b"data")
                        heard.append(((psp.status()["us"] - begin) / 1e6, bytes(block[at + 8:at + 40])))
                        psp.client.call("cpu.breakpoint.remove", address=start)
                        psp.run_for(1000)
                        psp.client.call("cpu.breakpoint.add", address=start, enabled=True, log=False)
                psp.client.call("cpu.breakpoint.remove", address=start)

            for step in STEPS[:MENUS]:
                if isinstance(step, str):
                    psp.press(step, 6, 1_500_000)
                    run(500_000)
                else:
                    run(step * 1_000_000)
            run(10_000_000)
    finally:
        if aside.exists():
            shutil.rmtree(SAVED, ignore_errors=True)
            aside.rename(SAVED)
    return heard


def main(image):
    claims = Claims()
    with open(image, "rb") as disc:
        def read_at(place, count):
            disc.seek(place)
            return disc.read(count)
        _, sector, size = record(read_at, image.stat().st_size, ARCHIVE)
        data = read_at(sector * 2048, size)
    known = {}
    for name, at, length in archive(data):
        begin = data.find(b"data", at, at + 300)
        if begin > 0:
            known[bytes(data[begin + 8:begin + 40])] = name
    names = struct.unpack_from("<I", data, 8)[0]
    text = data[0x64:0x64 + names]
    first, second = text.find(b"\0" + FIRST + b"\0") + 1, text.find(b"\0" + SECOND + b"\0") + 1
    if first <= 0 or second <= 0:
        sys.exit(f"{ARCHIVE} has no {FIRST.decode()} or {SECOND.decode()}")
    del data
    disc_heard = [known.get(h, "unknown") for _, h in streams(image)]
    claims.check(disc_heard[:1] == [FIRST.decode()], f"the disc streams {FIRST.decode()} in the menus: {disc_heard}")
    with tempfile.TemporaryDirectory(dir=WORK) as temporary:
        copy = pathlib.Path(temporary) / "swapped.iso"
        shutil.copyfile(image, copy)
        with open(copy, "r+b") as out:
            for at, name in ((first, SECOND), (second, FIRST)):
                out.seek(sector * 2048 + 0x64 + at)
                out.write(name)
        swapped = [known.get(h, "unknown") for _, h in streams(copy)]
    claims.check(swapped[:1] == [SECOND.decode()], f"with the two names swapped it streams the data named {FIRST.decode()} now, {SECOND.decode()}'s: {swapped}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(pathlib.Path(sys.argv[1]).resolve()))
