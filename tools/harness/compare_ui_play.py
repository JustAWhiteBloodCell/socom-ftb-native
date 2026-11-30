#!/usr/bin/env python3
"""Compare the engine's playing of menus with PPSSPP's, frame by frame. Takes an FTB2 ISO, its extracted files and the
socom_ui_play program.

    compare_ui_play.py ISO DIRECTORY SOCOM_UI_PLAY SCENARIO|all

Needs the states that watch_ui_menus.py makes. A movie that opens in PPSSPP is watched from its first frame, with buttons pressed on
the way; the engine plays it from the start with the same presses. What the program gives to movies is taken from PPSSPP: variables of mission
scripts from memory, and what texts show from what is drawn. Where the two line up, and how late a press is seen, is found once for all
the frames of a movie. Control: the same with every press a frame later must not fit.
"""
import collections
import functools
import itertools
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

from compare_ui import written
from psp import ROOT, HarnessError, launch
from watch_ui_common import (RECTANGLES, STATES, TEXTURED, TRIANGLES, Claims, frame, interface, libraries, loaded, movie,
                             placements)
from watch_ui_draw import glyph_run

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_ui_movies import PUSH, instructions  # noqa: E402

LIBRARY = "PSP_GAME/USRDIR/RUN/UI_FLASH/FLASH_SP.ZDB"
BITS = {"down": 0x400, "up": 0x100, "left": 0x800, "right": 0x200, "cross": 0x10, "circle": 0x8}
# state, what to do before it is watched (buttons and seconds), what is pressed at which frame, frames, movies in their order
SCENARIOS = {
    "main": ("ui-saved", (), {2: "cross", 60: "down", 80: "down", 100: "up", 120: "up", 140: "up", 160: "up"}, 190, ("lobby_Main", "mainMenu")),
    "extras": ("ui-lobby", (), {2: "down", 20: "down", 40: "down", 60: "cross", 150: "cross", 180: "down", 200: "down", 220: "up", 240: "circle", 270: "right",
                                300: "left"}, 330, ("lobby_Extras", "ExtrasMenu")),
    "intel": ("ui-briefing", (), {2: "right"}, 60, ("IntelDatabase",)),
    "mission": ("ui-campaign", ("cross", 3, "cross", "cross", 4), {2: "cross", 300: "cross", 330: "down", 350: "circle", 380: "right"}, 400,
                ("lobby_Mission", "MissionBriefing")),
}
PREFIXES = ("valve", "uivar", "game", "system", "popup", "MissionInfo", "OpsMap", "armory", "PauseMenu", "IngameHelp", "network", "campaign", "skb",
            "customchar", "teamsummary", "ListMission", "crosstalk", "sound", "zanim", "SVO")
HOLD, TEXT = 4, 5
TAGS = (0x09, 0x0A, 0x0B, 0x19, 0x1A, 0x1B, 0x29, 0x8B)  # seen on variables of scripts
# Where variables of scripts are: those that are always there, and those that are set on the way.
VARIABLES = ((0x08DE2000, 0x4000), (0x09868000, 0x8000))
PLACE, COLOR, SHOWN, LEADS, LATE = 1.5, 1, 3, range(2), range(3)


def record(psp, presses, frames, libs, has=None):
    """Draws of each frame, as compare_ui.py has them, by movie; texts by movie and place; and the variables of scripts at the start."""
    out = []
    lib = next(x for x in loaded(psp, libs) if (len(x.movies) > 50 if has is None else any(m.hash == has for m in x.movies)))
    held = None
    for n in range(frames):
        if n in presses:
            held = n
            psp.client.call("input.buttons.send", buttons={presses[n]: True})
        if held is not None and n == held + HOLD:
            psp.client.call("input.buttons.send", buttons={presses[held]: False})
        drawn = []
        for d in interface(frame(psp)):
            view = (d.view[0], d.view[1], d.view[3], d.view[4], d.view[9], d.view[10])
            rgba = (d.rgb >> 16, d.rgb >> 8 & 255, d.rgb & 255, d.alpha)
            owner, text = None, None
            if d.prim == TRIANGLES and d.vertices in lib.surfaces_at:
                owner, k, surface = lib.surfaces_at[d.vertices]
                texture = surface[4] if surface[4] != 0xFFFFFFFF else -1
                stride = 16 if d.form == TEXTURED else 12
                points = [struct.unpack_from("<2f", lib.entry, lib.movies[owner].mesh_at + surface[2] + stride * j + stride - 12) for j in range(d.count)]
            elif d.prim == RECTANGLES and d.form == TEXTURED and d.count:
                run = glyph_run(psp, d, lib)
                if run is None:
                    continue  # of another library, as the loading screen's
                texture, points = lib.fonts[run[0]][4][0][2], []
                text = view[4:], written(run[1], lib.fonts[run[0]][1][4] & 0xFFFF)
                data = psp.read(d.vertices, 16 * d.count)
                for j in range(0, d.count, 2):
                    (a, b), (p, q) = (struct.unpack_from("<2f", data, 16 * (j + e) + 4) for e in (0, 1))
                    points += [(a, b), (p, b), (p, q), (a, b), (p, q), (a, q)]
            else:
                continue
            drawn.append((owner, text, (texture, rgba, [(view[0] * x + view[2] * y + view[4], view[1] * x + view[3] * y + view[5]) for x, y in points])))
        out.append((*by_movie(lib, drawn), b"".join(psp.read(at, size) for at, size in VARIABLES), [draw for _, _, draw in drawn]))
    return lib, out


