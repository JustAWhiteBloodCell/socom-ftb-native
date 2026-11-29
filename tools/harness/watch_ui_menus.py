#!/usr/bin/env python3
"""Make the menu states the interface findings start from, and check docs/re/ui-menus.md and the rest of ui-text.md.

    watch_ui_menus.py ISO make [FOLDER]    boot, walk the menus with no saved game, save .harness/states/ui-*.ppst
                                           FOLDER, if given, gets a screenshot of each
    watch_ui_menus.py ISO check DIRECTORY  DIRECTORY: the disc's files, extracted

A boot is not repeatable (O7), so the waits of `make` are generous and `check` finds everything by its content. An existing
saved game is put aside while the menus are walked, and put back. Compares numbers only.
"""
import pathlib
import shutil
import struct
import sys
import zlib

from psp import HarnessError, WORK, launch
from watch_ui_common import (RECTANGLES, STATES, USER_RAM, Claims, frame, interface, libraries, loaded, memory, movie,
                             movies_drawn)
from watch_ui_draw import glyph_run

SAVED = WORK / "memstick" / "PSP" / "SAVEDATA" / "UCUS98645"
# A number is seconds to wait, a name a button, ":name" saves a state.
STEPS = (16, "cross", "right", "cross", 8, "cross", "cross", "cross", "cross", "triangle", 5, ":ui-saved", "cross", 3, ":ui-lobby",
         "cross", 8, "cross", 8, "cross", 6, ":ui-campaign", "cross", 3, "cross", "cross", 4, "cross", 6, ":ui-briefing",
         "right", "right", ":ui-team", "right", ":ui-deploy")
BUTTONS = ("ltrigger", "rtrigger", "triangle", "circle", "cross", "square", "select", "start", "up", "right", "down", "left")
SCREENS = {  # state, presses: the movies drawn, in order
    ("ui-lobby",): ("lobby_Main", "mainMenu"),
    ("ui-lobby", "down", "down", "down", "cross"): ("lobby_Extras", "ExtrasMenu"),
    ("ui-briefing",): ("lobby_Mission", "MissionBriefing"),
    ("ui-briefing", "right"): ("lobby_Mission", "IntelDatabase"),
    ("ui-team",): ("lobby_Mission", "TeamSummary"),
    ("ui-deploy",): ("lobby_Mission", "Deploy"),
}
DOWN, NUMBER, STRING = 0x400, 7, 9


def make(disc, shots=None):
    aside = SAVED.with_suffix(".aside")
    if aside.exists():
        raise SystemExit(f"{aside} is left from an earlier run, put it back first")
    if SAVED.exists():
        SAVED.rename(aside)
    try:
        STATES.mkdir(parents=True, exist_ok=True)
        with launch(disc, stopped=True) as psp:
            for step in STEPS:
                if isinstance(step, int):
                    psp.run_for(step * 1_000_000, timeout=600)
                elif step.startswith(":"):
                    psp.save(STATES / f"{step[1:]}.ppst")
                    print("saved", step[1:])
                    if shots:
                        psp.screenshot(shots / f"{step[1:]}.png")
                else:
                    psp.press(step, 6, 1_500_000)
    finally:
        if aside.exists():
            shutil.rmtree(SAVED, ignore_errors=True)
            aside.rename(SAVED)
    return 0


class Menu:
    """The main menu in memory: the film, its list of button code, and its variable for the choice."""

    def __init__(self, psp, libs):
        psp.load(STATES / "ui-lobby.ppst")
        psp.run_for(100_000)
        self.lib = next(lib for lib in loaded(psp, libs) if any(m.hash == movie("mainMenu") for m in lib.movies))
        self.film = next(m for m in self.lib.movies if m.hash == movie("mainMenu"))
        ram = memory(psp)
        # The list is where the disc has it, with addresses in place of word 4.
        first = [c for c, _ in self.film.buttons[0][1]]
        sizes = [len(code) for _, code in self.film.buttons[0][1]]
        self.handlers = None
        start = self.lib.base + self.film.at
        for at in range(start, start + self.film.mesh_at - self.film.at - 16 * len(first), 4):
            row = [struct.unpack_from("<4I", ram, at - USER_RAM + 16 * k) for k in range(len(first))]
            if [r[0] for r in row] == sizes and [r[2] for r in row] == first:
                self.handlers = at
        if self.handlers is None:
            raise HarnessError("the main menu's handlers were not found")
        self.down = first.index(DOWN)
        self.choice = self.variable(ram, b"activeButton")

    @staticmethod
    def variable(ram, name):
        """A variable: the address of its name, then a type and a value. Told by a whole number from 1 to 9 as its value."""
        at, found = ram.find(name + b"\0"), []
        while at >= 0:
            ref = ram.find(struct.pack("<I", USER_RAM + at))
            while ref >= 0:
                kind, value = struct.unpack_from("<2I", ram, ref + 4)
                if kind == NUMBER and 1 <= value <= 9 and ref % 4 == 0:
                    found.append(USER_RAM + ref)
                ref = ram.find(struct.pack("<I", USER_RAM + at), ref + 1)
            at = ram.find(name + b"\0", at + 1)
        if len(set(found)) != 1:
            raise HarnessError(f"{len(found)} variables look like {name}")
        return found[0]

    def value(self, psp):
        return struct.unpack("<2I", psp.read(self.choice + 4, 8))


