#!/usr/bin/env python3
"""usage: check_ui_movies.py DIRECTORY

Check every claim marked confirmed and static in docs/re/ui-movies.md on all FSHl entries of FTB2: the library, its
textures, fonts' places, movies with their timelines, button code and meshes. Wrong readings must fail. Prints counts
only, never a name or a text.
"""
import collections
import pathlib
import struct
import sys

from check_gameplay_zrdr import entries

TEXTURE_MARKER, NONE = 0x907554, 0xFFFF
HEADER, SPRITE, FILLER = 0x20, "HHH4hHII", 0xEE
SHAPE, FONT, TEXT, BUTTON, CLIP = 1, 3, 5, 6, 7
PUSH, GET_URL, SET_TARGET, GOTO_LABEL, GOTO_FRAME, WAIT_FRAME, GOTO_EXPRESSION, JUMP, IF = \
    0x96, 0x83, 0x8B, 0x8C, 0x81, 0x8A, 0x9F, 0x99, 0x9D
GET_URL2 = 0x9A
STRIDES = {0x180: 12, 0x182: 16}


class BadMovie(Exception):
    pass


class Reader:
    def __init__(self, data, start, end):
        if not 0 <= start <= end <= len(data):
            raise BadMovie("outside the entry")
        self.data, self.start, self.at, self.end = data, start, start, end

    def take(self, form):
        size = struct.calcsize("<" + form)
        if self.at + size > self.end:
            raise BadMovie("past the end")
        out = struct.unpack_from("<" + form, self.data, self.at)
        self.at += size
        return out

    def many(self, form, count):
        if count * struct.calcsize("<" + form) > self.end - self.at:
            raise BadMovie("a count does not fit")
        return [self.take(form) for _ in range(count)]

    def bytes(self, size):
        """With the zeros or rests up to the next multiple of 4 from the start."""
        if size > self.end - self.at:
            raise BadMovie("bytes past the end")
        out = self.data[self.at:self.at + size]
        self.at += size
        self.at = min(self.end, self.start + (self.at - self.start + 3) // 4 * 4)
        return out


class Timeline:
    """A clip, a button's four states or the movie itself."""

    def __init__(self, reader, head):
        self.frames, layers, coded, *self.box = head[:7]
        groups = reader.many("HHI", layers)
        self.layers = [(depth, reader.many("6H", count)) for depth, count, _ in groups]
        self.code = []
        for frame, count, _, label, unknown in reader.many("HHIHH", coded):
            sizes = reader.many("II", count)
            self.code.append((frame, label, unknown, [reader.bytes(size) for size, _ in sizes]))


class Movie:
    def __init__(self, entry, at, texts=36, clips=SPRITE):
        head = Reader(entry, at, len(entry)).take("8I")
        self.hash, self.size, _, _, first = head[:5]
        self.head = head
        if first > self.size or at + HEADER + self.size > len(entry):
            raise BadMovie("size")
        self.at, self.mesh_at, self.mesh_end = at, at + HEADER + first, at + HEADER + self.size
        r = self.reader = Reader(entry, at + HEADER, self.mesh_at)
        h = self.words = r.take("27I")
        self.version, self.rate, self.width, self.height = h[0] & 0xFFFF, h[0] >> 16, h[1] & 0xFFFF, h[1] >> 16
        self.dictionary = r.many("HH", h[2])
        shapes = r.many("HHI", h[4])
        self.layers = [r.many("IHH", count) for _, count, _ in shapes]
        self.shapes = [first for first, _, _ in shapes]
        self.fonts = r.many("10I", h[6])
        self.texts = r.many(f"{texts // 2}H", h[10])
        self.unused = h[8]
        self.buttons = []
        for _, _, count in r.many("III", h[12]):
            states = Timeline(r, r.take(SPRITE))
            heads = r.many("4I", count & 0xFFFF)
            self.buttons.append((states, [(head[2], r.bytes(head[0])) for head in heads]))
        self.clips = [Timeline(r, head) for head in r.many(clips, h[14])]
        self.main = Timeline(r, r.take(SPRITE))
        self.matrices = r.many("4i2h", h[17] & 0xFFFF)
        self.colors = r.many("4h", h[19] & 0xFFFF)
        self.strings = r.bytes(h[21] & 0xFFFF)
        self.hashes = [x for x, in r.many("I", h[26] & 0xFFFF)]

    def counts(self):
        h = self.words
        return {0: 1, SHAPE: h[4], FONT: h[6], 4: h[8], TEXT: h[10], BUTTON: h[12], CLIP: h[14]}

    def timelines(self):
        return [self.main] + self.clips + [b[0] for b in self.buttons]

    def codes(self):
        return [c for t in self.timelines() for *_, codes in t.code for c in codes] + [c for _, a in self.buttons for _, c in a]

    def is_string(self, at):
        return at < len(self.strings) and (at == 0 or self.strings[at - 1] == 0)


def instructions(code):
    """(offset, opcode, operands, offset after it)."""
    at, operands = 0, {GET_URL: "II", SET_TARGET: "I", GOTO_LABEL: "I", GOTO_FRAME: "H", GOTO_EXPRESSION: "B", GET_URL2: "B",
                       JUMP: "h", IF: "h"}
    while at < len(code):
        start, op = at, code[at]
        at += 1
        if op == PUSH:
            if at >= len(code) or code[at] not in (0, 1):
                raise BadMovie("push type")
            form = "<BI" if code[at] == 0 else "<Bf"
        elif op < 0x80:
            form = "<"
        elif op in operands:
            form = "<" + operands[op]
        else:
            raise BadMovie(f"opcode {op:02X}")
        if at + struct.calcsize(form) > len(code):
            raise BadMovie("operands")
        values = struct.unpack_from(form, code, at)
        at += struct.calcsize(form)
        yield start, op, values, at


def meshes(entry, at, end):
    """(id, surfaces) of each, and the spans of bytes they use. A surface: primitive, vertex type, vertices, count, texture, color."""
    size = end - at

    def words(offset, count):
        if offset % 4 or count > size or offset + 4 * count > size:
            raise BadMovie("mesh data outside")
        return struct.unpack_from(f"<{count}I", entry, at + offset)

    version, count, table, _ = words(0, 4)
    spans, out = [(0, 16 + 4 * count)], []
    if (version, table) != (3, 16):
        raise BadMovie("mesh head")
    for offset in words(table, count):
        name, surfaces, where, _ = words(offset, 4)
        spans.append((offset, 16 + 4 * surfaces))
        found = []
        for surface in words(where, surfaces):
            prim, form, vertices, number, texture, color = words(surface, 6)
            if form not in STRIDES or vertices + STRIDES[form] * number > size:
                raise BadMovie("vertices")
            spans += [(surface, 24), (vertices, STRIDES[form] * number)]
            found.append((prim, form, vertices, number, texture, color))
        out.append((name, found))
    return out, spans


def library(entry):
    reader = Reader(entry, 0, len(entry))
    head = reader.take("10I")
    lists = []
    for count, at in ((head[2], head[3]), (head[4], head[5]), (head[7], head[6]), (2 * head[9], head[8])):
        lists.append([x for x, in Reader(entry, at, len(entry)).many("I", count)] if count else [])
    return head, *lists


def main():
    seen, bad, wrong, total, told = (collections.Counter() for _ in range(5))

    def claim(ok, what, n=1):
        seen[what] += n
        bad[what] += 0 if ok else n

    for path in sorted(pathlib.Path(sys.argv[1]).rglob("*")):
        if path.suffix.lower() != ".zdb":
            continue
        for _, entry in entries(path.read_bytes(), b"FSHl"):
            head, movies, textures, fonts, _ = library(entry)
            claim(head[0] + head[1] == len(entry) and not any(entry[head[1]:]), "word 0 bytes of zeros end the entry, after word 4 bytes")
            claim(head[5] == 0x28, "the list of textures is at 28")
            for at in textures:
                form, = struct.unpack_from("<I", entry, at + 0x10)
                claim(struct.unpack_from("<I", entry, at)[0] == TEXTURE_MARKER and struct.unpack_from("<I", entry, at + 0xC)[0] == 0x30, "a texture is a record as in textures.md")
                total["textures", form, entry[at + 0x26], entry[at + 0x27]] += 1
            for at in movies:
                total["movies"] += 1
                for what, arguments in (("texts of 32 bytes", {"texts": 32}), ("clips of 20 bytes", {"clips": "HHH3hII"})):
                    try:
                        left = (m := Movie(entry, at, **arguments)).reader
                        wrong[what] += 0 <= left.end - left.at < 16 and bool(m.texts and m.clips)
                    except (BadMovie, struct.error):
                        wrong[what] += 0
                try:
                    movie = Movie(entry, at)
                    shapes, spans = meshes(entry, movie.mesh_at, movie.mesh_end)
                except (BadMovie, struct.error) as error:
                    claim(False, f"a movie parses ({error})")
                    continue
                claim(0 <= movie.reader.end - movie.reader.at < 16, "a movie parses and ends within the 16-byte step before its meshes")
                claim(movie.version == 4 and (movie.width, movie.height) == (9600, 5440), "version 4, stage 9600 by 5440")
                claim(movie.head[2] == movie.head[3] == at + HEADER and movie.head[5] == movie.size << 8 and movie.head[6:] == (0, 0), "a movie's head")
                told["rate", movie.rate / 256] += 1
                counts = movie.counts()
                claim(movie.unused == 0, "there are none of kind 4")
                claim(all(kind in counts and index < counts[kind] for kind, index in movie.dictionary), "the dictionary names only things there are")
                for kind in (SHAPE, TEXT, BUTTON, CLIP):
                    claim(sorted(i for k, i in movie.dictionary if k == kind) == list(range(counts[kind])), "and names each of them once")
                claim(movie.shapes == list(range(1, len(movie.shapes) + 1)) and len(shapes) == len(movie.shapes) + 1, "shape number n is mesh n + 1")
                for first, layers in zip(movie.shapes, movie.layers):
                    # Each layer has one surface or more.
                    colors = iter(surface[5] for surface in shapes[first][1])
                    claim(all(color in colors for color, *_ in layers), "a shape's layers are among its surfaces, in order, by color")
                    claim({color for color, *_ in layers} == {s[5] for s in shapes[first][1]}, "and its surfaces have no other color")
                    claim(all(bitmap == NONE and not z for _, bitmap, z in layers), "a layer names no bitmap")
                for number, (_, surfaces) in enumerate(shapes):
                    for prim, form, vertices, n, texture, color in surfaces:
                        claim(prim == (6 if number == 0 else 3) and n % (2 if number == 0 else 3) == 0, "surfaces are triangles, mesh 0 is rectangles")
                        claim((texture == 0xFFFFFFFF) == (form == 0x180) and (texture == 0xFFFFFFFF or texture < len(textures)), "a surface has texture coordinates and one of the library's textures, or neither")
                        total["surfaces", hex(form)] += 1
                        for k in range(n):
                            z = struct.unpack_from("<f", entry, movie.mesh_at + vertices + STRIDES[form] * (k + 1) - 4)[0]
                            claim(z == 0, "z is 0")
                spans.sort()
                claim(all(a + n <= b for (a, n), (b, _) in zip(spans, spans[1:])), "nothing in the meshes overlaps")
                claim(0 <= movie.mesh_end - movie.mesh_at - max(a + n for a, n in spans) < 16, "and they end where the movie does")
                kinds = collections.Counter()
                for timeline in movie.timelines():
                    claim([d for d, _ in timeline.layers] == sorted({d for d, _ in timeline.layers}), "depths ascend")
                    for _, keys in timeline.layers:
                        frames = [k[0] for k in keys]
                        claim(frames == sorted(set(frames)) and all(f < timeline.frames for f in frames), "frames of a depth ascend and are of the timeline")
                        for _, what, matrix, color, name, unknown in keys:
                            claim(what < len(movie.dictionary) and matrix < len(movie.matrices) and color < len(movie.colors), "a key names a thing, a matrix and a color")
                            claim(name == NONE or movie.is_string(name), "a key's name is a string or none")
                            claim(unknown == 0, "word A of a key is 0")
                            kinds[movie.dictionary[what][0] if what < len(movie.dictionary) else None] += 1
                    for frame, label, unknown, _ in timeline.code:
                        claim(frame < timeline.frames and (label == NONE or movie.is_string(label)) and unknown == 0, "code is of a frame, with a label or none")
                for kind, n in kinds.items():
                    total["keys of kind", kind] += n
                claim(all(b[0].frames == 4 for b in movie.buttons), "a button has four states")
                claim(all(c and not c & (c - 1) for _, a in movie.buttons for c, _ in a), "a button's condition is one bit")
                for _, a in movie.buttons:
                    for c, _ in a:
                        told["condition", hex(c)] += 1
                for text in movie.texts:
                    claim(text[1] == 0 and text[9:12] == (0, 0, 0) and text[13] == text[14] == 0xFFD8, "constant words of a text")
                    claim(text[0] == NONE or movie.is_string(text[0]), "a text's variable is a string or none")
                    claim((text[2], text[3]) == (NONE, 0) or (text[2] == 0 and 1 <= text[3] <= len(movie.hashes)) or (text[3] == 0 and movie.is_string(text[2])),
                          "a text starts empty, or with a hash of the movie's list from 1, or with a string")
                    claim(text[4] < len(fonts), "a text's font is one of the library's")
                    told["text flags", hex(text[17])] += 1
                    size = struct.unpack_from("<I", entry, struct.unpack_from("<I", entry, fonts[text[4]] + 4)[0] + 16)[0] & 0xFFFF if text[4] < len(fonts) else None
                    claim(size in (0, text[5]), "a text's size is its font's, or the font is scalable")
                for code in movie.codes():
                    try:
                        found = list(instructions(code))
                    except BadMovie:
                        claim(False, "code parses to its end")
                        continue
                    claim(True, "code parses to its end")
                    starts = {s for s, *_ in found}
                    claim(found[-1][1] == 0 and sum(op == 0 for _, op, *_ in found) == 1, "and has one end, its last")
                    for _, op, values, after in found:
                        told["opcode", hex(op)] += 1
                        if op in (JUMP, IF):
                            claim(after + values[0] in starts, "jumps lead to instructions")
                            wrong["jumps counted from the instruction's start"] += after - 3 + values[0] in starts
                            total["jumps"] += 1
                        elif op == PUSH and values[0] == 0:
                            low, high = values[1] & 0xFFFF, values[1] >> 16
                            claim((high == 0 and movie.is_string(low)) or (low == 0 and 1 <= high <= len(movie.hashes)), "a pushed string is one of the movie's or a hash from 1")
                        elif op in (GET_URL, SET_TARGET, GOTO_LABEL):
                            claim(all(movie.is_string(v) for v in values), "names in code are strings")
    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    for what, n in wrong.items():
        limit = total["jumps"] // 2 if "jumps" in what else total["movies"] // 10
        bad["control"] += n > limit
        print(f"  {'BAD' if n > limit else 'ok '} control, {what}: {n}")
    for what, n in sorted(total.items(), key=str) + sorted(told.items(), key=str):
        print(f"  reported: {what}: {n}")
    return 1 if sum(bad.values()) or not seen else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_ui_movies.py DIRECTORY")
    sys.exit(main())
