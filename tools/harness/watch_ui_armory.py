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
TEXT, CLASS, SUBCLASS, PRICE, NEEDS, SELF = 0x198, 0x1A4, 0x1A8, 4, 8, 0x194
PRIMARY, SECONDARY = (zlib.crc32(n) for n in (b"PRIMARY", b"SECONDARY"))
EQUIPMENT = {zlib.crc32(b"GRENADE"), zlib.crc32(b"EQUIPMENT")}
LEFT_OUT = {0xFE503176, 0x1C02A7EE}  # subclasses of equipment, a guess
LAUNCHER, BARREL, SCOPE, LASER = 0xBDAFA959, 0x6B0C6607, 0xF7FB9763, 0x1E18667C  # classes of attachments
PLACES = ({LAUNCHER, BARREL, 0}, {SCOPE, LASER, 0})  # of the first and second place; 0 is the empty one
EQUITY, INFLUENCE = 0x08D185F4, 0x08D185F8  # the player's, while the menus are there
WORD, CE = (7660, 5280), (5440, 5280)
COST = re.compile(r" ?CE Cost: (\d+)")  # with a space where it is too much
FIRST = {"primary": (260, 1440), "secondary": (3800, 1440), "equipment": (7340, 1440)}
PATHS = {"primary": (), "secondary": ("right",), "equipment": ("right", "right")}


def weapons(entry, texts):
    """[(text, class, subclass, cost, needs)] in the order of the records."""
    out = []
    for at in range(0x40, len(entry) - 0x1B0, 4):
        if struct.unpack_from("<I", entry, at + SELF)[0] == at:
            word = lambda offset: struct.unpack_from("<I", entry, at + offset)[0]
            out.append((texts.get(word(TEXT)), word(CLASS), word(SUBCLASS), word(PRICE), word(NEEDS)))
    return out


def attachments(entry, texts):
    """[(text, class, cost, needs)] as they are numbered, and the numbers that each weapon has a point for, by its text."""
    word = lambda at: struct.unpack_from("<I", entry, at)[0]
    listed = lambda at: [word(o) for o in range(word(at), word(at + 4), 4)]
    every = [(texts.get(word(a + TEXT)), word(a + 0x1A0), word(a + PRICE), word(a + NEEDS)) for a in listed(0x94)]
    return every, {texts.get(word(a + TEXT)): sorted(word(p + 4) for p in listed(a + 0x1E0)) for a in listed(0x64)}


