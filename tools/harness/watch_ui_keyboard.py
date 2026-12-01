#!/usr/bin/env python3
"""Check the menus' keyboard (docs/re/ui-menus.md). Takes an FTB2 ISO and its extracted files. Needs the states of watch_ui_menus.py.

What is on the keys is read from the draws, by where it is, as the movie's texts.
"""
import pathlib
import sys
import tempfile

from compare_ui_play import libraries, record
from psp import launch
from watch_ui_common import STATES, Claims

sys.dont_write_bytecode = True

BUTTONS = ("down", "up", "left", "right", "cross", "circle", "triangle", "square", "ltrigger", "rtrigger")
INPUT, ROW, Q, ONE, SEMICOLON = (200, 1560), (2560, 1460), (980, 2780), (560, 2360), (4760, 3200)


class Keyboard:
    def __init__(self, psp, libs, path):
        self.psp, self.libs, self.path = psp, libs, path
        psp.load(STATES / "ui-lobby.ppst")
        psp.client.call("input.buttons.send", buttons=dict.fromkeys(BUTTONS, False))
        psp.run_for(1_500_000)
        self.tap("up")
        self.tap("cross", wait=2_500_000)
        self.tap("right", "right", wait=1_200_000)
        self.tap("cross", wait=1_500_000)
        self.tap("cross", wait=2_500_000)
        psp.save(path)

    def again(self):
        self.psp.load(self.path)
        self.psp.client.call("input.buttons.send", buttons=dict.fromkeys(BUTTONS, False))
        self.psp.run_for(800_000)

    def tap(self, *buttons, wait=350_000):
        for button in buttons:
            for down, us in ((True, 90_000), (False, wait)):
                self.psp.client.call("input.buttons.send", buttons={button: down})
                self.psp.run_for(us)

    def texts(self):
        _, frames = record(self.psp, {}, 1, self.libs)
        return {(round(at[0]), round(at[1])): t for of in frames[0][1].values() for at, t in of.items()}

    def on(self, *places):
        texts = self.texts()
        return tuple(texts.get(p) for p in places)


def main(disc, directory):
    claims, libs = Claims(), libraries(directory)
    with launch(disc, stopped=True, graphics="null") as psp, tempfile.TemporaryDirectory(dir=STATES) as folder:
        psp.run_for(1_000_000)
        k = Keyboard(psp, libs, pathlib.Path(folder) / "keyboard.ppst")
        claims.check(k.on(INPUT, Q, ONE, SEMICOLON) == (k.on(ROW)[0], "q", "1", ";"), "it begins with the name of the profile")
        old = k.on(ROW)[0]
        k.tap("square", "square", "square", "square")
        claims.check(k.on(INPUT) == (None,), "square takes letters away")
        k.tap("triangle", wait=1_500_000)
        claims.check(k.on(Q, ROW) == (None, old), "enter without a text leaves the name as it was")
        k.again()
        k.tap("square", "square", "square", "down", "right", "right", "cross", "ltrigger")
        claims.check(k.on(INPUT, Q, ONE, SEMICOLON) == ("w", "Q", "!", ";"), "shift turns letters and digits, not all signs")
        k.tap("cross", "cross")
        claims.check(k.on(INPUT, Q) == ("wWw", "q"), "for one key")
        k.tap("rtrigger", "cross", "cross")
        claims.check(k.on(INPUT, Q) == ("wWwWW", "Q"), "caps for all")
        k.tap("ltrigger")
        claims.check(k.on(Q) == ("q",), "both together for none")
        k.tap("cross")
        for _ in range(16):
            k.tap("cross", wait=150_000)
        claims.check(k.on(INPUT) == ("wWwWWw" + 9 * "W",), "no more than 15")
        k.tap("triangle", wait=1_500_000)
        claims.check(k.on(Q, ROW) == (None, "wWwWWw" + 9 * "W"), "enter writes it")
        k.again()
        k.tap("cross")
        k.tap("circle", wait=1_500_000)
        claims.check(k.on(Q, ROW) == (None, old), "circle does not")
        k.again()
        k.tap("up")
        k.tap("cross", wait=700_000)
        claims.check(k.on(Q, ONE, SEMICOLON) == ("ä", "1", "õ"), "the key below on the left changes the letters")
        k.tap("ltrigger", wait=700_000)
        claims.check(k.on(Q, ONE, SEMICOLON) == ("Ä", "1", "Õ"), "with shift too")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_ui_keyboard.py ISO DIRECTORY")
    sys.exit(main(pathlib.Path(sys.argv[1]), sys.argv[2]))