def check(disc, directory):
    claims, libs = Claims(), libraries(directory)
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for (state, *presses), names in SCREENS.items():
            psp.load(STATES / f"{state}.ppst")
            psp.run_for(200_000)
            for button in presses:
                psp.press(button, 6, 1_500_000)
            drawn = movies_drawn(frame(psp), loaded(psp, libs))
            claims.check(drawn == [movie(n) for n in names], f"{state} after {len(presses)} presses draws {' and '.join(names)}")

        menu = Menu(psp, libs)
        before = menu.value(psp)
        psp.press("down", 4, 300_000)
        claims.check(before == (NUMBER, 1) and menu.value(psp) == (NUMBER, 2), "down moves the main menu's choice from 1 to 2")
        values = []
        for downs in (0, 1, 3):
            psp.load(STATES / "ui-lobby.ppst")
            for _ in range(downs):
                psp.press("down", 4, 400_000)
            psp.press("cross", 4, 300_000)
            ram = memory(psp)
            at = ram.find(struct.pack("<I", zlib.crc32(b"mainMenuChoice")))
            values.append(struct.unpack_from("<I", ram, at + 4)[0] & 0xFFFFFF if at >= 0 else None)
        claims.check(values == [1, 2, 4], f"the movie's valve_ variable is the mission scripts' variable of that name: {values}")

        bits, idle = {}, []
        for bit in range(16):
            psp.load(STATES / "ui-lobby.ppst")
            for k in range(len(menu.film.buttons[0][1])):
                psp.write(menu.handlers + 16 * k + 8, struct.pack("<I", 1 << bit if k == menu.down else 0))
            psp.save(STATES / "ui-tmp.ppst")
            psp.run_for(250_000)
            if menu.value(psp) != before:
                idle.append(1 << bit)
                continue
            for button in BUTTONS:
                psp.load(STATES / "ui-tmp.ppst")
                psp.press(button, 4, 250_000)
                if menu.value(psp) != before:
                    bits.setdefault(1 << bit, []).append(button)
        for k, button in enumerate(BUTTONS):
            claims.check(bits.get(1 << k) == [button], f"condition {1 << k:X} is {button}")
        claims.check(bits.get(0x4000) == ["ltrigger"] and bits.get(0x8000) == ["rtrigger"], "conditions 4000 and 8000 go with the two shoulder buttons")
        claims.check(0x1000 not in bits and 0x1000 not in idle, "condition 1000 is no button")
        claims.check(idle == [0x2000], "condition 2000 happens without a button")

        # One frame of a movie is one frame of the game, whatever its rate.
        psp.load(STATES / "ui-deploy.ppst")
        psp.run_for(200_000)
        lib = next(x for x in loaded(psp, libs) if len(x.movies) > 50)
        film = next(m for m in lib.movies if m.hash == movie("Deploy"))
        cycles = set()
        for timeline in film.clips:
            for _, keys in timeline.layers:
                if len(keys) > 60:
                    row, last = [], None
                    frames = {k[0]: film.colors[k[3]][3] for k in keys}
                    for f in range(timeline.frames):
                        last = frames.get(f, last)
                        row.append(last * 255 >> 8)
                    cycles.add(tuple(row))
        series = {}
        for n in range(60):
            seen = {}
            for d in interface(frame(psp)):
                if d.prim != RECTANGLES and d.vertices in lib.surfaces_at:
                    key = d.vertices, seen.setdefault(d.vertices, 0)
                    seen[d.vertices] += 1
                    series.setdefault(key, {})[n] = d.alpha
        moving = [s for s in series.values() if len(set(s.values())) > 20]

        def follows(s, step):
            return any(all(c[(a + step * n) % len(c)] == v for n, v in s.items()) for c in cycles for a in range(len(c)))

        claims.check(moving and all(follows(s, 1) for s in moving), f"{len(moving)} fading shapes go one key a game frame (the movie's rate is {film.rate / 256:g})")
        claims.check(not any(follows(s, 2) for s in moving), "control: not two")

        # What a text shows. The main menu's first text is changed in the table before the menu takes it.
        first = film_text(psp, libs, b"loc_menuBtn1")
        for what, text, glyphs, shapes in (
                ("plain letters", b"ABC", 3, 0), ("a dollar sign is left out", b"A$B", 2, 0), ("so are control characters", b"A\x01B\x02C\x1f\nD\tE", 5, 0),
                ("and characters the font lacks", "AαB".encode(), 2, 0), ("UTF-8 is one glyph a character", "Aé™".encode(), 3, 0),
                ("a name in braces is a picture", b"A{X}B", 2, 1), ("an unknown name in braces is left out", b"A{zz}B", 2, 0), ("a mark and a letter are plain here", b"A#RB", 4, 0)):
            got = shown(psp, libs, first, text)
            claims.check(got == (glyphs, shapes), f"{what}: {got[0]} glyphs and {got[1]} pictures")
        helped = film_text(psp, libs, b"loc_helpText1")
        for what, text, rows in (("#N ends a line in a text that wraps", b"AB#NCD", 2), ("#n does not", b"AB#nCD", 1), ("CR LF does not", b"AB\r\nCD", 1)):
            got = len(lines(psp, libs, helped, text))
            claims.check(got == rows, f"{what}: {got} lines")
        # A wide word, and then one as long as it takes: where the text goes on in a second line.
        kept = [n for n in range(4) if len(lines(psp, libs, helped, b"A" * 10 + b" " + b"A" * 10 + b"'" * n)) == 1]
        claims.check(kept == [0, 1, 2], "a first line of 2,140 units is kept and one of 2,180 broken, with room for 2,250")
        kept = [n for n in range(6) if len(lines(psp, libs, helped, b"A" * 15 + b" " + b"A" * 10 + b" " + b"A" * 9 + b"'" * n)) == 2]
        claims.check(kept == [0, 1, 2, 3], f"after a break one of 2,080 is kept and one of 2,120 broken: {kept}")
    return claims.done()


