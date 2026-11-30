#!/usr/bin/env python3
"""Compare the engine's drawing of menus with PPSSPP's. Takes an FTB2 ISO, its extracted files and the socom_ui_shot program.

    compare_ui.py ISO DIRECTORY SOCOM_UI_SHOT [FOLDER]    FOLDER, if given, gets both pictures of each screen

Needs the states that watch_ui_menus.py makes. The engine has no player of movies yet, so what a movie's code decides is taken
from PPSSPP: which frame a timeline is at, an alpha that code sets, and the values of variables. Everything else, from the movies
to the texts and their layout, is the engine's. Compared are all draws, in order, and the pictures.
"""
import collections
import math
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import zlib

import numpy as np

from psp import ROOT, USER_RAM, launch
from watch_ui_common import (BUTTON, CLIP, RECTANGLES, STATES, TEXTURED, TRIANGLES, Claims, entries, frame, interface, libraries, loaded,
                             memory, movie, multiply)
from watch_ui_draw import glyph_run

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_ui_text import Texts  # noqa: E402

SCREENS = {"ui-lobby": ("lobby_Main", "mainMenu"), "ui-briefing": ("lobby_Mission", "MissionBriefing"), "ui-team": ("lobby_Mission", "TeamSummary"),
           "ui-deploy": ("lobby_Mission", "Deploy")}
LIBRARY = "PSP_GAME/USRDIR/RUN/UI_FLASH/FLASH_SP.ZDB"
SHAPE, TEXT, STRING = 1, 5, 9
PLACE, COLOR_STEP = 1.5, 1


class Finder:
    """The frames of a movie's timelines at which it would draw what was drawn."""

    def __init__(self, film, meshes, draws, runs, texts):
        self.runs, self.table = runs, texts
        self.film, self.meshes, self.paths, self.texts = film, meshes, {}, []
        self.seen = collections.defaultdict(list)
        for k, view, rgba in draws:
            self.seen[k].append((view, rgba))
        self.memo = {}

    def leaf(self, mesh, matrix, tint):
        """What speaks for this shape being shown there, and the alphas that were drawn instead of its own."""
        score, instead = 0, set()
        for surface in self.meshes[mesh][1]:
            stored = (surface[5] >> 16 & 255, surface[5] >> 8 & 255, surface[5] & 255, surface[5] >> 24)
            want = [s * (int(256 * t) * 255 >> 8) // 255 for s, t in zip(stored, tint)]
            if not want[3]:
                continue
            here = [rgba for view, rgba in self.seen[mesh] if all(abs(a - b) < 0.02 for a, b in zip(view[:4], matrix[:4]))
                    and all(abs(a - b) < PLACE for a, b in zip(view[4:], matrix[4:]))]
            if not here:
                score -= 1
            elif any(all(abs(a - b) <= 2 for a, b in zip(rgba, want)) for rgba in here):
                score += 2
            else:
                instead |= {rgba[3] / want[3] for rgba in here if all(abs(a - b) <= 2 for a, b in zip(rgba[:3], want))}
        return score, instead

    def text(self, field, matrix):
        """The same for a text: at its baseline, and with the content if it has one from the start."""
        drawn = [t for (x, y), t in self.runs.items() if abs(x - matrix[4]) <= 10.5 and abs(y - matrix[5] - field[5]) <= 10.5]
        if field[2] == 0 and field[3]:
            found = self.table.get(self.film.hashes[field[3] - 1])
            return 1 if found and visible(found.decode("utf-8", "replace")) in map(visible, drawn) else -1
        return 0.5 if drawn else 0

    def best(self, timeline, matrix, tint, path):
        """(score, frame, alphas instead, {path: (frame, alpha)}) of the best frame."""
        found = None
        for at in range(timeline.frames):
            score, instead, below = 0, set(), {}
            for depth, keys in timeline.layers:
                key = next((k for k in reversed(keys) if k[0] <= at), None)
                if not key:
                    continue
                kind, index = self.film.dictionary[key[1]]
                a, b, c, d, x, y = self.film.matrices[key[2]]
                own = multiply(matrix, (a / 65536, b / 65536, c / 65536, d / 65536, x, y))
                color = tuple(p * q / 256 for p, q in zip(tint, self.film.colors[key[3]]))
                here = f"{path}/{depth}" if path else str(depth)
                if kind == SHAPE:
                    s, other = self.leaf(index + 1, own, color)
                    score += s
                    instead |= other
                elif kind == TEXT:
                    score += self.text(self.film.texts[index], own)
                elif kind in (CLIP, BUTTON):
                    inner = self.film.clips[index] if kind == CLIP else self.film.buttons[index][0]
                    name = id(inner), own, color
                    if name not in self.memo:
                        self.memo[name] = self.best(inner, own, color, "")
                    s, f, other, deeper = self.memo[name]
                    score += s
                    # Only a clip that stands still is taken to be made paler by code; one that fades is at another frame.
                    alpha = math.ceil(min(other) * 256) if len(other) == 1 and inner.frames == 1 else 256
                    below[here] = f, alpha
                    below |= {f"{here}/{p}": v for p, v in deeper.items()}
            if found is None or score > found[0]:
                found = score, at, instead, below
        return found or (0, 0, set(), {})


def png(path):
    """RGB rows of a PNG of 8-bit colors."""
    data, at, pixels, info = pathlib.Path(path).read_bytes(), 8, b"", None
    while at < len(data):
        size, kind = struct.unpack_from(">I4s", data, at)
        body = data[at + 8:at + 8 + size]
        at += size + 12
        if kind == b"IHDR":
            info = struct.unpack(">2I5B", body)
        elif kind == b"IDAT":
            pixels += body
    width, height, depth, color = info[:4]
    channels = {2: 3, 6: 4}[color]
    raw, stride, out = zlib.decompress(pixels), width * channels, []
    last = bytearray(stride)
    for y in range(height):
        how, row = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a, b, c = row[i - channels] if i >= channels else 0, last[i], last[i - channels] if i >= channels else 0
            if how == 1:
                row[i] = row[i] + a & 255
            elif how == 2:
                row[i] = row[i] + b & 255
            elif how == 3:
                row[i] = row[i] + (a + b) // 2 & 255
            elif how == 4:
                p = a + b - c
                row[i] = row[i] + min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2] & 255
        out.append(np.frombuffer(bytes(row), np.uint8).reshape(width, channels)[:, :3])
        last = row
    return np.array(out, np.int32)


