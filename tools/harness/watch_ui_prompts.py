#!/usr/bin/env python3
"""Check what the prompt of an action says, and the teammate's state (docs/re/ui-hud.md). Takes an FTB2 ISO, its extracted files, and a state of the third mission's start.

The text is read where the movie `actions` gets it, and compared by the hash of what the disc's table has; no text is printed or kept here.
"""
import pathlib
import struct
import sys
import tempfile

from psp import launch
from watch_gameplay_common import Claims, u32
from watch_gameplay_ranges import PLANT, RESTRAIN, SHOWN, Bench

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_zrdr import entries  # noqa: E402
from check_ui_text import Texts  # noqa: E402

SAID = SHOWN - 0x100  # where the text is, and a word later whether there is one
RESTRAIN_TEXT = 0x5D720EE2
FOLLOWS = 0x08D3CD64  # what the movie `spinfobox` gets as aistate2
ORDERS = {"fire at will": (("left", "left", "cross"), 1), "hold fire": (("left", "left", "down", "cross"), 1), "hold position": (("left", "left", "down", "down", "down", "cross"), 0),
          "move": (("up", "cross"), 0), "cover": (("down", "cross"), 0)}
MARK = b"{Sq} "


def said(psp):
    return psp.read(SAID, 128).split(b"\0")[0]


def main(disc, directory, state):
    claims = Claims()
    files = (p.read_bytes() for p in sorted(directory.rglob("*.ZDB")))
    texts = Texts(next(e for data in files for _, e in entries(data, b"LOCZ")))
    ways = {}
    for path in sorted(directory.rglob("*.ZDB")):
        for _, entry in entries(path.read_bytes(), b"ACTN"):
            end, = struct.unpack_from("<I", entry, 4)
            for at in struct.unpack_from(f"<{(end - 0x14) // 4}I", entry, 0x14):
                way, text = struct.unpack_from("<I", entry, at + 0x3C)[0] & 15, struct.unpack_from("<I", entry, at + 0x5C)[0]
                if text:
                    ways.setdefault(way, []).append(texts.get(text) is not None)
    known = sum(sum(v) for v in ways.values())
    claims.check(known == 1381 and sum(len(v) for v in ways.values()) == known + 30, f"of the words at 5C of the records {known} are hashes of texts, of {sum(len(v) for v in ways.values())} that are not 0")
    with tempfile.TemporaryDirectory(dir=state.parent) as folder, launch(disc, stopped=True, graphics="null") as psp:
        psp.run_for(1_000_000)
        bench = Bench(psp, directory, state, pathlib.Path(folder) / "prompts.ppst")
        claims.check(bench.find(bench.mission.where(bench.worker), 14, RESTRAIN), "somebody can be restrained")
        claims.check(said(psp) == MARK + texts.get(RESTRAIN_TEXT), "it says the square and the text of that hash")
        charge = said(psp)
        bench.again()
        psp.run_for(500_000)
        claims.check(bench.prompt() == 0, "control, there is no prompt at the start")
        place = bench.mission.shown(["gn_C4_E"])["gn_C4_E"][1]
        if bench.find(place, 20, PLANT):
            text = said(psp)
            same = [h for h in texts.hashes if MARK + texts.get(h) == text]
            claims.check(text.startswith(MARK) and text != charge and not same, f"a charge has words of its own, which no text of the table is ({len(same)})")
        else:
            claims.check(False, "no charge was found")
        for name, (presses, want) in ORDERS.items():
            bench.again()
            psp.run_for(500_000)
            before = u32(psp, FOLLOWS)
            for button in ("circle", *presses):
                tap(psp, button)
            psp.run_for(2_000_000)
            held = u32(psp, FOLLOWS)
            if name == "move":
                claims.check(held == 1, "on the way it is 1")
                for _ in range(20):
                    psp.run_for(700_000)
                held = u32(psp, FOLLOWS)
            for button in ("circle", "left", "left", "down", "down", "cross"):
                tap(psp, button)
            psp.run_for(2_000_000)
            claims.check((before, held, u32(psp, FOLLOWS)) == (1, want, 1), f"the teammate's state is 1, after {name} {held}, after follow 1")
    return claims.done()


def tap(psp, button):
    for down, us in ((True, 120_000), (False, 350_000)):
        psp.client.call("input.buttons.send", buttons={button: down})
        psp.run_for(us)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_ui_prompts.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