def film_text(psp, libs, variable):
    """Address in the table of texts of the one that a variable of the main menu has."""
    psp.load(STATES / "ui-lobby.ppst")
    lib = next(x for x in loaded(psp, libs) if len(x.movies) > 50)
    ram = memory(psp)
    at = ram.find(variable + b"\0")
    while at >= 0:
        ref = ram.find(struct.pack("<I", USER_RAM + at))
        while ref >= 0:
            kind, value = struct.unpack_from("<2I", ram, ref + 4)
            if kind & 0xFF == STRING and USER_RAM <= value < USER_RAM + len(ram) and not lib.base <= value < lib.base + len(lib.entry):
                return value
            ref = ram.find(struct.pack("<I", USER_RAM + at), ref + 1)
        at = ram.find(variable + b"\0", at + 1)
    raise HarnessError(f"the text of {variable} was not found")


def fresh(psp, at, text):
    """The main menu's draws when the table holds this text at an address from the start."""
    psp.load(STATES / "ui-saved.ppst")
    psp.write(at, text + b"\0")
    psp.press("cross", 6, 1_500_000)
    psp.run_for(3_000_000)
    return interface(frame(psp))


def lines(psp, libs, at, text):
    """Baselines of the main menu's help text when the table holds this one."""
    draws = fresh(psp, at, text)
    run, = [d for d in draws if d.prim == RECTANGLES and d.count and (d.view[9], d.view[10]) == (200, 3040)]
    lib = next(x for x in loaded(psp, libs) if len(x.movies) > 50)
    return {y for _, _, y, _ in glyph_run(psp, run, lib)[1]}


def shown(psp, libs, at, text):
    """(glyphs, pictures) of the main menu's first text when the table holds this one."""
    draws = fresh(psp, at, text)
    lib = next(x for x in loaded(psp, libs) if len(x.movies) > 50)
    film = next(i for i, m in enumerate(lib.movies) if m.hash == movie("mainMenu"))
    runs = [k for k, d in enumerate(draws) if d.prim == RECTANGLES and d.count and abs(d.view[9] - 200) < 1 and abs(d.view[10] - 1080) < 1]
    if len(runs) != 1:
        raise HarnessError("the main menu's first text is not drawn where it was")
    k = runs[0]
    pictures = 0
    for d in draws[k + 1:]:
        if d.prim == RECTANGLES and d.count:
            break
        if d.vertices in lib.surfaces_at and lib.surfaces_at[d.vertices][0] == film and 600 < d.view[10] < 1300 and d.view[9] > 250 and d.alpha:
            pictures += 1
    return draws[k].count // 2, pictures


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4) or sys.argv[2] not in ("make", "check") or (sys.argv[2] == "check" and len(sys.argv) != 4):
        sys.exit("usage: watch_ui_menus.py ISO make [FOLDER] | check DIRECTORY")
    iso = pathlib.Path(sys.argv[1])
    if sys.argv[2] == "make":
        sys.exit(make(iso, pathlib.Path(sys.argv[3]) if len(sys.argv) == 4 else None))
    sys.exit(check(iso, sys.argv[3]))
