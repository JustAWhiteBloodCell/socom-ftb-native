"""What refers to what on the FTB2 disc, for check_unused.py: the 32-bit words of every entry, the names that the strings on the
disc can stand for, and what a picture of the game's memory adds, as hashes that the program's code or data holds.

A reference here is a hash or a name that is there. That something is there does not show that it is ever used.
"""
import array
import collections
import pathlib
import re
import struct
import zlib

NO_DATA, NO_TEXT = "DEP_", ("ASST", "ISLE", "BONE", "FONT")
TEXT = re.compile(rb"[\x20-\x7e]{3,}")
WORD = re.compile(r"[A-Za-z0-9_.]+")
# Where the program is in memory, as seen from its string for the file with everything global. Its strings and constants are in
# the second range, its code in both.
MARK, MARK_AT, CODE, DATA = b"RUN\\GLOBAL.ZDB\0", 0x491928, (0x4000, 0x4B0000), (0x480000, 0x4B0000)
TABLES = (0x480000, 0x4F0000)
LUI, ORI, ADDIU = 0x0F, 0x0D, 0x09
NEAR = 16  # how far the second half of a constant may be


def crc(text):
    return zlib.crc32(text.encode("latin1"))


def entries(data):
    """(name, type, bytes) of every entry of a container."""
    base, count = struct.unpack_from("<I", data, 0x10)[0], struct.unpack_from("<I", data, 0xC4)[0]
    for i in range(count):
        at = 0xC8 + 0x58 * i
        offset, size = struct.unpack_from("<2I", data, at + 72)
        tag = data[at + 64:at + 68].decode("latin1")
        yield data[at:at + 64].split(b"\0")[0].decode("latin1"), tag, b"" if tag == NO_DATA else data[base + offset:base + offset + size]


def words(entry):
    out = array.array("I")
    out.frombytes(bytes(entry[:len(entry) // 4 * 4]))
    return out


def spellings(text):
    """What a string can name: itself, its words, those without an ending or a prefix, in three cases."""
    found = {text, "." + text}
    for word in WORD.findall(text):
        for piece in (word, word.split(".")[0]):
            if len(piece) > 1:
                found.add(piece)
                if "_" in piece:
                    found.add(piece.split("_", 1)[1])
    return {case for f in found for case in (f, f.lower(), f.upper())}


def movie_names(text):
    """Hashes of the movies that a string can name."""
    found = {w for w in re.findall(r"[A-Za-z0-9_]+", text)}
    found |= {w.split("_", 1)[1] for w in found if "_" in w}
    return {crc(case + ".swf") for w in found for case in (w, w.lower())}


def constants(code):
    """The 32-bit numbers that MIPS code puts together from two halves."""
    out, n = set(), len(code) // 4
    w = struct.unpack_from(f"<{n}I", code)
    for i, first in enumerate(w):
        if first >> 21 != LUI << 5:
            continue
        register, high = first >> 16 & 31, (first & 0xFFFF) << 16
        for second in w[i + 1:i + NEAR]:
            op, source, target, low = second >> 26, second >> 21 & 31, second >> 16 & 31, second & 0xFFFF
            if op in (ORI, ADDIU) and source == register:
                out.add(high | low if op == ORI else (high + low - (low >> 15 << 16)) & 0xFFFFFFFF)
                if target == register:
                    break
            elif op == LUI and target == register:
                break
    return out


class Program:
    """What the running game's program holds, from a picture of memory: raw, or a decompressed save state of PPSSPP."""

    def __init__(self, image):
        starts = [m.start() - MARK_AT for m in re.finditer(re.escape(MARK), image)]
        starts = [s for s in starts if s >= 0 and s + CODE[1] <= len(image)]
        if not starts:
            raise ValueError("the program was not found in the picture of memory")
        base = starts[0]
        self.image = image
        data = image[base + DATA[0]:base + DATA[1]]
        self.texts = [m.group().decode("latin1") for m in TEXT.finditer(data)]
        self.hashes = constants(image[base + CODE[0]:base + CODE[1]]) | set(words(image[base + TABLES[0]:base + TABLES[1]]))
        self.names = {crc(s) for t in self.texts for s in spellings(t)}
        self.movies = set().union(*(movie_names(t) for t in self.texts))

    def has(self, number):
        return number in self.hashes or number in self.names


class Disc:
    """The containers of a disc, each different entry once."""

    def __init__(self, root):
        self.run = next(p for p in pathlib.Path(root).rglob("*") if p.name.upper() == "RUN")
        self.all = []      # (file, entry name, type, bytes)
        self.unique = []   # the same, without copies
        seen = set()
        self.texts = collections.defaultdict(set)  # string: types of entries
        self.depends = set()
        for path in sorted(p for p in self.run.rglob("*") if p.suffix.lower() == ".zdb"):
            file = str(path.relative_to(self.run)).upper()
            for name, tag, data in entries(path.read_bytes()):
                self.all.append((file, name, tag, data))
                if tag == NO_DATA:
                    self.depends.add(name.upper().replace("\\", "/").replace("//", "/"))
                elif (tag, zlib.crc32(data)) not in seen:
                    seen.add((tag, zlib.crc32(data)))
                    self.unique.append((file, name, tag, data))
                    if tag not in NO_TEXT:
                        for m in TEXT.finditer(data):
                            self.texts[m.group().decode("latin1")].add(tag)

    def of(self, tag):
        return [(file, data) for file, _, t, data in self.unique if t == tag]

    def first(self, tag):
        return self.of(tag)[0][1]

    def names(self, *without):
        """Hashes that the strings of entries of all other types can stand for."""
        return {crc(s) for text, tags in self.texts.items() if tags - set(without) for s in spellings(text)}

    def where(self, wanted, *without):
        """{hash: types of entries with a word that is it}"""
        out = collections.defaultdict(set)
        wanted = set(wanted)
        for _, _, tag, data in self.unique:
            if tag not in without:
                for h in wanted.intersection(words(data)):
                    out[h].add(tag)
        return out
