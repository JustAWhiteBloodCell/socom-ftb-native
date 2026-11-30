#!/usr/bin/env python3
"""Check docs/re/ui-hud.md in a mission. Takes an FTB2 ISO, its extracted files, and the states that watch_gameplay_state.py
makes (mission.ppst, mission-stand.ppst, mission-prone.ppst). Compares numbers only.
"""
import math
import pathlib
import struct
import sys

from psp import HarnessError, launch
from watch_gameplay_common import CROUCH, PLAYER, PRONE, STAND, position, yaw
from watch_ui_common import (PLAIN, RECTANGLES, TEXTURED, TRIANGLES, Claims, entries, frame, interface, libraries, loaded,
                             movie, movies_drawn, stick, u32)

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_zrdr import pairs, parse  # noqa: E402

CHARACTERS, HEALTH, FRAME_TIME = 0x08D58910, 0xA48, 0x08CF33D8
GREEN, RED, HUD_DEPTH = 0x00FF00, 0xFF0000, -298
LINES, LINE_FORM = 1, 0x800118
REST, LARGEST = 0.55, 16.5
MIDDLE, NOT_DRAWN = (350, 152), (1, 6)
SHOWN = {None: ("weaponinfobox", "actions", "spinfobox"), "select": ("tacmap",), "start": ("pausemenu",),
         "circle": ("weaponinfobox", "spinfobox", "tcm"), "right": ("weaponinfobox", "actions", "spinfobox", "freelook")}


def begin(psp, state=STAND, settle=100_000):
    psp.load(state)
    stick(psp)
    psp.run_for(settle)


def bars(psp):
    """(width on screen in pixels, color) of the plain shapes between green and red, in the order drawn."""
    out = []
    for d in interface(frame(psp)):
        if d.form == PLAIN and d.prim == TRIANGLES and d.rgb & 255 == 0 and d.rgb >> 16 != d.rgb >> 8 & 255 and d.alpha == 153:
            data = psp.read(d.vertices, 12 * d.count)
            xs = [struct.unpack_from("<f", data, 12 * k)[0] for k in range(d.count)]
            out.append(((max(xs) - min(xs)) * d.view[0] / 20, d.rgb))
    return out


def models(psp):
    """Matrices of the small models in front of the camera, in order."""
    return [d.view for d in frame(psp) if abs(d.view[11] - HUD_DEPTH) < 1 and d.form == 0x1A2]


def spread(views):
    """How far the four ticks stand from the middle, or None if they do not stand alike."""
    ticks = [v for v in views if abs(v[9]) < 50 and abs(v[10]) < 50 and max(abs(v[9]), abs(v[10])) > 0.1]
    far = sorted((round(v[9], 2), round(v[10], 2)) for v in ticks)
    if len(far) != 4:
        return None
    s = max(far)[0]
    return s if far == sorted([(s, 0), (-s, 0), (0, s), (0, -s)]) else None


def segments(areas):
    """Pairs of points of the lines of an AIMm entry's first map, in the level."""
    top = struct.unpack_from("<I", areas, 0)[0]
    low = struct.unpack_from("<3f", areas, struct.unpack_from("<I", areas, 0x28)[0] + 8)
    at = struct.unpack_from("<I", areas, top + 0x14)[0]
    first, last = struct.unpack_from("<2I", areas, at + 0xC4)
    out = []
    for line in range(first, last, 0x18):
        begin_, end, _, _, how = struct.unpack_from("<5I", areas, line)
        if how & 15 in NOT_DRAWN:
            continue
        points = [(low[0] + 10 * ((cell >> 6 & 0x1FFF) + (part & 15) / 10), low[2] + 10 * ((cell >> 19) + (part >> 4 & 15) / 10))
                  for cell, part in (struct.unpack_from("<2I", areas, k) for k in range(begin_, end, 8))]
        out += list(zip(points, points[1:]))
    return out


def text_alphas(psp):
    return [d.alpha for d in interface(frame(psp, 7_000)) if d.prim == RECTANGLES and d.form == TEXTURED and d.count and d.rgb == 0xFFFFFF]


