"""What the watch_ui_* scripts share: the interface's draws of a frame, and where the movie libraries are in memory.

Takes the disc's files extracted, as the checkers in tools/re do. Compares numbers only.
"""
import collections
import functools
import pathlib
import struct
import sys
import zlib

from compare_pixels import ENQUEUE
from psp import USER_RAM, USER_RAM_SIZE, WORK
from watch_gameplay_common import Claims, stick, u32  # noqa: F401 for the scripts

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_zrdr import entries  # noqa: E402
from check_ui_movies import BUTTON, CLIP, Movie, library, meshes  # noqa: E402
from check_ui_text import font  # noqa: E402

STATES = WORK / "states"
PLAIN, TEXTURED, TRIANGLES, RECTANGLES = 0x180, 0x182, 3, 6
WORLD, VIEW, PROJECTION = 0x3A, 0x3C, 0x3E
# Opcodes of the PSP's graphics unit, as documented publicly.
VERTEX_ADDRESS, PRIM, BASE, JUMP, CALL, RETURN, END, VERTEX_TYPE = 1, 4, 0x10, 8, 0x0A, 0x0B, 0x0C, 0x12
TEXTURE_LOW, TEXTURE_HIGH, COLOR, ALPHA = 0xA0, 0xA8, 0x55, 0x58

Draw = collections.namedtuple("Draw", "prim count form vertices texture rgb alpha view projection state")


def frame(psp, wait=9_000):
    """The draws of the next display list."""
    psp.run_to(ENQUEUE)
    start = psp.register("a0")
    psp.run_for(wait)
    return list(walk(psp, start))


def walk(psp, start):
    pages = {}

    def read(at):
        page = at & 0x3FFFF000
        if page not in pages:
            pages[page] = psp.read(page, 0x1000)
        return struct.unpack_from("<I", pages[page], at & 0xFFF)[0]

    pc, base, stack, last = start, 0, [], collections.defaultdict(int)
    matrix, index = {WORLD: [0.0] * 12, VIEW: [0.0] * 12, PROJECTION: [0.0] * 16}, dict.fromkeys((WORLD, VIEW, PROJECTION), 0)
    for _ in range(400_000):
        command = read(pc)
        code, argument = command >> 24, command & 0xFFFFFF
        pc += 4
        if code == BASE:
            base = argument << 8 & 0x0F000000
        elif code == JUMP:
            pc = base | argument
        elif code == CALL:
            stack.append((pc, base))
            pc = base | argument
        elif code == RETURN and stack:
            pc, base = stack.pop()
        elif code == END:
            return
        elif code in matrix:
            index[code] = argument
        elif code - 1 in matrix:
            m = matrix[code - 1]
            m[index[code - 1] % len(m)] = struct.unpack("<f", struct.pack("<I", argument << 8))[0]
            index[code - 1] += 1
        elif code == VERTEX_ADDRESS:
            last["vertices"] = base | argument
        elif code == PRIM:
            yield Draw(argument >> 16 & 7, argument & 0xFFFF, last[VERTEX_TYPE], last["vertices"],
                       last[TEXTURE_LOW] | (last[TEXTURE_HIGH] >> 16 & 0xFF) << 24,
                       ((last[COLOR] & 255) << 16) | (last[COLOR] & 0xFF00) | last[COLOR] >> 16, last[ALPHA] & 255,
                       tuple(matrix[VIEW]), tuple(matrix[PROJECTION]), dict(last))
        last[code] = argument


def memory(psp):
    return b"".join(psp.read(USER_RAM + a, 0x100000) for a in range(0, USER_RAM_SIZE, 0x100000))