def ppm(path):
    _, size, _, pixels = pathlib.Path(path).read_bytes().split(b"\n", 3)
    width, height = map(int, size.split())
    return np.frombuffer(pixels, np.uint8).reshape(height, width, 3).astype(np.int32)


def strings_of(ram, names):
    """Values that variables of these names have, wherever in memory."""
    out = collections.defaultdict(list)
    for name in names:
        at = ram.find(name.encode() + b"\0")
        while at >= 0:
            ref = ram.find(struct.pack("<I", USER_RAM + at))
            while ref >= 0:
                kind, value = struct.unpack_from("<2I", ram, ref + 4)
                if ref % 4 == 0 and kind & 0xFF == STRING and USER_RAM <= value < USER_RAM + len(ram):
                    out[name].append(ram[value - USER_RAM:ram.index(b"\0", value - USER_RAM)].decode("utf-8", "replace"))
                ref = ram.find(struct.pack("<I", USER_RAM + at), ref + 1)
            at = ram.find(name.encode() + b"\0", at + 1)
    return out


def written(glyphs, size):
    """A run of glyphs as a text, with line marks where a line does not end in a space."""
    out, line = "", 0
    for code, _, y, _ in glyphs:
        if size and y > line:
            out += "#N" * (round((y - line) / size) - out.endswith(" "))
            line = y
        out += chr(code)
    return out


def visible(text):
    return re.sub(r"\{[^}]*\}|#N", "", text)


