#!/usr/bin/env python3
"""Check docs/re/characters.md against the player in the running game. Takes an FTB2 ISO, the folder with the states that
watch_gameplay_state.py makes, and the extracted disc. Needs numpy.
"""
import pathlib
import struct
import sys

import numpy as np

import watch_gameplay_common as game
from psp import launch

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_characters import CHARACTER, GEAR, HAND, MOUNT, PLAYER, every_entry, list_of, scripts, vector, word  # noqa: E402
from check_characters import WEAPON_TRACK  # noqa: E402
import zlib  # noqa: E402

PLAYER_NODE = 0x09BC9830


def lists(psp, at):
    begin, end = struct.unpack("<2I", psp.read(at, 8))
    ok = 0x08800000 <= begin <= end < 0x0A000000 and end - begin < 4096
    return struct.unpack(f"<{(end - begin) // 4}I", psp.read(begin, end - begin)) if ok else ()


class Node:
    def __init__(self, psp, at, parent=None):
        raw = psp.read(at, 0xA0)
        self.at, self.parent = at, parent
        self.hash, self.shown = struct.unpack_from("<I", raw, 4)[0], struct.unpack_from("<I", raw, 0x98)[0] & 1
        self.matrix = np.array(struct.unpack_from("<16f", raw, 0x10)).reshape(4, 4)
        prototype = struct.unpack_from("<I", raw, 0x88)[0]
        self.model = game.u32(psp, prototype + 4) if prototype else 0
        self.children = [Node(psp, c, self) for c in lists(psp, at + 0x50)]

    def all(self):
        yield self
        for c in self.children:
            yield from c.all()


def turned(angles):
    out = np.eye(3)
    for axis, a in enumerate(angles):
        c, s = np.cos(a), np.sin(a)
        out = out @ {0: np.array([[1, 0, 0], [0, c, s], [0, -s, c]]), 1: np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]]), 2: np.array([[c, s, 0], [-s, c, 0], [0, 0, 1]])}[axis]
    return out


def quaternion(q):
    x, y, z, w = np.array(q) / np.linalg.norm(q)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)], [2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)],
                     [2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)]])