class Library:
    def __init__(self, path, entry):
        self.path, self.entry = path, entry
        self.head, self.at, self.textures, self.font_at, _ = library(entry)
        self.movies = [Movie(entry, at) for at in self.at]
        self.fonts = [font(entry, at) for at in self.font_at]
        self.base = self.known = None

    def find(self, ram):
        """Where it is loaded, by the strings of its movies. A few movies are in more than one library, so most must be there."""
        votes = collections.Counter()
        strings = [(m, m.strings) for m in self.movies if len(m.strings) >= 60]
        for movie, text in strings:
            inside = self.entry.index(text, movie.at)
            found = ram.find(text)
            while found >= 0:
                votes[found - inside] += 1
                found = ram.find(text, found + 1)
        best = votes.most_common(1)
        self.base = USER_RAM + best[0][0] if best and best[0][1] > max(1, len(strings) // 2) else None
        # A library of one movie cannot be told by vote: its first texture must be there too.
        if self.base is None and len(self.movies) == 1 and best:
            base, texture = best[0][0], self.textures[0]
            if base >= 0 and ram[base + texture + 0x30:base + texture + 0x430] == self.entry[texture + 0x30:texture + 0x430]:
                self.base = USER_RAM + base
        return self.base is not None

    @functools.cached_property
    def meshes(self):
        return [meshes(self.entry, m.mesh_at, m.mesh_end)[0] for m in self.movies]

    @property
    def surfaces_at(self):
        """Address of vertices: (movie number, mesh number, surface), where it is loaded now."""
        if self.known and self.known[0] == self.base:
            return self.known[1]
        out = {}
        for i, movie in enumerate(self.movies):
            for k, (_, found) in enumerate(self.meshes[i]):
                for surface in found:
                    out[self.base + movie.mesh_at + surface[2]] = (i, k, surface)
        self.known = self.base, out
        return out


def libraries(directory):
    out = []
    for path in sorted(pathlib.Path(directory).rglob("*")):
        if path.suffix.lower() == ".zdb":
            out += [Library(path, e) for _, e in entries(path.read_bytes(), b"FSHl")]
    return out


def loaded(psp, libs):
    ram = memory(psp)
    return [lib for lib in libs if lib.find(ram)]


def interface(draws):
    return [d for d in draws if d.form in (PLAIN, TEXTURED)]


def movies_drawn(draws, libs):
    """Hashes of the movies that the shapes of a frame are of, each time another is begun."""
    surfaces = {}
    for lib in libs:
        surfaces.update({at: lib.movies[i].hash for at, (i, _, _) in lib.surfaces_at.items()})
    out = []
    for d in interface(draws):
        if d.prim == TRIANGLES and d.vertices in surfaces and out[-1:] != [surfaces[d.vertices]]:
            out.append(surfaces[d.vertices])
    return out


def movie(name):
    return zlib.crc32(f"{name}.swf".encode())


def multiply(m, n):
    """n first, then m: a point of n's space into the space m leads to. (a, b, c, d, x, y)"""
    return (m[0] * n[0] + m[2] * n[1], m[1] * n[0] + m[3] * n[1], m[0] * n[2] + m[2] * n[3], m[1] * n[2] + m[3] * n[3],
            m[0] * n[4] + m[2] * n[5] + m[4], m[1] * n[4] + m[3] * n[5] + m[5])


def placements(film, timeline, matrix=(1, 0, 0, 1, 0, 0), color=(1, 1, 1, 1), depth=0):
    """(kind, index, matrix, color) of everything that any frame of a movie can show, nested ones with their parents'."""
    for _, keys in timeline.layers:
        for _, what, m, c, _, _ in keys:
            kind, index = film.dictionary[what]
            a, b, e, d, x, y = film.matrices[m]
            own = multiply(matrix, (a / 65536, b / 65536, e / 65536, d / 65536, x, y))
            tint = tuple(p * q / 256 for p, q in zip(color, film.colors[c]))
            yield kind, index, own, tint
            if kind in (CLIP, BUTTON) and depth < 8:
                inner = film.clips[index] if kind == CLIP else film.buttons[index][0]
                yield from placements(film, inner, own, tint, depth + 1)
