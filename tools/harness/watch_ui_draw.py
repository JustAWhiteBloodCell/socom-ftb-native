#!/usr/bin/env python3
"""Check docs/re/ui-drawing.md and the layout in docs/re/ui-text.md on frames of menus and of a mission.

    watch_ui_draw.py ISO DIRECTORY     DIRECTORY: the disc's files, extracted

Needs the states that watch_ui_menus.py makes, and mission-stand.ppst of watch_gameplay_state.py. Compares numbers only.
"""
import collections
import pathlib
import struct
import sys

from psp import HarnessError, launch
from watch_ui_common import (PLAIN, RECTANGLES, STATES, TEXTURED, TRIANGLES, Claims, frame, interface, libraries,
                             loaded, placements, stick)

SHAPE, TEXT = 1, 5
FRAMES = (("ui-lobby", ()), ("ui-lobby", ("down",) * 3), ("ui-briefing", ()), ("ui-deploy", ()), ("mission-stand", ()))
# Code can move, color and replace: a picture in a text, a dimmer, a bar, the picture of a mission.
SHARES = {"its matrix is the product of those on a way to it in the movie": 0.95, "its color is its own times those on the way": 0.97,
          "with the library's texture of its number": 0.98, "the baseline is the text's size under its place": 0.95,
          "each line is at the left, right or middle, as the flags say": 0.9}


def close(a, b, slack):
    return all(abs(x - y) <= slack for x, y in zip(a, b))


def glyph_run(psp, draw, lib):
    """(font number, [(code, x, y, scale)]) of a draw of text, or None if a rectangle is of no glyph."""
    number = next((i for i, f in enumerate(lib.fonts) if lib.base + lib.textures[f[4][0][2]] + 0x30 == draw.texture), None)
    if number is None:
        return None
    glyphs = {(*a[:2], *b[:2]): (code, a, b) for code, _, _, a, b in lib.fonts[number][4]}
    data, out = psp.read(draw.vertices, 16 * draw.count), []
    for k in range(0, draw.count, 2):
        p, q = struct.unpack_from("<2H3f", data, 16 * k), struct.unpack_from("<2H3f", data, 16 * k + 16)
        if (*p[:2], *q[:2]) not in glyphs:
            return None
        code, a, b = glyphs[(*p[:2], *q[:2])]
        scale = (q[2] - p[2]) / (b[2] - a[2])
        out.append((code, p[2] - a[2] * scale, p[3] - a[3] * scale, scale))
    return number, out


WRAP, SPACE = 100, 32  # wrapped lines have this much less room, and those after a break a space less


def width(row, table):
    return row[-1][1] + table[row[-1][0]] - row[0][1]


def signed(value):
    return value - 0x10000 * (value > 0x7FFF)


def box(text):
    """Left end and room of a text's lines."""
    return signed(text[13]), signed(text[15]) - 40 - signed(text[13])


def placed(row, table, text, align):
    left, room = box(text)
    spare = room - width(row, table)
    want = (left, left + spare, left + spare / 2)[align]
    return abs(row[0][1] - want) <= (0.1 if align == 0 else 10)


def wrapped(rows, table, text):
    room = box(text)[1] - WRAP
    broken = 0
    for row, after in zip(rows, rows[1:]):
        line = list(row)
        ended = line[-1][0] != 32
        while line and line[-1][0] == 32:
            line.pop()
        word = []
        for g in after:
            if g[0] == 32:
                break
            word.append(g)
        # A line that does not end in a space was ended by a line mark.
        if not ended and line and broken + width(line, table) > room:
            return False
        if not ended and word and broken + width(row, table) + width(word, table) <= room:
            return False
        broken = 0 if ended else table[SPACE]
    return True


def in_order(drawn, ranks):
    """Whether places can be given to what is drawn that only go on in a walk of the movie."""
    last = -1
    for key in drawn:
        later = [r for r in ranks.get(key, ()) if r > last]
        if not later:
            return False
        last = min(later)
    return True


