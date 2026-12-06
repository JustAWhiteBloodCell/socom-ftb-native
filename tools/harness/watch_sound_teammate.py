#!/usr/bin/env python3
"""Check which file is the people's bank of a mission, by the teammate chosen (docs/re/sound-list.md, "Banks").

    watch_sound_teammate.py ISO DIRECTORY    needs .harness/states/ui-team.ppst (watch_ui_menus.py ISO make)

For each of the three teammates: choose them on the team screen, deploy, and look in RAM for pieces of P1A_B, P1A_L and
P1A_W that the other two do not have.
"""
import pathlib
import sys

from compare_ui_play import libraries, record
from psp import launch
from watch_ui_common import STATES, Claims

BUTTONS = ("down", "up", "left", "right", "cross", "circle", "triangle", "square", "start")
MATES = {"WRAITH": "W", "BRONCO": "B", "LONESTAR": "L"}  # in the order of the list of teammates
PIECE, EVERY, LOOKED = 32, 2048, 12


def main(disc, directory):
    claims, libs = Claims(), libraries(directory)
    sounds = next(directory.rglob("SOUNDS"))
    files = {s: (sounds / f"P1A_{s}.BNK").read_bytes() for s in "BLW"}
    own = {}
    for s, data in files.items():
        pieces = sorted({data[i:i + PIECE] for i in range(0x1000, len(data) - PIECE, EVERY)})
        own[s] = [p for p in pieces if len(set(p)) > 8 and all(p not in files[o] for o in files if o != s)][:LOOKED]
    claims.check(all(len(p) == LOOKED for p in own.values()), "each file has pieces of its own")
    with launch(disc, stopped=True, graphics="null") as psp:
        def tap(button, wait=900_000):
            for down, us in ((True, 90_000), (False, wait)):
                psp.client.call("input.buttons.send", buttons={button: down})
                psp.run_for(us)

        def shown():
            _, frames = record(psp, {}, 1, libs)
            return {t for drawn in frames[0][1].values() for t in drawn.values()}

        psp.run_for(1_000_000)
        for downs, (name, letter) in enumerate(MATES.items()):
            psp.load(STATES / "ui-team.ppst")
            psp.client.call("input.buttons.send", buttons=dict.fromkeys(BUTTONS, False))
            psp.run_for(1_500_000)
            # Into the list, to the teammate's Change Character, the list of three, the one, and Continue.
            for button in ["cross", "down", "cross"] + ["down"] * downs:
                tap(button)
            chosen = f"Select {name} as your default teammate for single player missions." in shown()
            tap("cross")
            tap("cross")
            for button in ("circle", "right", "cross"):  # to Deploy, and deploy
                tap(button)
            found = {}
            for _ in range(30):
                psp.run_for(3_000_000)
                ram = bytes(psp.read(0x08800000, 0x1800000))
                found = {s: sum(p in ram for p in ps) for s, ps in own.items()}
                if max(found.values()) == LOOKED:
                    break
            claims.check(chosen and found[letter] == LOOKED and all(n == 0 for s, n in found.items() if s != letter),
                         f"{name} chosen: the mission holds P1A_{letter} and not the others ({found})")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    sys.exit(main(sys.argv[1], pathlib.Path(sys.argv[2])))