def compare(psp, claims, libs, texts, name, shown, program, disc, work, folder):
    psp.load(STATES / f"{name}.ppst")
    psp.run_for(200_000)
    lib = next(x for x in loaded(psp, libs) if len(x.movies) > 50)
    draws = interface(frame(psp))
    shot = work / "theirs.png"
    ram = memory(psp)
    psp.screenshot(shot)
    theirs, still, taken = [], [], collections.Counter()
    numbers = [next(i for i, m in enumerate(lib.movies) if m.hash == movie(n)) for n in shown]
    runs, owner = collections.defaultdict(dict), None
    by_movie = collections.defaultdict(list)
    for d in draws:
        view = (d.view[0], d.view[1], d.view[3], d.view[4], d.view[9], d.view[10])
        rgba = (d.rgb >> 16, d.rgb >> 8 & 255, d.rgb & 255, d.alpha)
        if d.prim == TRIANGLES and d.vertices in lib.surfaces_at:
            i, k, surface = lib.surfaces_at[d.vertices]
            owner = i
            by_movie[i].append((k, view, rgba))
            stride = 16 if d.form == TEXTURED else 12
            data = psp.read(d.vertices, stride * d.count)
            points = [struct.unpack_from("<2f", data, stride * j + stride - 12) for j in range(d.count)]
            texture = next((t for t, at in enumerate(lib.textures) if lib.base + at + 0x30 == d.texture), -2) if surface[4] != 0xFFFFFFFF else -1
        elif d.prim == RECTANGLES and d.form == TEXTURED and d.count:
            run = glyph_run(psp, d, lib)
            runs[owner][view[4:]] = written(run[1], lib.fonts[run[0]][1][4] & 0xFFFF)
            data = psp.read(d.vertices, 16 * d.count)
            texture = lib.fonts[run[0]][4][0][2]
            points = []
            for j in range(0, d.count, 2):
                (a, b), (p, q) = (struct.unpack_from("<2f", data, 16 * (j + e) + 4) for e in (0, 1))
                points += [(a, b), (p, b), (p, q), (a, b), (p, q), (a, q)]
        else:
            continue
        theirs.append((texture, rgba, [(view[0] * x + view[2] * y + view[4], view[1] * x + view[3] * y + view[5]) for x, y in points]))
    for n, i in zip(shown, numbers):
        film = lib.movies[i]
        score, at, _, paths = Finder(film, lib.meshes[i], by_movie[i], runs[i], texts).best(film.main, (1, 0, 0, 1, 0, 0), (1, 1, 1, 1), "")
        still.append(f"movie {n} {at}")
        still += [f"clip {p} {f} {a}" for p, (f, a) in paths.items() if (f, a) != (0, 256)]
        names = {film.strings[t[0]:].split(b"\0")[0].decode() for t in film.texts if t[0] != 0xFFFF}
        known = strings_of(ram, names)
        # The text at a place tells which of a name's values it has, and the value itself where memory has none.
        for variable, places in texts_at(film, at, paths).items():
            drawn = [text for at_, text in runs[i].items() for x, y in places if abs(at_[0] - x) <= 10.5 and abs(at_[1] - y) <= 10.5]
            fit = [v for v in known[variable] if any(visible(v).replace("$", "") == visible(d) for d in drawn)]
            if fit:
                still.append(f"value {variable} {fit[0]}")
                taken["from variables"] += 1
            elif drawn:
                still.append(f"value {variable} {drawn[0]}")
                taken["from what was drawn"] += 1
    (work / "still").write_text("\n".join(still) + "\n")
    picture = work / "ours.ppm"
    cache = ROOT / ".harness" / "cache-ui"
    cache.mkdir(parents=True, exist_ok=True)
    text = subprocess.run(["flatpak", "run", f"--filesystem={ROOT}", f"--filesystem={disc}:ro", f"--env=XDG_CACHE_HOME={cache}", f"--command={program}",
                           "org.freedesktop.Sdk", str(disc), LIBRARY, str(work / "still"), str(picture)], check=True, capture_output=True, text=True).stdout
    ours = []
    for line in text.splitlines():
        words = line.split()
        values = [float(w) for w in words[5:]]
        ours.append((int(words[0]), tuple(map(int, words[1:5])), list(zip(values[::2], values[1::2]))))
    print(f"{name}: {len(ours)} draws, of PPSSPP {len(theirs)}; values of texts: {dict(taken)}", flush=True)
    places = sum(len(a[2]) == len(b[2]) and all(abs(p - q) <= PLACE for s, t in zip(a[2], b[2]) for p, q in zip(s, t)) for a, b in zip(ours, theirs))
    textures = sum(a[0] == b[0] for a, b in zip(ours, theirs))
    colors = sum(all(abs(p - q) <= COLOR_STEP for p, q in zip(a[1], b[1])) for a, b in zip(ours, theirs))
    claims.check(len(ours) == len(theirs), f"{name}: as many draws")
    claims.check(places == len(theirs), f"{name}: in order, {places} of {len(theirs)} have the same vertices, within {PLACE} of 1/20 pixel")
    claims.check(textures >= len(theirs) - 1, f"{name}: {textures} of {len(theirs)} have the same texture (a picture of the mission may be another)")
    claims.check(colors == len(theirs), f"{name}: {colors} of {len(theirs)} have the same color, within {COLOR_STEP}")
    a, b = png(shot), ppm(picture)
    if folder:
        (folder / f"{name}-theirs.png").write_bytes(shot.read_bytes())
        (folder / f"{name}-ours.ppm").write_bytes(picture.read_bytes())
        (folder / f"{name}.still").write_bytes((work / "still").read_bytes())
        (folder / f"{name}.txt").write_text("".join(f"ours: {o}\n" for o in ours) + "".join(f"theirs: {t}\n" for t in theirs))
    return blocks(a), blocks(b)