def by_movie(lib, drawn):
    """Draws and texts by movie. A text between the shapes of two movies is of the one that has a text there, the first if both have."""
    owners = [owner for owner, _, _ in drawn]
    seen, texts = collections.defaultdict(list), collections.defaultdict(dict)
    for k, (owner, text, draw) in enumerate(drawn):
        if owner is None:
            before = next((o for o in reversed(owners[:k]) if o is not None), None)
            after = next((o for o in owners[k:] if o is not None), None)
            owner = next((o for o in (before, after) if o is not None and any(
                abs(text[0][0] - x) <= 10.5 and abs(text[0][1] - y) <= 10.5 for x, y in baselines(lib.movies[o]))), before)
            texts[owner][text[0]] = text[1]
        seen[owner].append(draw)
    return dict(seen), dict(texts)


@functools.cache
def baselines(film):
    return {(m[4], m[5] + film.texts[index][5]) for kind, index, m, _ in placements(film, film.main) if kind == TEXT}


def given(film, bytes_):
    """Values of mission-script variables that the movie names, in this part of memory."""
    out = {}
    for name in set(film.strings.split(b"\0")):
        if name.startswith(b"valve_"):
            at = bytes_.find(struct.pack("<I", zlib.crc32(name[6:])))
            while 0 <= at <= len(bytes_) - 8:
                value, = struct.unpack_from("<I", bytes_, at + 4)
                if at % 4 == 0 and value >> 24 in TAGS:
                    out[name.decode()] = str(value & 0xFFFFFF)
                at = bytes_.find(struct.pack("<I", zlib.crc32(name[6:])), at + 1)
    return out


def same(a, b):
    return len(a) == len(b) and all(
        s[0] == t[0] and len(s[2]) == len(t[2]) and all(abs(p - q) <= COLOR for p, q in zip(s[1], t[1]))
        and all(abs(p - q) <= PLACE for x, y in zip(s[2], t[2]) for p, q in zip(x, y)) for s, t in zip(a, b))


def play(program, disc, work, opens, shows, bits, steps):
    """Draws of each step of the engine's, by movie, and what it asked for. opens: movies by the step that is their first."""
    script = [f"host {p}" for p in PREFIXES]
    for n in range(steps):
        script += [f"open {name}" for name, at in opens if at == n]
        script += [f"give {k} {v}" for k, v in shows.get(n, {}).items()]
        script.append(f"step {bits.get(n, 0):X}")
    (work / "script").write_text("\n".join(script) + "\n")
    done = subprocess.run(["flatpak", "run", f"--filesystem={ROOT}", f"--filesystem={disc}:ro", f"--command={program}", "org.freedesktop.Sdk", str(disc),
                           LIBRARY, str(work / "script")], capture_output=True, text=True)
    if done.returncode:
        raise HarnessError(done.stderr)
    out, told, now = collections.defaultdict(list), [], None
    for line in done.stdout.splitlines():
        words = line.split(" ")
        if words[0] == "frame":
            now = words[1]
            out[now].append([])
        elif words[0] in ("call", "set", "problems"):
            told.append(line)
        else:
            v = [float(w) for w in words[5:]]
            out[now][-1].append((int(words[0]), tuple(map(int, words[1:5])), list(zip(v[::2], v[1::2]))))
    return out, told


def own(films):
    """Names that code of these movies sets: the string before a value that is set."""
    out = set()
    for film in films:
        for code in film.codes():
            strings = [film.strings[v[1]:].split(b"\0")[0].decode() for _, op, v, _ in instructions(code) if op == PUSH and v[0] == 0 and v[1] < 0x10000]
            out |= {s for s in strings if s.startswith("valve_")}
    return out