def main(disc, directory):
    claims, libs = Claims(), libraries(directory)
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for button, names in SHOWN.items():
            begin(psp)
            if button:
                psp.press(button, 6, 1_500_000)
            else:
                psp.run_for(1_500_000)
            drawn = movies_drawn(frame(psp), loaded(psp, libs))
            claims.check(drawn == [movie(n) for n in names], f"after {button or 'nothing'}: {', '.join(names)}")
        begin(psp)
        psp.client.call("input.buttons.send", buttons={"left": True})
        psp.run_for(1_200_000)
        held = movies_drawn(frame(psp), loaded(psp, libs))
        psp.client.call("input.buttons.send", buttons={"left": False})
        psp.run_for(1_500_000)
        after = movies_drawn(frame(psp), loaded(psp, libs))
        claims.check(movie("weaponselection") in held and movie("weaponselection") not in after, "the weapon choice is there while left is held, and gone after")

        begin(psp)
        player, mate = struct.unpack("<2I", psp.read(u32(psp, CHARACTERS), 8))
        full = bars(psp)
        claims.check([c for _, c in full] == [GREEN] * 2 and player == PLAYER, "two green bars; the player is the first character")
        for who, bar, name in ((player, 1, "the player's, second drawn"), (mate, 0, "the teammate's, first drawn")):
            fits, others, colors = True, True, True
            for value in (0.8, 0.5, 0.31, 0.29, 0.1, 1.5):
                begin(psp)
                psp.write(who + HEALTH, struct.pack("<f", value))
                psp.run_for(1_200_000)
                got = bars(psp)
                fits &= len(got) == 2 and abs(got[bar][0] / full[bar][0] - min(value, 1)) < 0.02
                others &= len(got) == 2 and got[1 - bar] == full[1 - bar]
                colors &= len(got) == 2 and got[bar][1] == (GREEN if value > 0.3 else RED)
            claims.check(fits and others, f"health {HEALTH:X} is {name} bar's width, at most full, and not the other's")
            claims.check(colors, "green over 0.3, red below")
        begin(psp)
        psp.write(player + HEALTH, struct.pack("<f", 0.9))
        psp.run_for(50_000)
        flash = []
        for _ in range(60):
            flash += [c for _, c in bars(psp)[1:]]
        claims.check(RED in flash and GREEN in flash, f"after a loss the bar changes between the two for a moment: {len(set(flash))} colors seen")

        rest = []
        for state in (STAND, CROUCH, PRONE):
            begin(psp, state, 500_000)
            rest.append(spread(models(psp)))
        claims.check(rest == [REST] * 3, f"at rest the ticks stand {REST} from the middle in three stances: {rest}")
        for push, least, most in ((1, 16, 22), (0.4, 4, 6)):
            begin(psp)
            stick(psp, 0, push)
            psp.run_for(150_000)
            a, at = spread(models(psp)), psp.status()["us"]
            psp.run_for(300_000)
            b, later = spread(models(psp)), psp.status()["us"]
            speed = (b - a) / (later - at) * 1e6 if a and b else 0
            claims.check(least < speed < most, f"walking with the stick at {push} they part by {speed:.1f} a second")
        begin(psp)
        stick(psp, 0, 1)
        psp.run_for(1_300_000)
        widest = spread(models(psp))
        stick(psp)
        psp.run_for(1_500_000)
        claims.check(widest == LARGEST and spread(models(psp)) == REST, f"up to {widest}, and back within 1.5 s")

        turned = []
        for seconds in (0, 0.4, 0.8, 1.2):
            begin(psp)
            if seconds:
                stick(psp, 1, 0)
                psp.run_for(int(seconds * 1e6))
                stick(psp)
            psp.run_for(800_000)
            dial = models(psp)[0]
            turned.append((yaw(psp), math.atan2(dial[1], dial[0])))
        claims.check(all(abs(math.remainder(r - (math.pi - y), math.tau)) < 0.01 for y, r in turned), "the dial is turned by pi less the player's yaw")
        claims.check(max(y for y, _ in turned) - min(y for y, _ in turned) > 0.5 and
                     not all(abs(math.remainder(r - (math.pi + y), math.tau)) < 0.01 for y, r in turned), "control: not pi and the yaw, over turns that differ")

        # How fast it opens, by stance and by how far the stick is, and how clear it is. 18 to 19 at full stick, by the dead zone's share at less.
        for state, push, speed, most in ((STAND, 1, 18, 16.5), (STAND, 0.7, 18 * 0.625, 16.5), (STAND, 0.4, 18 * 0.25, 16.5), (PRONE, 1, 31, 11)):
            begin(psp, state, 300_000)
            stick(psp, 0, push)
            psp.run_for(120_000)
            a, at = spread(models(psp)), psp.status()["us"]
            psp.run_for(120_000)
            b, later = spread(models(psp)), psp.status()["us"]
            found = (b - a) / (later - at) * 1e6
            claims.check(abs(found - speed) < 0.06 * speed, f"stick {push} in {state.stem}: {found:.1f} a second, {speed:.1f} expected")
            psp.run_for(1_400_000)
            if push == 1:
                claims.check(abs(spread(models(psp)) - most) < 0.01, f"and at most {spread(models(psp))}")
        begin(psp, STAND, 300_000)
        stick(psp, 0, 1)
        fits, seen = True, set()
        for _ in range(12):
            ticks = [d for d in frame(psp) if abs(d.view[11] - HUD_DEPTH) < 1 and d.form == 0x1A2][4:]
            s, alpha = max(abs(d.view[9]) + abs(d.view[10]) for d in ticks), {d.state["93"] if "93" in d.state else d.state[93] for d in ticks}
            fits &= len(alpha) == 1 and abs(min(255, 255 * (0.2 + 0.069 * (s - REST))) - min(alpha)) < 2
            seen |= alpha
            psp.run_for(50_000)
        claims.check(fits and len(seen) > 5, f"their light's alpha is 0.2 and 0.069 for each unit they are apart: {sorted(seen)}")

        # The teammate's sign, with the teammate put somewhere.
        fits, shown, control = True, [], 0
        for dx, dz in ((0, 30), (40, 0), (-60, 20), (0, 100), (150, 0), (-30, -30), (0, 5)):
            begin(psp, STAND, 200_000)
            place = position(psp)
            psp.write(mate + 0x18, struct.pack("<3f", place[0] + dx, place[1], place[2] + dz))
            psp.run_for(60_000)
            there, place = struct.unpack("<3f", psp.read(mate + 0x18, 12)), position(psp)
            away, angle = math.hypot(there[0] - place[0], there[2] - place[2]), yaw(psp) - math.atan2(there[0] - place[0], there[2] - place[2])
            views = models(psp)
            x, y = (b - a for a, b in zip(views[0][9:11], views[2][9:11]))
            r = max(away, 30) * 23 / 300
            fits &= away < 25 and abs(math.hypot(x, y) - r) < 0.03 or abs(x - r * math.sin(angle)) < 0.05 and abs(y - r * math.cos(angle)) < 0.05
            control += abs(x + r * math.sin(angle)) < 0.05 and abs(y - r * math.cos(angle)) < 0.05
            shown.append(round(math.hypot(x, y), 2))
        claims.check(fits, f"the teammate's sign is at 23/300 of their distance, at least 2.3, in their direction: {shown}")
        claims.check(control < 3, f"control: not mirrored, {control}")

        # A text that fades in and out: one key of the movie a game frame, whatever the frame took.
        begin(psp)
        psp.press("right", 6, 200_000)
        lib = next(x for x in loaded(psp, libs) if any(m.hash == movie("freelook") for m in x.movies))
        film = next(m for m in lib.movies if m.hash == movie("freelook"))
        key_alphas = [film.colors[k[3]][3] * 255 >> 8 for k in film.main.layers[0][1]]
        seen, times = [], []
        for _ in range(50):
            alphas = text_alphas(psp)
            seen.append(next((a for a in alphas if a in key_alphas and a != 255), None if len(alphas) < 4 else 255))
            times.append(struct.unpack("<f", psp.read(FRAME_TIME, 4))[0])
        n = len(key_alphas)
        follow = [s for s in range(n) if all(a is None and key_alphas[(s + i) % n] == 0 or a == key_alphas[(s + i) % n] for i, a in enumerate(seen))]
        claims.check(len(follow) == 1, f"the free look text goes one of {n} keys a frame at {film.rate / 256:g} in the file; frames took {min(times) * 1e3:.1f} to {max(times) * 1e3:.1f} ms")

        # The map's lines: those of the mission's AIMm entry, in order, but for the types that are not drawn.
        path = next(p for p in sorted(pathlib.Path(directory).rglob("SP.ZDB")) if p.parent.name.upper() == "MOUNTAIN_SP")
        _, areas = next(iter(entries(path.read_bytes(), b"AIMm")))
        expected = segments(areas)

        def shown():
            """Pixels for a unit and what is in the middle, along x and z, and how far a point is off at most."""
            drawn = [struct.unpack("<H3hH3h", psp.read(d.vertices, 16)) for d in frame(psp) if d.form == LINE_FORM and d.prim == LINES]
            if len(drawn) != len(expected):
                return None
            out, most = [], 0
            for axis in (0, 1):
                a = [p[axis] for s in expected for p in s]
                b = [v for d in drawn for v in (d[1 + axis], d[5 + axis])]
                mean_a, mean_b = sum(a) / len(a), sum(b) / len(b)
                scale = sum((x - mean_a) * (y - mean_b) for x, y in zip(a, b)) / sum((x - mean_a) ** 2 for x in a)
                out += [scale, mean_a + (MIDDLE[axis] - mean_b) / scale]
                most = max(most, max(abs(mean_b + scale * (x - mean_a) - y) for x, y in zip(a, b)))
            return out[0], out[2], out[1], out[3], most

        def open_map():
            begin(psp)
            psp.press("select", 6, 1_500_000)

        open_map()
        there, place = shown(), position(psp)
        claims.check(there is not None and there[4] < 1.3 and abs(there[0] - 0.2) < 0.001 and abs(there[1] - 0.2) < 0.001,
                     f"all {len(expected)} pieces of the map's lines are where the entry says, within {there[4]:.2f} of a pixel; {there[0]:.4f} and {there[1]:.4f} pixels for a unit")
        claims.check(abs(there[2] - place[0]) < 5 and abs(there[3] - place[2]) < 5, "the player is in the middle, at 350, 152")
        for button, limit, name in (("rtrigger", 0.64, "nearer"), ("ltrigger", 0.08, "farther")):
            open_map()
            psp.client.call("input.buttons.send", buttons={button: True})
            psp.run_for(500_000)
            a = shown()
            psp.run_for(500_000)
            b = shown()
            psp.run_for(6_000_000)
            c = shown()
            psp.client.call("input.buttons.send", buttons={button: False})
            rate = abs(b[0] - a[0]) / 0.5
            claims.check(0.08 < rate < 0.14 or (button == "ltrigger" and b[0] < 0.1), f"{name}: {rate:.3f} a second")
            claims.check(abs(c[0] - limit) < 0.002, f"at most {c[0]:.4f}")
        for push, expect in ((1, 915), (0.5, 915 * 0.375)):
            open_map()
            stick(psp, push, 0)
            psp.run_for(200_000)
            a = shown()
            psp.run_for(400_000)
            b = shown()
            stick(psp)
            claims.check(abs((b[2] - a[2]) / 0.4 - expect) < 0.08 * expect and abs(b[3] - a[3]) < 5, f"the stick at {push} moves it {(b[2] - a[2]) / 0.4:.0f} units a second")

        begin(psp)
        psp.press("select", 6, 1_500_000)
        colors = set()
        for d in frame(psp):
            if d.form == LINE_FORM and d.prim == LINES:
                colors |= {struct.unpack_from("<H", psp.read(d.vertices, 2))[0]}
        path = next(p for p in sorted(pathlib.Path(directory).rglob("*")) if p.name.upper() == "AUX_ZRDR.ZDB")
        entry = next(e for name, e in entries(path.read_bytes(), b"ZRDR") if name == "hud_tacmap.rdr")
        kinds = {}
        for row in pairs(pairs(parse(entry))["tacmap"])["lines"]:
            if isinstance(row, list):
                values = pairs(row)
                r, g, b = values["color"]
                kinds[r >> 4 | g >> 4 << 4 | b >> 4 << 8 | int(values["opacity"][0] * 255) >> 4 << 12] = values["type"][0]
        claims.check(len(colors) > 2 and colors <= set(kinds), f"lines of the map have the colors of {len(colors)} of the {len(kinds)} line types of the entry: {sorted(kinds.get(c, -1) for c in colors)}")
        swapped = {k >> 8 & 15 | k & 0xF0F0 | (k & 15) << 8 for k in kinds}
        claims.check(not colors <= swapped, "control: not with red and blue exchanged")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_ui_hud.py ISO DIRECTORY")
    try:
        sys.exit(main(pathlib.Path(sys.argv[1]), sys.argv[2]))
    except HarnessError as error:
        sys.exit(str(error))