def blocks(picture):
    """Means over 4 by 4 pixels: the game dithers into 16-bit colors, which the engine does not."""
    height, width, _ = picture.shape
    return picture.reshape(height // 4, 4, width // 4, 4, 3).mean(axis=(1, 3))


def texts_at(film, at, paths):
    """Where the texts that show a variable stand in this still: {variable: baselines}."""
    out = collections.defaultdict(list)

    def walk(timeline, frame_, matrix, path):
        for depth, keys in timeline.layers:
            key = next((k for k in reversed(keys) if k[0] <= frame_), None)
            if not key:
                continue
            kind, index = film.dictionary[key[1]]
            a, b, c, d, x, y = film.matrices[key[2]]
            own = multiply(matrix, (a / 65536, b / 65536, c / 65536, d / 65536, x, y))
            here = f"{path}/{depth}" if path else str(depth)
            if kind == TEXT and film.texts[index][0] != 0xFFFF:
                name = film.strings[film.texts[index][0]:].split(b"\0")[0].decode()
                out[name].append((own[4], own[5] + film.texts[index][5]))
            elif kind in (CLIP, BUTTON):
                walk(film.clips[index] if kind == CLIP else film.buttons[index][0], paths.get(here, (0, 256))[0], own, here)

    walk(film.main, at, (1, 0, 0, 1, 0, 0), "")
    return out


def main(disc, directory, program, folder=None):
    claims, libs = Claims(), libraries(directory)
    data = next(p for p in sorted(pathlib.Path(directory).rglob("*")) if p.name.upper() == "STATES.ZDB").read_bytes()
    texts = Texts(next(e for _, e in entries(data, b"LOCZ")))
    (ROOT / ".harness").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / ".harness") as work, launch(disc, stopped=True, graphics="software") as psp:
        psp.run_for(1_000_000)
        pictures = {}
        for name, shown in SCREENS.items():
            pictures[name] = compare(psp, claims, libs, texts, name, shown, program, disc, pathlib.Path(work), folder)
    for name, (_, ours) in pictures.items():
        alike = {other: np.corrcoef(theirs.ravel(), ours.ravel())[0, 1] for other, (theirs, _) in pictures.items()}
        claims.check(max(alike, key=alike.get) == name, f"{name}: the picture is most like PPSSPP's of this screen, by {alike[name]:.3f}; the next by {sorted(alike.values())[-2]:.3f}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: compare_ui.py ISO DIRECTORY SOCOM_UI_SHOT [FOLDER]")
    sys.exit(main(pathlib.Path(sys.argv[1]).resolve(), sys.argv[2], pathlib.Path(sys.argv[3]).resolve(),
                  pathlib.Path(sys.argv[4]) if len(sys.argv) == 5 else None))