def main(disc, directory):
    claims, libs = Claims(), libraries(directory)
    files = [p.read_bytes() for p in sorted(directory.rglob("*.ZDB"))]
    texts = Texts(next(e for data in files for _, e in entries(data, b"LOCZ")))
    (path,) = [p for p in directory.rglob("GLOBAL.ZDB")]
    entry = next(e for _, e in entries(path.read_bytes(), b"WEAP"))
    every = weapons(entry, texts)
    extras, points = attachments(entry, texts)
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
        psp.save(saved.with_name("team.ppst"))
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
                cost = next((int(m[1]) for t in now.values() if (m := COST.fullmatch(t))), 0)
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

        def put(equity, influence):
            psp.load(saved)
            psp.client.call("input.buttons.send", buttons=dict.fromkeys(BUTTONS, False))
            psp.run_for(700_000)
            word, = struct.unpack("<I", psp.read(EQUITY, 4))
            psp.write(EQUITY, struct.pack("<I", word & 0xFF000000 | equity))
            psp.write(INFLUENCE, struct.pack("<i", influence))
            psp.run_for(600_000)

        def primaries(slot="primary"):
            out = []
            for _ in range(30):
                now = shown()
                name = now.get(FIRST[slot], "").encode("latin-1", "replace")
                if out and name == out[0][0]:
                    break
                out.append((name, next((int(m[1]) for t in now.values() if (m := COST.fullmatch(t))), 0)))
                tap("right", wait=600_000)
            return out

        FIRST.update({0: (260, 3040), 1: (2040, 3040), 2: (3800, 3040)})

        def fitting(weapon, classes, influence):
            return [extras[n][::2] for n in points[weapon] if extras[n][1] in classes and extras[n][3] <= influence]

        def around(found, offered):
            """Whether the two are the same but for where they begin, with the empty one first in the game's and last in the list's."""
            offered = offered[-1:] + offered[:-1]
            start = offered.index(found[0]) if found and found[0] in offered else 0
            return found == offered[start:] + offered[:start]

        for influence, steps in ((0, 0), (0, 1), (1000, 5), (1000, 6)):
            for place, way in enumerate((("down",), ("down", "right"))):
                put(0, influence)
                tap("cross", wait=900_000)
                tap(*["right"] * steps)
                weapon = shown().get(FIRST["primary"], "").encode("latin-1", "replace")
                tap("cross", wait=1_300_000)
                tap(*way)
                tap("cross", wait=900_000)
                found, rule = primaries(place), fitting(weapon, PLACES[place], influence)
                claims.check(len(rule) > 2 and around(found, rule), f"place {place + 1} of primary {steps}: the {len(rule)} attachments with a point and of its classes, with what they cost")
        for steps in (0, 2):
            put(0, 0)
            tap("right")
            tap("cross", wait=900_000)
            tap(*["right"] * steps)
            weapon = shown().get(FIRST["secondary"], "").encode("latin-1", "replace")
            tap("cross", wait=1_300_000)
            tap("down")
            tap("cross", wait=900_000)
            found, rule = primaries(2), fitting(weapon, PLACES[0], 0)
            claims.check(around(found, rule), f"secondary {steps}: {len(rule)} for its place, {len(found)} found")
        put(0, 0)
        tap("cross", wait=900_000)
        before = shown()
        tap("right")
        tap("cross", wait=1_200_000)
        other = shown()
        tap("select", wait=1_500_000)
        after = shown()
        claims.check(all(before[FIRST[k]] != other[FIRST[k]] for k in ("primary", 0, 1)) and other[FIRST[0]] == other[FIRST[1]], "with another primary both its attachments are empty")
        claims.check(all(before[FIRST[k]] == after[FIRST[k]] for k in FIRST), "Select puts back what was there at first")

        for equity, name, where, way, most, price in ((1000, "strikes", (480, 4180), ("up",), 3, 200), (150, "strikes", (480, 4180), ("up",), 1, 200), (1000, "drops", (4020, 4180), ("up", "right"), 1, 100)):
            put(equity, 0)
            tap(*way, wait=900_000)
            tap("cross", wait=900_000)
            seen = [(int(shown()[where]), int(shown()[CE]))]
            for button in ["up"] * 4 + ["down"] * 5:
                tap(button)
                now = shown()
                seen.append((int(now[where]), int(now[CE])))
            numbers = list(range(1, most + 1)) + [most] * (5 - most) + list(range(most - 1, -1, -1))
            numbers += [0] * (10 - len(numbers))
            claims.check(seen == [(n, equity - price * (n - 1)) for n in numbers], f"{name} with {equity}: up and down change them from 0 to {most}, each takes or gives {price}: {seen}")
        put(1000, 0)
        tap("up", wait=900_000)
        tap("cross", wait=900_000)
        tap("up")
        bought = shown()[(480, 4180)]
        tap("select", wait=1_500_000)
        claims.check(bought == "2" and shown()[(480, 4180)] == "2", "Select does not change how many strikes there are")

        def teammate(slot):
            psp.load(saved.with_name("team.ppst"))
            psp.client.call("input.buttons.send", buttons=dict.fromkeys(BUTTONS, False))
            psp.run_for(900_000)
            tap("down", "down")
            tap("cross", wait=2_500_000)
            tap(*PATHS[slot])
            tap("cross", wait=900_000)
            return primaries(slot)

        for slot, less in (("primary", lambda w: w[3] == 2800), ("secondary", lambda w: False), ("equipment", lambda w: w[1] == zlib.crc32(b"EQUIPMENT"))):
            found = [n for n, _ in teammate(slot)]
            listed = [w[0] for w in of[slot]]
            found = [n for n in found if n in listed]
            offered = [w[0] for w in of[slot] if w[4] == 0 and not less(w)]
            claims.check(around(found, offered), f"the teammate: {len(offered)} of {slot}")
        put(0, 0)
        tap("cross", wait=900_000)

        words = []
        for influence in (-1, 0, 199, 200, 399, 400, 599, 600):
            put(0, influence)
            words.append(shown().get(WORD))
        claims.check(words[1] == words[2] and words[3] == words[4] and words[5] == words[6] and len(set(words)) == 5, "what is said of the influence changes at 0, 200, 400 and 600")
        for influence in (199, 200, 400, 600):
            put(0, influence)
            tap("cross", wait=900_000)
            offered = [w[0] for w in of["primary"] if w[4] <= influence]
            found = [name for name, _ in primaries()]
            start = offered.index(found[0])
            claims.check(found == offered[start:] + offered[:start], f"with an influence of {influence} the {len(offered)} primaries are offered that need no more, in order")
        dear = next(w for w in of["primary"] if w[4] == 0 and w[3] > 1000)
        steps = [w[0] for w in of["primary"] if w[4] == 0].index(dear[0])
        for equity, buys in ((dear[3] - 1, False), (dear[3], True)):
            put(equity, 0)
            tap("cross", wait=900_000)
            tap(*["right"] * steps)
            tap("cross", wait=1_500_000)
            tap("left")
            tap("cross", wait=2_000_000)
            now = shown()
            claims.check(now.get(CE) == str(0 if buys else equity), f"with {equity} for what costs {dear[3]} there are {now.get(CE)} afterwards")
        claims.check(not any(COST.fullmatch(t) for t in shown().values()), "what was bought costs nothing")
        tap("left")
        claims.check([c for n, c in primaries() if n == dear[0]] == [0], "also when it is looked at again")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_ui_armory.py ISO DIRECTORY")
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])))