def compare(claims, lib, frames, presses, names, program, disc, work):
    films = [next(m for m in lib.movies if m.hash == movie(n)) for n in names]
    spans = []
    for name, film in zip(names, films):
        number = lib.movies.index(film)
        first = next((n for n, (seen, *_) in enumerate(frames) if number in seen), None)
        if first is None:
            claims.check(False, f"{name} opens")
            return
        last = next((n for n in range(first, len(frames)) if number not in frames[n][0]), len(frames))
        spans.append((first, last, [frames[n][0][number] for n in range(first, last)]))
    begin, end = min(s[0] for s in spans) - max(LEADS), min(s[1] for s in spans)
    # What texts of the program's variables show, by their places.
    places = collections.defaultdict(set)
    for film in films:
        for kind, index, m, _ in placements(film, film.main):
            if kind == TEXT and film.texts[index][0] != 0xFFFF:
                variable = film.strings[film.texts[index][0]:].split(b"\0")[0].decode()
                # Some movies keep a copy under this name of what the program gives them.
                variable = variable.removeprefix("local_") if variable.removeprefix("local_").split("_")[0] in PREFIXES else variable
                if variable.split("_")[0] in PREFIXES:
                    places[lib.movies.index(film), variable].add((m[4], m[5] + film.texts[index][5]))
    # Variables of scripts: what they are at the start, and later changes of those that the movies do not set themselves.
    theirs, before, shows = own(films), {}, {}
    for n in range(max(begin, 0), end):
        now = {}
        for film in films:
            now |= given(film, frames[max(n - 1, 0)][2])
        shows[n - begin] = {k: v for k, v in now.items() if before.get(k) != v and (not before or k not in theirs or k not in before)}
        before = now if not before else before | {k: v for k, v in now.items() if k not in theirs or k not in before}
        for (number, variable), at in places.items():
            for (x, y), text in frames[n][1].get(number, {}).items():
                if any(abs(x - p) <= 10.5 and abs(y - q) <= 10.5 for p, q in at):
                    shows[n - begin][variable] = text
                    # Code that copies it for a text has run in the frame before the text is first seen.
                    if n > max(begin, 0) and not any(variable in shows[k] for k in shows if k < n - begin):
                        shows[n - begin - 1][variable] = text

    def fit(leads, late):
        """For each movie, frames that are the same, if the engine's are this many steps ahead at the first and see presses this late."""
        opens = [(name, span[0] - begin - lead) for name, span, lead in zip(names, spans, leads)]
        bits = {n - begin + late: BITS[b] for n, b in presses.items() if n >= begin}
        ours, told = play(program, disc, work, opens, shows, bits, end - begin)
        good = []
        for name, (first, _, drawn), lead in zip(names, spans, leads):
            good.append([same(a, b) for a, b in zip(ours[name][lead:], drawn)])
        return good, ours, told

    def total(result):
        return sum(sum(g) for g in result[0])

    best = max(((total(fit(leads, late)), [-x for x in leads], -late) for leads in itertools.product(LEADS, repeat=len(names)) for late in LATE))
    leads, late = [-x for x in best[1]], -best[2]
    good, ours, told = fit(leads, late)
    for name, right, (first, _, drawn), lead in zip(names, good, spans, leads):
        wrong = [n for n, ok in enumerate(right) if not ok]
        changes = sum(not same(a, b) for a, b in zip(drawn, drawn[1:]))
        claims.check(not wrong and any(t == f"problems {name} 0" for t in told),
                     f"{name}: {sum(right)} of {len(right)} frames are the same draws, {changes} of them new, from step {lead}, presses seen {late} later" + (f"; not {wrong[:12]}" if wrong else ""))
        for n in wrong[:SHOWN]:
            for k, (a, b) in enumerate(zip(ours[name][lead + n], drawn[n])):
                if not same([a], [b]):
                    print(f"    frame {n}: draw {k} of {len(ours[name][lead + n])} and {len(drawn[n])}: {a[:2]} {len(a[2])} {a[2][:1]} against {b[:2]} {len(b[2])} {b[2][:1]}, {sum(any(abs(x - y) > PLACE for x, y in zip(p, q)) for p, q in zip(a[2], b[2]))} vertices off")
                    break
            else:
                print(f"    frame {n}: {len(ours[name][lead + n])} and {len(drawn[n])} draws")
    if total(fit(leads, 10_000)) < total((good,)):
        for shift in (late + 1, late - 1):
            claims.check(total(fit(leads, shift)) < total((good,)), f"control: with presses seen {shift} later fewer frames fit, {total(fit(leads, shift))} of {total((good,))}")
    else:
        print("    no press did anything")


def main(disc, directory, program, only=None):
    claims, libs = Claims(), libraries(directory)
    (ROOT / ".harness").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / ".harness") as work, launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for name, (state, prelude, presses, count, movies) in SCENARIOS.items():
            if only and name != only:
                continue
            psp.load(STATES / f"{state}.ppst")
            psp.client.call("input.buttons.send", buttons=dict.fromkeys(BITS, False))
            for step in prelude:
                if isinstance(step, str):
                    psp.press(step, 6, 1_500_000)
                else:
                    psp.run_for(step * 1_000_000)
            lib, frames = record(psp, presses, count, libs)
            print(f"{name}:", flush=True)
            compare(claims, lib, frames, presses, movies, program, disc, pathlib.Path(work))
    return claims.done()


if __name__ == "__main__":
    # All of them are minutes to most of an hour, so that has to be asked for: docs/harness.md, Footguns.
    if len(sys.argv) != 5 or sys.argv[4] not in (*SCENARIOS, "all"):
        sys.exit(f"usage: compare_ui_play.py ISO DIRECTORY SOCOM_UI_PLAY SCENARIO|all\n  SCENARIO: {', '.join(SCENARIOS)}. all is only for major milestones")
    sys.exit(main(pathlib.Path(sys.argv[1]).resolve(), sys.argv[2], pathlib.Path(sys.argv[3]).resolve(), None if sys.argv[4] == "all" else sys.argv[4]))