def main(disc, directory):
    claims, libs = Claims(), libraries(directory)
    tally, wrong = collections.Counter(), collections.Counter()

    def count(ok, what):
        tally[what] += 1
        wrong[what] += not ok

    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for name, presses in FRAMES:
            psp.load(STATES / f"{name}.ppst")
            stick(psp)
            for button in presses:
                psp.press(button, 4, 300_000)
            psp.run_for(200_000)
            here = loaded(psp, libs)
            if not here:
                raise HarnessError(f"no library is loaded in {name}")
            draws = interface(frame(psp))
            surfaces = {}
            for lib in here:
                surfaces.update({at: (lib, *rest) for at, rest in lib.surfaces_at.items()})
            places, flat = {}, {}
            texts = collections.defaultdict(set)
            for lib in here:
                for i, film in enumerate(lib.movies):
                    for timeline in film.timelines():
                        for _, keys in timeline.layers:
                            for _, what, m, *_ in keys:
                                if film.dictionary[what][0] == SHAPE:
                                    flat.setdefault((id(lib), i, film.dictionary[what][1] + 1), set()).add(film.matrices[m][4:])
                    for kind, index, matrix, tint in placements(film, film.main):
                        if kind == SHAPE:
                            places.setdefault((id(lib), i, index + 1), set()).add((matrix, tint))
                        elif kind == TEXT:
                            texts[id(lib)].add((index, i, matrix, tint))
            order, ranks = collections.defaultdict(list), collections.defaultdict(list)
            for lib in here:
                for i, film in enumerate(lib.movies):
                    for rank, (kind, index, *_) in enumerate(placements(film, film.main)):
                        if kind == SHAPE:
                            ranks[id(lib), i, index + 1].append(rank)
            for d in draws:
                if d.prim == TRIANGLES and d.vertices in surfaces and surfaces[d.vertices][3][5] >> 24:
                    lib, i, k, _ = surfaces[d.vertices]
                    # A picture in a text is drawn with the text, not where the movie has it.
                    if not any(close(m[4:], (d.view[9], d.view[10]), 1.5) for m, _ in places.get((id(lib), i, k), ())):
                        continue
                    if order[id(lib), i][-1:] != [(id(lib), i, k)]:
                        order[id(lib), i].append((id(lib), i, k))
            for drawn in order.values():
                count(in_order(drawn, ranks), "a movie's shapes are drawn as a walk of it meets them, depth by depth, but for pictures in texts")
                if len(set(drawn)) > 3:
                    tally["of them also backwards"] += in_order(drawn[::-1], ranks)
            for d in draws:
                state = d.state
                count(close(d.projection, (1 / 4800, 0, 0, 0, 0, -1 / 2720, 0, 0, 0, 0, 2e-6, 0, -1, 1, 1, 1), 1e-7), "projection: x / 4800 - 1, 1 - y / 2720")
                count((d.view[2], d.view[5], d.view[6], d.view[7], d.view[8], d.view[11]) == (0, 0, 0, 0, 1, -50), "the matrix is flat, z -50")
                count((state[0x21], state[0xDF] & 0xFF) == (1, 0x32), "source alpha, one minus source alpha")
                count((state[0x17], state[0x1D], state[0x1F]) == (0, 0, 0), "no light, no culling, no fog")
                count((state[0xC6], state[0xC9] & 0x1FF) == (0x105, 0x100) or d.form == PLAIN, "linear filter, texture times color with alpha")
                if d.prim == TRIANGLES:
                    count(d.vertices in surfaces, "triangles are a surface of a loaded movie, drawn in place")
                    if d.vertices not in surfaces:
                        continue
                    lib, i, k, surface = surfaces[d.vertices]
                    count((d.form, d.count) == (surface[1], surface[3]), "with its vertex type and count")
                    if surface[4] != 0xFFFFFFFF:
                        count(state[0x1E] and d.texture == lib.base + lib.textures[surface[4]] + 0x30, "with the library's texture of its number")
                    else:
                        count(not state[0x1E], "and none if it has none")
                    view = (d.view[0], d.view[1], d.view[3], d.view[4], d.view[9], d.view[10])
                    rgba = (d.rgb >> 16, d.rgb >> 8 & 255, d.rgb & 255, d.alpha)
                    stored = (surface[5] >> 16 & 255, surface[5] >> 8 & 255, surface[5] & 255, surface[5] >> 24)
                    known = places.get((id(lib), i, k), ())
                    at = [t for m, t in known if close(m[:4], view[:4], 0.02) and close(m[4:], view[4:], 1.5)]
                    tally["of them in place by the last matrix alone"] += any(close(m, view[4:], 1.5) for m in flat.get((id(lib), i, k), ()))
                    count(bool(at), "its matrix is the product of those on a way to it in the movie")
                    if at:
                        count(any(close(rgba, [s * t for s, t in zip(stored, tint)], 2) for tint in at), "its color is its own times those on the way")
                        turned = (surface[5] & 255, surface[5] >> 8 & 255, surface[5] >> 16 & 255, stored[3])
                        if turned != stored:
                            count(not any(close(rgba, [s * t for s, t in zip(turned, tint)], 2) for tint in at), "control: not with red and blue exchanged")
                elif d.prim == RECTANGLES and d.form == TEXTURED and d.count:
                    lib = next((x for x in here for f in x.fonts if x.base + x.textures[f[4][0][2]] + 0x30 == d.texture), None)
                    run = glyph_run(psp, d, lib) if lib else None
                    count(run is not None, "rectangles are glyphs of a font of a loaded library")
                    if run is None:
                        continue
                    number, glyphs = run
                    head, table = lib.fonts[number][1], {g[0]: g[1] for g in lib.fonts[number][4]}
                    size, scalable = head[4] & 0xFFFF, head[5]
                    scale = glyphs[0][3]
                    count(scalable or scale == 1, "fonts with a size are drawn at it")
                    for a, b in zip(glyphs, glyphs[1:]):
                        if a[2] == b[2]:
                            count(abs(b[1] - a[1] - int(table[a[0]] * scale)) < 0.1, "the next glyph is one advance on, cut to whole units")
                    lines = sorted({g[2] for g in glyphs})
                    if not scalable:
                        count(all((y - lines[0]) % size == 0 for y in lines), "lines are the font's size apart")
                        count(d.view[9] % 20 == 0 and d.view[10] % 20 == 0, "text of a font with a size stands on whole pixels")
                    # Which text it is is not known: some text of that font must fit, at its place.
                    origin, fits, offby, aligned, as_left, wraps = (d.view[9], d.view[10]), False, False, [], [], []
                    for index, i, m, _ in texts[id(lib)]:
                        text = lib.movies[i].texts[index]
                        if text[4] != number or not (scalable and abs(text[5] / 1024 - scale) < 0.001 or not scalable):
                            continue
                        snap = (lambda v: v) if scalable else (lambda v: 20 * round(v / 20))
                        at_place = close((snap(m[4]), snap(m[5] + text[5])), origin, 0.5 if scalable else 10.5)
                        fits |= at_place
                        if at_place and not scalable:
                            rows = [[g for g in glyphs if g[2] == y] for y in lines]
                            aligned.append(all(placed(row, table, text, text[17] & 3) for row in rows))
                            if text[17] & 3 and len(rows) == 1:
                                as_left.append(placed(rows[0], table, text, 0))
                            if text[17] & 0x1800 == 0x1800 and len(rows) > 1:
                                wraps.append(wrapped(rows, table, text))
                        offby |= close((snap(m[4]), snap(m[5])), origin, 0.5 if scalable else 10.5)
                    count(fits, "the baseline is the text's size under its place")
                    if aligned and not (as_left and any(aligned) and any(as_left)):
                        count(any(aligned), "each line is at the left, right or middle, as the flags say")
                    if wraps:
                        count(any(wraps), "wrapped lines fit the box less 100, those after a break less a space, and the next word would not have")
                    tally["of them also without the size"] += offby
    claims.check(tally["of them in place by the last matrix alone"] < 0.5 * tally["its matrix is the product of those on a way to it in the movie"],
                 "control: the last matrix alone puts less than half in place")
    claims.check(tally["of them also without the size"] < 0.1 * tally["the baseline is the text's size under its place"], "control: without the size less than a tenth")
    claims.check(tally["of them also backwards"] == 0, "control: none of a movie of four shapes or more backwards")
    for what, n in tally.items():
        if what.startswith("of them"):
            print(f"  reported: {what}: {n}")
            continue
        share = SHARES.get(what, 1)
        claims.check(n - wrong[what] >= share * n, f"{what}: {n - wrong[what]} of {n}" + (f" (asked: {share:.0%})" if share < 1 else ""))
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_ui_draw.py ISO DIRECTORY")
    sys.exit(main(pathlib.Path(sys.argv[1]), sys.argv[2]))
