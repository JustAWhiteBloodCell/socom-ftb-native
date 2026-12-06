#!/usr/bin/env python3
"""Check what docs/re/effects.md, "Fireteam Bravo 1", says of shots of the player's weapons. Takes an FTB1 ISO, its extracted
files, and a state of CHILE_VILLAGE in which the player has the suppressed M4A1 the mission gives raised at the ground some way
ahead. It fires that, then takes the second weapon, the HK7, from the menu of weapons (left, down, cross) and fires it.
Particles are told apart by their textures, and from where they are drawn by how far that is from the player.
"""
import pathlib
import struct
import sys

import numpy as np

from psp import launch
from watch_gameplay_common import Claims, buttons, stick
from watch_ui_common import walk

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_effects import emitters, only, words, effect  # noqa: E402
from check_gameplay_script import u32  # noqa: E402

ENQUEUE = 0x08BF199C  # FTB1's import of sceGeListEnQueue (ftb1.md)
POSITION = 0x08D55360  # the player's (gameplay-player.md)
PARTICLE = 0x19F
RIFLE, FLASH, SMOKE = 0xD3E46CCE, 0x18, 0x14
NEAR = 30.0  # of the player: the muzzle and what leaves it


def frame(psp, wait=12_000):
    psp.run_to(ENQUEUE)
    start = psp.register("a0")
    psp.run_for(wait)
    return list(walk(psp, start))


def particles(psp, me):
    """(texture's name, how many squares, how far from the player) of each strip of particles drawn."""
    for draw in frame(psp):
        if draw.form & 0xFFFFFF != PARTICLE or draw.prim != 4 or draw.count < 4 or not draw.texture:
            continue
        name = struct.unpack("<I", psp.read(draw.texture - 0x30 + 8, 4))[0]
        data = psp.read(draw.vertices, 24 * draw.count)
        points = np.array([struct.unpack_from("<3f", data, 24 * k + 12) for k in range(draw.count)])
        yield name, (draw.count + 2) // 6, float(np.linalg.norm(points.mean(axis=0) - me))


def textures(directory, sort):
    """Of the scripts of the rifle's effects of that sort, with what they call."""
    entry, known = only(directory, b"WEAP"), emitters(directory, "CHILE_VILLAGE")
    every = words(entry, 0xB4)
    for at in words(entry, 0x64):
        if u32(entry, at + 4) == RIFLE:
            own = [effect(entry, every[i]) for i in words(entry, u32(entry, at + 0x18) + 0x38)]
            return {e["texture"] for x in own if x["sort"] == sort for e in known.get(x["script"], [])}
    raise LookupError(hex(RIFLE))


def shoot(psp, me):
    """Particles of the pictures after a tap of the button to fire."""
    buttons(psp, cross=True)
    seen = []
    for i in range(24):
        if i == 4:
            buttons(psp, cross=False)
        seen.append(list(particles(psp, me)))
    return seen


def judge(claims, seen, smoke, only_flash, which):
    near = [[p for p in f if p[2] < NEAR] for f in seen]
    smoking = [sum(p[1] for p in f if p[0] in smoke) for f in near]
    print(f"      {which}: squares of smoke near the player by frame: {smoking}")
    claims.check(max(smoking) == 5 and smoking.index(5) <= 2, f"{which}: the smoke's two emitters, of 4 and 1, are drawn near the player from the first pictures")
    claims.check(sum(1 for n in smoking if n) * 16.7 <= 500 + 17, f"{which}: and gone within the most of their life, 0.5 s")
    claims.check(not any(p[0] in only_flash for f in near for p in f), f"{which}: no texture only of the flash, {[hex(t) for t in only_flash]}, is near the player")
    claims.check(any(p[2] >= NEAR for f in seen for p in f), f"{which}: the shot shows something where it strikes, further off")


def main(disc, directory, state):
    claims = Claims()
    flash, smoke = textures(directory, FLASH), textures(directory, SMOKE)
    only_flash = flash - smoke
    with launch(disc, stopped=True) as psp:
        psp.load(state)
        stick(psp)
        psp.run_for(33_000)
        me = np.array(struct.unpack("<3f", psp.read(POSITION, 12)))
        judge(claims, shoot(psp, me), smoke, only_flash, "the suppressed M4A1")
        psp.load(state)
        stick(psp)
        psp.run_for(33_000)
        psp.press("left", frames=6, run_us=600_000)
        psp.press("down", frames=6, run_us=400_000)
        psp.press("cross", frames=6, run_us=2_500_000)
        me = np.array(struct.unpack("<3f", psp.read(POSITION, 12)))
        judge(claims, shoot(psp, me), smoke, only_flash, "the HK7, without one")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_effects_ftb1.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
