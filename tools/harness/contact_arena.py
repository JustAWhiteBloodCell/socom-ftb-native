"""Test walls in the running game: takes polygons of the level that are far from the player and puts them where they are wanted.

For the first mission's level and the state that watch_gameplay_state.py makes. The player stands on flat ground and looks
along AHEAD. Heights are over that ground.
"""
import pathlib
import struct
import sys

import numpy as np

import watch_gameplay_common as game
import watch_gameplay_collision as collision

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_collision import entries, normal, word, words  # noqa: E402

GROUND = np.array([-275.0905, -23.93, 5.4385])  # under the player
FEET = -23.918
AHEAD, RIGHT, UP = np.array([0.5 ** 0.5, 0, 0.5 ** 0.5]), np.array([-0.5 ** 0.5, 0, 0.5 ** 0.5]), np.array([0, 1.0, 0])
UNDER_PLAYER = 0x4695E0
FAR = 900.0


def steep(ny):
    """How far up for one along, of a face whose normal's y is that."""
    return (1 - ny * ny) ** 0.5 / ny


def face(distance=25.0, turned=0.0, ny=0.0, low=-40.0, high=300.0, triangle=False):
    """(corners, horizontal direction it faces) of a face that meets the ground so far ahead of the player. Negative ny leans over."""
    a = np.radians(turned)
    n = -AHEAD * np.cos(a) + RIGHT * np.sin(a)
    side, foot = np.array([n[2], 0, -n[0]]), GROUND + AHEAD * distance
    rise = UP - n * (ny / (1 - ny * ny) ** 0.5)
    if triangle:
        return [foot - side * 600 + rise * low, foot + side * 600 + rise * low, foot + rise * 900], n
    return [foot - side * 150 + rise * low, foot + side * 150 + rise * low, foot + side * 150 + rise * high, foot - side * 150 + rise * high], n


def floor(distance, height):
    """Flat, from so far ahead on."""
    side, foot = np.array([-AHEAD[2], 0, AHEAD[0]]), GROUND + AHEAD * distance + UP * height
    corners = [foot - side * 600, foot + side * 600, foot + AHEAD * 900]
    return corners if normal([tuple(c) for c in corners])[1] > 0 else corners[::-1]


def polygons_text(things):
    """As sim_run reads them."""
    return "".join(" ".join([str(len(c))] + [f"{v:.5f}" for p in c for v in p]) + "\n" for c in things)


class Arena:
    def __init__(self, psp, level, base):
        """level: the .ZDB file of the level, base: where its ISLE entry is in memory."""
        self.psp, self.base = psp, base
        self.entry = next(entry for tag, _, entry in entries(pathlib.Path(level).read_bytes()) if tag == "ISLE")
        world = collision.World(self.entry)
        self.node = next(p[4] for p in world.polygons if p[0] == UNDER_PLAYER)
        own = [p for p in world.polygons if p[4] == self.node and not p[5] and p[0] != UNDER_PLAYER]
        self.quads = [p for p in own if len(p[3]) == 4]
        self.triangles = [p for p in own if len(p[3]) == 3 and max(abs(collision.center(p[3])[0] + 260), abs(collision.center(p[3])[2])) > 60]

    def build(self, things):
        # The polygons of a node are in groups with boxes after the list, each a count and six floats.
        box = struct.pack("<6f", -FAR, -FAR, -FAR, FAR, FAR, FAR)
        first = words(self.entry, self.node + 0x60)[0]
        for at in range(word(self.entry, self.node + 0x64), first - 27, 28):
            self.psp.write(self.base + at + 4, box)
        self.psp.write(self.base + self.node + 0xB4, box)
        quads, triangles = iter(self.quads), iter(self.triangles)
        for corners in things:
            polygon = next(quads) if len(corners) == 4 else next(triangles)
            at = self.base + word(self.entry, polygon[0] + 0x14)
            for k, corner in enumerate(corners):
                self.psp.write(at + 16 * k, struct.pack("<3f", *(float(v) for v in corner)))
            self.psp.write(self.base + polygon[0] + 0xC, struct.pack("<I", polygon[1] & ~0xFC00 | 12 << 10))

    def walk(self, state, things, seconds=1.1, stick=(0, 1), aside=False, at=None):
        """Rows of time, x, y, z, velocity to the right and back, move state, frame time, yaw."""
        psp = self.psp
        game.buttons(psp, ltrigger=aside)
        game.start(psp, state, 250_000)
        self.build(things)
        if at is not None:
            psp.write(game.POSITION, struct.pack("<3f", *(float(v) for v in at)))
        rows, now = [], 0.0
        game.stick(psp, *stick)
        while now < seconds:
            game.next_player_step(psp)
            frame, v = game.f32(psp, game.FRAME_TIME), game.vector(psp, game.LOCAL_VELOCITY)
            now += frame
            rows.append((now, *game.position(psp), v[0], v[2], psp.read(game.MOVE_STATE, 1)[0] & 31, frame, game.yaw(psp)))
        return np.array(rows)


def apart(rows, n, distance=25.0):
    """How far in front of a face's foot, along it, and how high the feet are, in every row."""
    away = rows[:, 1:4] - (GROUND + AHEAD * distance)
    return away @ n, away @ np.array([n[2], 0, -n[0]]), rows[:, 2] - GROUND[1]