def main(disc, states, extracted):
    claims = game.Claims()
    run = next(p for p in extracted.rglob("*") if p.name.upper() == "RUN")

    def entry(path, kind):
        return next(e for tag, e in every_entry(next(run.glob(path)).read_bytes()) if tag == kind)

    chars, weapons = entry("MOUNTAIN_SP/SP.ZDB", "CHAR"), entry("GLOBAL.ZDB", "WEAP")
    own = vector(chars, 0x24, 4 + CHARACTER)[0]
    gear = vector(chars, 0x38, 4 + GEAR)
    mounts = {word(chars, m): m for m in range(word(chars, 0x60), word(chars, 0x60) + MOUNT * word(chars, 0x64), MOUNT)}
    items = vector(chars, own + 0x300)
    names = {word(weapons, r + 0x190): r for r in list_of(weapons, 0x64)}
    attachments = [word(weapons, r + 0x190) for r in list_of(weapons, 0x94)]
    attachment = {word(weapons, r + 0x190): r for r in list_of(weapons, 0x94)}

    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        game.start(psp, states / "mission-stand.ppst", 300_000)
        top = Node(psp, PLAYER_NODE)
        nodes = list(top.all())
        claims.check(top.hash == PLAYER and top.model == word(chars, own + 4), "the player is an instance of the model of the mission's first character")
        bones = {n.hash: n for n in nodes}

        def at_mount(node, m):
            position, angles = struct.unpack_from("<3f", chars, m + 0x10), struct.unpack_from("<3f", chars, m + 0x1C)
            return max(np.abs(node.matrix[3, :3] - position).max(), np.abs(node.matrix[:3, :3] - turned(angles)).max())

        expected = [gear[i] for i in vector(chars, own + 0x32C)]
        placed, other = [], []
        for g in expected:
            found = [n for n in nodes if n.hash == word(chars, g + 0xC)]
            m = mounts[word(chars, g + 0x14)]
            good = len(found) == 1 and found[0].model == word(chars, g + 0x10) and found[0].parent.hash == word(chars, m + 0xC)
            placed.append(good and at_mount(found[0], m) < 1e-4)
            # The control: at each of the other mounts.
            other += [good and at_mount(found[0], o) < 1e-4 for o in mounts.values() if word(chars, o) != word(chars, m)]
        claims.check(all(placed) and len(placed) > 5, f"the gear: {sum(placed)} of {len(placed)} pieces, each once, of its model, under its mount's bone and as the mount says")
        claims.check(sum(other) <= 2, f"control, as another mount says: {sum(other)} of {len(other)}")
        extra = [n for n in nodes if n.model and n.parent and n.hash not in {word(chars, g + 0xC) for g in expected}]
        rifle = next(n for n in extra if n.parent.hash == HAND)
        claims.check(rifle.model == word(weapons, names[items[0]] + 0x1A0), "the weapon in the right hand is the first of the items")
        points = {word(weapons, p + 4): p for p in list_of(weapons, names[items[0]] + 0x1E0)}
        for item in items:
            if item not in attachment:
                continue
            model, number = word(weapons, attachment[item] + 0x19C), attachments.index(item)
            on = [n for n in rifle.children if n.model and n.model == model]
            if not on:
                claims.check(number not in points or not model, f"attachment {number} is not on it, and it has no point for it or the attachment no model")
                continue
            where = struct.unpack_from("<3f", weapons, points[number] + 8) if number in points else (99,) * 3
            claims.check(np.abs(on[0].matrix[3, :3] - where).max() < 1e-3, f"attachment {number} is at the weapon's point of that number")
        sidearm = [n for n in extra if n.model == word(weapons, names[items[1]] + 0x1A0)]
        holster = next((m for m in mounts.values() if sidearm and at_mount(sidearm[0], m) < 1e-4 and sidearm[0].parent.hash == word(chars, m + 0xC)), None)
        claims.check(len(sidearm) == 1 and holster is not None and sidearm[0].shown, "the second of the items hangs at a mount, and is shown")
        claims.check(sum(not n.shown and n.model != 0 for n in nodes) == 1, "one piece with a model is hidden: " + str([hex(n.hash) for n in nodes if not n.shown and n.model]))

        # The weapon's place by the clip that is played.
        clips = []
        for path in run.glob("AUX_*.ZDB"):
            for tag, e in every_entry(path.read_bytes()):
                if tag == "BONE":
                    for c in range(word(e, 0x10), word(e, 0x14), 0x60):
                        tracks = {word(e, t): t for t in range(word(e, c), word(e, c + 4), 16)}
                        if WEAPON_TRACK in tracks:
                            t = tracks[WEAPON_TRACK]
                            clips.append((np.array(struct.unpack_from("<3h", e, word(e, t + 4))) / 256, quaternion(struct.unpack_from("<4h", e, word(e, t + 8)))))
        near = [p for p, q in clips if np.abs(p - rifle.matrix[3, :3]).max() < 1e-3 and np.abs(q - rifle.matrix[:3, :3]).max() < 1e-3]
        claims.check(len(near) > 20, f"the weapon is in the hand as {len(near)} of {len(clips)} clips say")

        # The start: the game's own first position is below the script's, as it falls to the ground.
        script = next(run.glob("MOUNTAIN_SP/*_INS.ZDB")).read_bytes()
        found = {}
        for tag, e in every_entry(script):
            if tag == "ZANM":
                for symbols, objects, commands in scripts(e):
                    for number, operands in commands:
                        if number in (0x15, 0x16) and len(operands) >= 16:
                            first, *where = struct.unpack_from("<I3f", operands)
                            if first >> 16 < len(objects) and symbols[objects[first >> 16] >> 8 & 0xFF] == PLAYER:
                                found[number] = where
        x, _, z = found[0x15]
        here, yaw = game.position(psp), game.yaw(psp)
        game_yaw = np.remainder(found[0x16][1] + np.pi, 2 * np.pi)
        along = np.array([here[0] - x, here[2] - z])
        ahead = np.array([np.sin(game_yaw), np.cos(game_yaw)])
        # In the state the player has gone straight ahead from where the mission began.
        claims.check(abs(np.remainder(yaw - game_yaw + np.pi, 2 * np.pi) - np.pi) < 0.01 and abs(along @ np.array([ahead[1], -ahead[0]])) < 1,
                     f"the script's place and heading: the player is {along @ ahead:.2f} ahead of it, {abs(along @ np.array([ahead[1], -ahead[0]])):.2f} aside, turned by {np.degrees(yaw - game_yaw):.2f} degrees")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_outfit.py ISO STATES DIRECTORY")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
