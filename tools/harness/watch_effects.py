#!/usr/bin/env python3
"""Check what docs/re/effects.md says of shots at walls. Takes an FTB2 ISO, its extracted files, and a state of POPPY_FIELD_SP in
which the player has the rifle raised at something near. What is in the way is made of other materials in memory, one after another.
"""
import collections
import pathlib
import struct
import sys

import numpy as np

from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_gameplay_common import Claims, buttons, stick
from watch_levels import level_in
from watch_ui_common import frame

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_effects import emitters, materials, weapon_effects  # noqa: E402
from check_gameplay_collision import polygons  # noqa: E402

RIFLE, IMPACT = 0x2F8542C7, 0x80
PARTICLE = 0x19F  # the vertex format that only particles have here
REACH = 60.0


def quads(psp, wait=12_000):
    """(texture's name, middle) of each square that is drawn."""
    for draw in frame(psp, wait):
        if draw.form & 0xFFFFFF != PARTICLE or draw.count != 3:
            continue
        data = psp.read(draw.vertices, 72)
        corner = [struct.unpack_from("<2f4B3f", data, 24 * i) for i in range(3)]
        if corner[0][:2] != (1.0, 1.0):
            continue  # the other half of one
        points = np.array([c[6:] for c in corner])
        yield struct.unpack("<I", psp.read(draw.texture - 0x30 + 8, 4))[0], (points[1] + points[2]) / 2


def shoot(psp):
    """Squares by picture, of three shots."""
    out = []
    buttons(psp, cross=True)
    for _ in range(26):
        out.append(list(quads(psp)))
    buttons(psp, cross=False)
    return out


def main(disc, directory, state):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(200_000)
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
        folder, entry, _, at, base = level_in(ram, directory)
        ready = pathlib.Path(state).with_name("effects.ppst")
        psp.save(ready)
        try:
            first = next((q for q in shoot(psp) if q), None)
            claims.check(first is not None, "a shot shows something where it strikes")
            if first is None:
                return claims.done()
            where = np.mean([q[1] for q in first], axis=0)
            near = [p for p in polygons(entry, at) if min(np.linalg.norm(np.array(c) - where) for c in p[3]) < REACH]
            print(f"      struck at {where.round(1)}, polygons around by material: {dict(collections.Counter(p[1] >> 10 & 63 for p in near))}")
            shown, names, known = weapon_effects(directory, RIFLE), materials(directory), emitters(directory, folder)
            for number in (11, 8, 12, 22, 29, 34, 45, 2, 3, 5, 6, 7):
                psp.load(ready)
                stick(psp)
                for p in near:
                    psp.write(base + p[0] + 0xC, struct.pack("<I", p[1] & ~(63 << 10) | number << 10))
                psp.run_for(100_000)
                drawn = [q for f in shoot(psp) for q in f]
                got = {q[0] for q in drawn if np.linalg.norm(q[1] - where) < REACH}
                beyond = [q for q in drawn if np.linalg.norm(q[1] - where) >= REACH]
                scripts = [e["script"] for e in shown if e["sort"] == IMPACT and e["material"] == names[number]]
                may = {e["texture"] for s in scripts for e in known.get(s, [])}
                print(f"      {number}: {len(scripts)} scripts, textures {[hex(t) for t in got]} of {[hex(t) for t in may]}")
                if may:
                    claims.check(bool(got) and got <= may, f"material {number} shows textures of its script only")
                else:
                    claims.check(not got, f"material {number} shows nothing there")
                    claims.check(bool(beyond), f"and the shots strike what is behind it, {[tuple(q[1].round()) for q in beyond[:2]]}")
        finally:
            ready.unlink(missing_ok=True)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_effects.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
