#!/usr/bin/env python3
"""Check what the armory offers and costs (docs/re/ui-missions.md). Takes an FTB2 ISO and its extracted files. Needs the states of watch_ui_menus.py.

What each slot should offer is read from the WEAP entry of GLOBAL.ZDB, and compared with the texts that are drawn as the item is changed. No text is printed.
"""
import pathlib
import re
import struct
import sys
import tempfile
import zlib

from compare_ui_play import libraries, record
from psp import launch
from watch_ui_common import STATES, Claims

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_zrdr import entries  # noqa: E402
from check_ui_text import Texts  # noqa: E402

BUTTONS = ("down", "up", "left", "right", "cross", "circle", "triangle", "square")
TEXT, CLASS, SUBCLASS, COST, NEEDS, SELF = 0x198, 0x1A4, 0x1A8, 4, 8, 0x194
PRIMARY, SECONDARY = (zlib.crc32(n) for n in (b"PRIMARY", b"SECONDARY"))
EQUIPMENT = {zlib.crc32(b"GRENADE"), zlib.crc32(b"EQUIPMENT")}
LEFT_OUT = {0xFE503176, 0x1C02A7EE}  # subclasses of equipment, a guess
FIRST = {"primary": (260, 1440), "secondary": (3800, 1440), "equipment": (7340, 1440)}
PATHS = {"primary": (), "secondary": ("right",), "equipment": ("right", "right")}


def weapons(entry, texts):
    """[(text, class, subclass, cost, needs)] in the order of the records."""
    out = []
    for at in range(0x40, len(entry) - 0x1B0, 4):
        if struct.unpack_from("<I", entry, at + SELF)[0] == at:
            word = lambda offset: struct.unpack_from("<I", entry, at + offset)[0]
            out.append((texts.get(word(TEXT)), word(CLASS), word(SUBCLASS), word(COST), word(NEEDS)))
    return out


def main(disc, directory):
    claims, libs = Claims(), libraries(directory)
    files = [p.read_bytes() for p in sorted(directory.rglob("*.ZDB"))]
    texts = Texts(next(e for data in files for _, e in entries(data, b"LOCZ")))
    (path,) = [p for p in directory.rglob("GLOBAL.ZDB")]
    every = weapons(next(e for _, e in entries(path.read_bytes(), b"WEAP")), texts)
    of = {"primary": [w for w in every if w[1] == PRIMARY], "secondary": [w for w in every if w[1] == SECONDARY],
          "equipment": [w for w in every if w[1] in EQUIPMENT and w[2] not in LEFT_OUT]}
    with launch(disc, stopped=True, graphics="null") as psp, tempfile.TemporaryDirectory(dir=STATES) as folder:
        saved = pathlib.Path(folder) / "armory.ppst"

        def tap(*buttons, wait=700_000):
            for button in buttons:
                for down, us in ((True, 90_000), (False, wait)):
                    psp.client.call("input.buttons.send", buttons={button: down})
                    psp.run_for(us)

        def shown():
            _, frames = record(psp, {}, 1, libs)
            return {(round(at[0]), round(at[1])): t for drawn in frames[0][1].values() for at, t in drawn.items()}

        psp.run_for(1_000_000)
        psp.load(STATES / "ui-team.ppst")
        psp.client.call("input.buttons.send", buttons=dict.fromkeys(BUTTONS, False))
        psp.run_for(1_500_000)
        tap("cross", wait=1_500_000)
        tap("cross", wait=2_000_000)
        psp.save(saved)
        total, costly = 0, 0
        for slot, way in PATHS.items():
            psp.load(saved)
            psp.client.call("input.buttons.send", buttons=dict.fromkeys(BUTTONS, False))
            psp.run_for(900_000)
            tap(*way)
            tap("cross", wait=900_000)
            seen = []
            for _ in range(30):
                now = shown()
                # The one that belongs to what is chosen is drawn with its number; those of the two below are in pieces.
                cost = next((int(m[1]) for t in now.values() if (m := re.fullmatch(r" CE Cost: (\d+)", t))), 0)
                item = now.get(FIRST[slot], "").encode("latin-1", "replace"), cost
                if seen and item[0] == seen[0][0]:
                    break
                seen.append(item)
                tap("right")
            offered = [w for w in of[slot] if w[4] == 0]
            names = [w[0] for w in offered]
            known = [i for i, _ in seen if i in names]
            claims.check(len(seen) > 4 and set(known) == set(names), f"{slot}: the {len(names)} items with 0 in word 8 are offered, of {len(of[slot])} of its classes; {len(seen) - len(known)} others")
            start = names.index(known[0])
            claims.check(known == names[start:] + names[:start], f"{slot}: in the order of the records, and round")
            right = sum(cost == next(w[3] for w in offered if w[0] == i) for i, cost in seen if i in names)
            claims.check(right == len(known), f"{slot}: {right} of {len(known)} cost what word 4 says")
            total, costly = total + right, costly + sum(cost > 0 for _, cost in seen)
            claims.check(len(of[slot]) > len(offered) or slot == "equipment", f"{slot}: control, {len(of[slot]) - len(offered)} that need something are not offered")
        claims.check(total >= 24 and costly >= 8, f"{total} costs, {costly} of them not 0")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_ui_armory.py ISO DIRECTORY")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])))
