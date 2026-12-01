#!/usr/bin/env python3
"""usage: check_unused.py DIRECTORY [--memory FILE] [--list]

Check every claim marked confirmed and static in docs/re/unused.md on an extracted FTB2 disc. FILE is a picture of the running
game's memory, for what only the program refers to: raw, or a decompressed PPSSPP save state. Without one, claims about the
program are left out, and said to be. --list prints the finds by file, number and hash, never a text.
"""
import collections
import pathlib
import struct
import sys
import zlib

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
import check_gameplay_missions as missions  # noqa: E402
import check_gameplay_script as scripts  # noqa: E402
import check_ui_movies as movies  # noqa: E402
from check_animations import clips  # noqa: E402
from check_animsets import uses  # noqa: E402
from check_characters import list_of, word  # noqa: E402
from check_people import Mission  # noqa: E402
from check_sound_list import archive, bank_names  # noqa: E402
from check_story import conditions, name_of, own_symbols  # noqa: E402
from check_unused_refs import Disc, Program, movie_names, words  # noqa: E402

WORLD, WORLDS_AT, PLACE = 0x8C, 0x20, 0x5C  # bytes of the records of the list of worlds, and of games in them
MODELS = ("ASST", "ISLE")
VALVE, SELF_STARTING, OF_NODES = 0x63, 1, 3
TESTS, CHANGES = (1, 2, 3, 4, 5, 6, 8), (0xB, 0xC, 0xD, 0xE, 0xF)
LOAD, UNLOAD = 0x46, 0x47
CHOICE, PLAIN = 0x913840, (0x912A28, 0x913148, 0x9130A0)


class Report:
    def __init__(self, program, listing):
        self.program, self.listing, self.failed, self.skipped = program, listing, 0, 0

    def equal(self, what, found, expected):
        ok = found == expected
        self.failed += not ok
        print(f"  {'ok ' if ok else 'BAD'} {what}: {found}" + ("" if ok else f", not {expected}"))

    def program_equal(self, what, found, expected):
        if self.program is None:
            self.skipped += 1
            print(f"  --  {what}: needs --memory")
        else:
            self.equal(what, found(), expected)

    def show(self, title, rows):
        if self.listing:
            for row in rows:
                print(f"      {title}: {row}")


def text_at(data, at, size=0x40):
    return data[at:at + size].split(b"\0")[0].decode("latin1")


def world_list(entry):
    """({hash: directory}, [directory or None, file] of each game), of the list of worlds."""
    begin, end = struct.unpack_from("<2I", entry, 0x10)
    directories, number = {}, {}
    for at in range(begin, end, WORLD):
        path = text_at(entry, at + 0x48).upper().replace("RUN\\", "").strip("\\")
        directories[word(entry, at)] = path
        number[word(entry, at + 0x88) & 0xFFFF] = path
    begin, end = struct.unpack_from("<2I", entry, end)
    games = []
    for at in range(begin, end, PLACE):
        games.append((number.get(word(entry, at + 0x54) >> 16), text_at(entry, at + 0x44, 0x10).upper(), word(entry, at)))
    return directories, games


def files(disc, r):
    print("files")
    everything = {str(p.relative_to(disc.run)).upper(): p for p in disc.run.rglob("*") if p.is_file()}
    directories, games = world_list(disc.first("MSNl"))
    r.equal("worlds in the list, and those without a directory",
            (len(directories), sum(not any(f.startswith(d + "/") for f in everything) for d in directories.values())), (52, 23))
    r.equal("different directories that are not there", len({d for d in directories.values() if not any(f.startswith(d + "/") for f in everything)}), 19)
    r.show("no directory", sorted({d for d in directories.values() if not any(f.startswith(d + "/") for f in everything)}))
    missing = [(d, f) for d, f, _ in games if f"{d}/{f}" not in everything]
    r.equal("games in the list, and those without a file", (len(games), len(missing)), (174, 35))
    r.show("no file", missing)
    listed = {f"{d}/{f}" for d, f, _ in games}
    tags = [f for f in everything if f.endswith(("/TAG.ZDB", "TAG.ZDB")) and "/VCOMMON" not in f]
    r.equal("files of the tag game, in so many directories, none in the list", (len(tags), len({f.split("/")[0] for f in tags}), len(listed & set(tags))), (12, 12, 0))
    rules = {f for f, _, tag, data in disc.all if f in tags and tag == "ZRDR" and b"rules_freezetag" in data and b"FREEZETAG" in data}
    others = sum(b"FREEZETAG" in data for f, _, _, data in disc.all if f not in tags)
    r.equal("of those, with the rules and the name of freeze tag, and other files with the name", (len(rules), others), (12, 0))
    r.program_equal("strings of the program with that name", lambda: sum("FREEZETAG" in t for t in r.program.texts), 0)
    copies = [(d, f) for d, f, _ in games if f == "DYNAMIC.ZDB"]
    r.equal("games in DYNAMIC.ZDB, and different such files", (len(copies), len(set(copies))), (26, 13))
    texts = "\n".join(disc.texts).upper()
    banks = {text_at(d, 0x14 + 28 * i, 16).upper() for _, d in disc.of("BANK") for i in range(word(d, 0x10))}
    r.equal("banks that missions name, and those without a file", (len(banks), sum(f"SOUNDS/{b}.BNK" not in everything for b in banks)), (31, 1))
    unnamed = []
    for f, p in everything.items():
        if f in listed or f in disc.depends or any(d.endswith("/" + p.name.upper()) and d.split("/")[0] == f.split("/")[0] for d in disc.depends):
            continue
        # The file with the models of a game's people goes with the game.
        game = f.replace("VCOMMON_", "")
        if p.name.upper() in texts or (p.suffix.upper() == ".BNK" and p.stem.upper() in banks) or game != f and game in everything:
            continue
        unnamed.append(f)
    r.equal("files that nothing on the disc names", len(unnamed), 52)
    r.show("not named", sorted(unnamed))

    def left():
        program = "\n".join(r.program.texts).upper()
        stays = [f for f in unnamed if f.split("/")[-1] not in program]
        # Two-letter choices of the program are banks with a letter after the name that missions give without a file.
        stays = sorted(f for f in stays if not (f.startswith("SOUNDS/P1A_") and len(f) == len("SOUNDS/P1A_B.BNK")))
        r.show("not named by the program either", stays)
        return collections.Counter(("TAG" if f.endswith("TAG.ZDB") else f.split("/")[0] if f.startswith(("RAW", "SOUNDS")) else f) for f in stays)

    r.program_equal("of those, not in the program", left,
                    collections.Counter({"TAG": 12, "RAW": 7, "SOUNDS": 9, "COMMERCE_BETA_14.CER": 1, "AIRPORT_SP/Z3A_C02.ZDB": 1, "AUX_SOUN.ZDB": 1}))
    loads = collections.Counter()
    for file, e in disc.of("ZANM"):
        for a in scripts.animations(e):
            for b, size in scripts.blocks(e, a):
                for at, op, n in conditions(e, b + scripts.BLOCK_HEADER, b + size):
                    if op in (LOAD, UNLOAD):
                        name = next((t for t in (x.decode("latin1") for x in e[at:at + 4 * n].split(b"\0")) if "RUN" in t), "").replace("\\", "/")
                        loads[name[name.find("RUN") + 4:].lstrip("/").upper()] += 1
    r.equal("files that scripts load, and those that are not there", (len(loads), sorted(f for f in loads if f not in everything)), (9, [
        "HEROIN_COMPLEX_SP/Z2B_C01.ZDB", "HEROIN_COMPLEX_SP/Z2B_C02.ZDB", "HEROIN_COMPLEX_SP/Z2B_C03.ZDB", "MOTION_Q.ZDB", "MOTION_V.ZDB",
        "MOUNTAIN_SP/Z1A_C01.ZDB", "MOUNTAIN_SP/Z1A_C02.ZDB", "MOUNTAIN_SP/Z1A_C03.ZDB"]))
    raw = {p.name.upper(): p.read_bytes() for f, p in everything.items() if f.startswith("RAW/")}
    r.equal("RAW: files of 640 pixels of 4 bytes a row, by rows", collections.Counter(len(d) // 2560 for d in raw.values() if not len(d) % 2560), {448: 2, 128: 5})
    r.equal("RAW: the fourth byte of every pixel is 0 in", sum(not any(d[3::4]) for d in raw.values()), 7)
    r.equal("banks that are again, byte for byte, in an archive", banks_again(everything), 41)
    archives = {f: p.stat().st_size for f, p in everything.items() if f.startswith("SOUNDS/VAGS_")}
    r.equal("archives for other languages, 4096 bytes with nothing in them", sum(s == 4096 for s in archives.values()), 6)


def banks_again(everything):
    path = everything["SOUNDS/BNKSTORE.ZAR"]
    data = path.read_bytes()
    count, size, pointer = struct.unpack_from("<3I", data, 4)
    table, same = 0x64 + size, 0
    base = (table + 16 * count + 0x7FF) // 0x800 * 0x800
    for i in range(1, count):
        name, offset, length, _ = struct.unpack_from("<4I", data, table + 16 * i)
        name = data[0x64 + name - pointer:data.index(b"\0", 0x64 + name - pointer)].decode("latin1").upper()
        other = everything.get(f"SOUNDS/{name}.BNK")
        same += bool(other) and other.read_bytes() == data[base + offset:base + offset + length]
    return same


def names(disc, r):
    """What nothing but itself has the hash of: texts, models, textures, scripts and variables."""
    print("names")
    locz = disc.first("LOCZ")
    texts = {word(locz, word(locz, 0x28) + 8 * i) for i in range(word(locz, 0x34) // 8)}
    textures, objects = collections.defaultdict(set), collections.defaultdict(set)
    for file, data in [x for tag in MODELS for x in disc.of(tag)]:
        for part in struct.unpack_from(f"<{word(data, 0)}I", data, 8):
            for record in list_of(data, part + 0x38):
                textures[word(data, record + 8)].add(file)
            listed = list_of(data, part + 0x18)
            for at in listed:
                # The last one of a level's list is the level.
                child = list_of(data, at + 0x50)
                if not (at == listed[-1] and len(child) == 1 and word(data, child[0] + 4) == word(data, part)):
                    objects[word(data, at + 4)].add(file)
    users, modes, code = collections.defaultdict(set), collections.defaultdict(set), collections.Counter()
    tested, changed, listed_variables = set(), set(), set()
    for file, e in disc.of("VALV"):
        listed_variables |= {word(e, i) for i in range(0, len(e) - 7, 8)}
    for file, e in disc.of("ZANM"):
        for a in scripts.animations(e):
            name, own = name_of(e, a), own_symbols(e, a)
            modes[name].add(word(e, a + 4) & 15)
            code[name] += 1
            for symbol in own:
                if symbol != name:
                    users[symbol].add((file, name))
            for b, size in scripts.blocks(e, a):
                for at, op, _ in conditions(e, b + scripts.BLOCK_HEADER, b + size):
                    if op == VALVE:
                        symbol, value, kind = struct.unpack_from("<3I", e, at + 4)
                        how, second = kind & 0xFF, kind >> 8 & 0xFF
                        if second != 3 and symbol < len(own):
                            (tested if how in TESTS else changed if how in CHANGES else set()).add(own[symbol])
                        if second == 0x1A and value < len(own):
                            tested.add(own[value])
    variables = tested | changed | listed_variables
    wanted = texts | set(textures) | set(objects) | set(modes) | variables
    everywhere = disc.where(wanted)  # clips name scripts too
    said, plain = disc.names("LOCZ"), disc.names("LOCZ", "ZANM")

    def unnamed(hashes, without, strings):
        return {h for h in hashes if not everywhere[h] - set(without) and h not in strings}

    def unknown(found):
        return {h for h in found if not r.program.has(h)}

    # Texts. A movie's list has many that none of its code or fields asks for.
    dead = unnamed(texts, ("LOCZ",), said)
    r.equal("texts, and those whose hash and name are nowhere else on the disc", (len(texts), len(dead)), (3956, 1188))
    r.program_equal("of those, not in the program", lambda: len(unknown(dead)), 654)
    r.program_equal("control: the same for hashes that are changed by one bit", lambda: len({h for h in dead if r.program.has(h ^ 0x10000)}), 1)

    # Textures. Those that blocks draw have their hash there, besides their own records.
    drawn = collections.Counter()
    for file, data in [x for tag in MODELS for x in disc.of(tag)]:
        for h in words(data):
            if h in textures:
                drawn[h] += 1
        for part in struct.unpack_from(f"<{word(data, 0)}I", data, 8):
            for record in list_of(data, part + 0x38):
                drawn[word(data, record + 8)] -= 1
    undrawn = {h for h in unnamed(textures, MODELS, plain) if not drawn[h]}
    r.equal("textures of models, and those that nothing on the disc draws or names", (len(textures), len(undrawn)), (2029, 67))
    r.program_equal("of those, not in the program", lambda: len(unknown(undrawn)), 44)
    if r.program:
        undrawn = unknown(undrawn)
        by = collections.Counter(f for h in undrawn for f in textures[h])
        r.equal("of those in the first mission's level, in GLOBAL and in KEYSTONE", (by["MOUNTAIN_SP/ISLAND_M.ZDB"], by["GLOBAL.ZDB"], by["KEYSTONE.ZDB"]), (10, 4, 5))
        r.show("texture", sorted(f"{h:08X} {sorted(textures[h])}" for h in undrawn))

    # Models: an object of the list is placed by another that is an instance of it, or named by its hash.
    instances = set()
    for file, data in [x for tag in MODELS for x in disc.of(tag)]:
        for part in struct.unpack_from(f"<{word(data, 0)}I", data, 8):
            stack, seen = list(list_of(data, part + 0x18)), set()
            while stack:
                at = stack.pop()
                if at not in seen:
                    seen.add(at)
                    stack += list_of(data, at + 0x50)
                    other = word(data, at + 0x88)
                    if 0 < other < len(data):
                        instances.add(word(data, other + 4))
    lost = {h for h in unnamed(objects, MODELS + ("ANMS", "AIMi", "AIMm"), plain) if h not in instances}
    r.equal("models, and those that nothing on the disc places or names", (len(objects), len(lost)), (663, 19))
    r.program_equal("of those, not in the program", lambda: collections.Counter(f for h in unknown(lost) for f in objects[h]),
                    {"KEYSTONE.ZDB": 13, "GLOBAL.ZDB": 1, "AIRPORT_SP/Z3A_C02.ZDB": 1})
    r.show("model", sorted(f"{h:08X} {sorted(objects[h])}" for h in lost))

    # Scripts that do not start by themselves.
    waiting = {h for h, m in modes.items() if SELF_STARTING not in m and OF_NODES not in m and not users[h]}
    idle = unnamed(waiting, ("ZANM", "ISLE", "ASST"), plain)
    r.equal("names of scripts, and those that do not start by themselves and are named by no other script, movie or entry", (len(modes), len(idle)), (1613, 229))
    r.program_equal("of those, not in the program", lambda: (len(unknown(idle)), sum(code[h] for h in unknown(idle))), (214, 2680))
    r.show("script", sorted(f"{h:08X} {code[h]} times" for h in idle))

    # Variables.
    quiet = unnamed(changed - tested, ("ZANM", "VALV", "ISLE", "ASST"), plain)
    r.equal("variables that scripts change and nothing on the disc tests or names", len(quiet), 71)
    r.program_equal("of those, not in the program", lambda: len(unknown(quiet)), 62)
    mute = unnamed(tested - changed - listed_variables, ("ZANM", "VALV", "ISLE", "ASST"), plain)
    r.equal("variables that scripts test and nothing on the disc changes or names", len(mute), 41)
    r.program_equal("of those, not in the program", lambda: len(unknown(mute)), 31)
    unused = unnamed(listed_variables - tested - changed, ("ZANM", "VALV", "ISLE", "ASST"), plain)
    r.equal("variables with a starting value that nothing else on the disc names", len(unused), 169)
    r.program_equal("of those, not in the program", lambda: len(unknown(unused)), 100)


def interface(disc, r):
    print("interface")
    libraries = [(file, data, [movies.Movie(data, at) for at in movies.library(data)[1]]) for file, data in disc.of("FSHl")]
    every = {m.hash for _, _, ms in libraries for m in ms}
    named = collections.defaultdict(set)
    for _, _, ms in libraries:
        for m in ms:
            for text in m.strings.split(b"\0"):
                for h in movie_names(text.decode("latin1")):
                    named[h].add(m.hash)
    words_of = disc.where(every, "FSHl")
    alone = {h for h in every if not words_of[h] and not named[h] - {h}}
    r.equal("movies, and those that no other movie and no script opens", (len(every), len(alone)), (85, 21))
    r.program_equal("of those, not in the program", lambda: sorted(f"{h:08X}" for h in alone if not r.program.has(h) and h not in r.program.movies),
                    ["10D14848", "14D4BDA7", "E301E07B"])
    things = 0
    for _, _, ms in libraries:
        for m in ms:
            seen, stack = set(), [m.main]
            while stack:
                for _, keys in stack.pop().layers:
                    for key in keys:
                        if key[1] not in seen and key[1] < len(m.dictionary):
                            seen.add(key[1])
                            kind, i = m.dictionary[key[1]]
                            stack += [m.clips[i]] if kind == movies.CLIP else [m.buttons[i][0]] if kind == movies.BUTTON else []
            things += sum(n and n not in seen and kind not in (0, movies.FONT) for n, (kind, _) in enumerate(m.dictionary))
    r.equal("shapes, texts, buttons and clips of movies that none of their timelines holds", things, 0)


def sounds(disc, r):
    print("sounds")
    data = disc.first("ZSND")
    count, (settings, _, table) = word(data, 0), struct.unpack_from("<3I", data, 0x44)
    at = struct.unpack_from(f"<{count}I", data, table)
    place = {a: i for i, a in enumerate(at)}
    rows = [struct.unpack_from("<5I", data, a) for a in at]
    ends = at[1:] + (word(data, 4),)
    parts = collections.defaultdict(set)
    for i, a in enumerate(at):
        if rows[i][0] not in PLAIN:
            parts[i] = {place[v] for v in words(data[a + 0x14:ends[i]]) if v in place and v != a}
            if rows[i][0] == CHOICE:
                parts[i] |= {place[v] for v in list_of(data, a + 0x24)}
    own = collections.Counter(words(data))
    wanted = {row[1] for row in rows}
    elsewhere, said = disc.where(wanted, "ZSND", "ASST", "ISLE"), disc.names("ZSND", "BANK")

    def reached(program):
        live = {i for i, row in enumerate(rows) if elsewhere[row[1]] or row[1] in said or own[row[1]] > 1 + (row[1] == row[2]) or program and program.has(row[1])}
        stack = list(live)
        while stack:
            for k in parts[stack.pop()] - live:
                live.add(k)
                stack.append(k)
        return live

    live = reached(None)
    r.equal("sounds in the list, and those that nothing on the disc names or chooses", (count, count - len(live)), (7413, 2170))
    r.program_equal("of those, not in the program", lambda: count - len(reached(r.program)), 2164)
    live = reached(r.program)
    streams = {}
    for name in ("VAGSTORE.ZAR", "VAGS_ENG.ZAR"):
        for file, _ in archive(disc.run / "SOUNDS" / name):
            streams[zlib.crc32(file)] = file
    listed, used = {row[2] for row in rows}, {rows[i][2] for i in live}
    r.equal("files of streams, and those that no sound of the list has", (len(streams), sum(h not in listed for h in streams)), (5619, 458))
    r.equal("of those, with names that begin COM_", sum(h not in listed and n.startswith(b"COM_") for h, n in streams.items()), 414)
    r.program_equal("files that only such sounds have", lambda: sum(h in listed and h not in used for h in streams), 1367)
    missing = [i for i, row in enumerate(rows) if row[2] and row[2] not in streams]
    r.equal("sounds whose file is not there", len(missing), 622)
    r.program_equal("of those, asked for", lambda: len([i for i in missing if i in live]), 29)
    in_banks = {n for p in (disc.run / "SOUNDS").glob("*.BNK") for n in bank_names(p)}
    r.equal("sounds of banks that are not in the list", sum(zlib.crc32(n) not in wanted for n in in_banks), 84)


def animation(disc, r):
    print("animation, weapons, effects, people")
    used = uses(disc.first("ANMS"))
    every = [(file, w[0x58 // 4] & 0x3FF, w[9], w[8] & 0xFF) for file, e in disc.of("BONE") for _, w, _ in clips(e)]
    unused = [c for c in every if c[1] not in used]
    where = disc.where({c[2] for c in unused}, "BONE", *MODELS)
    r.equal("clips, and those that no action plays", (len(every), len(unused)), (368, 16))
    r.equal("of those, with a hash that is anywhere else", sum(bool(where[c[2]]) for c in unused), 0)
    r.equal("of those, empty ones", sum(not c[3] for c in unused), 11)
    r.show("clip", [f"{f} number {n}" for f, n, _, _ in unused])
    here = [c for c in every if c[0] == "AUX_VZAN.ZDB"]
    r.equal("clips of AUX_VZAN, and those that actions play", (len(here), sum(c[1] in used for c in here)), (22, 20))
    if r.program:
        held = {}
        for file, e in disc.of("BONE"):
            held[file] = sum(e[len(e) // 2 + 997 * k:len(e) // 2 + 997 * k + 48] in r.program.image for k in range(20))
        r.equal("of 20 pieces of each file with clips, AUX_VZAN has in this memory", held["AUX_VZAN.ZDB"], 0)
        print(f"  reported: {held}")
    e = disc.first("WEAP")
    weapons, ammunition = list_of(e, 0x64), list_of(e, 0x74)
    parameters = [word(e, w + 0x19C) for w in weapons]
    of_weapons = {n for p in parameters for n in list_of(e, p + 0x40)}
    r.equal("effects, and those in no weapon's list", (len(list_of(e, 0xB4)), len(list_of(e, 0xB4)) - len(of_weapons)), (297, 32))
    asked = {word(e, w + 0x190) for w in weapons + list_of(e, 0x94)}
    names_ = disc.names("WEAP", "LOCZ")
    found = disc.where(asked, "WEAP", "BONE")
    lone = [h for h in asked if not found[h] and h not in names_]
    r.equal("weapons and attachments, and those that no other entry has the hash or the name of", (len(asked), len(lone)), (72, 1))
    r.program_equal("of those, not in the program", lambda: len([h for h in lone if not r.program.has(h)]), 0)
    r.equal("kinds of ammunition, and those that no weapon has", (len(ammunition), len(ammunition) - len({word(e, p + 4) & 0xFFFF for p in parameters})), (39, 7))
    listed, worn, totals = set(), set(), collections.Counter()
    for file, d in disc.of("CHAR"):
        gear = list_of(d, 0x38)
        numbers = {n for c in list_of(d, 0x24) for n in list_of(d, c + 0x32C)}
        if word(d, 0x38) + 0x24 <= len(d) and word(d, word(d, 0x38) + 0x20) == word(d, 0x38):  # records, not offsets
            begin, end = word(d, 0x38), word(d, 0x3C)
            gear = range(begin, end, 0x24)
        for i, g in enumerate(gear):
            listed.add(word(d, g + 0x10))
            if i in numbers:
                worn.add(word(d, g + 0x10))
    r.equal("models of gear, and those that no type of character wears", (len(listed), len(listed - worn)), (119, 0))
    for file, d in disc.of("MSNd"):
        m = Mission(d)
        slots = [s for g in m.groups for s in g["slots"] if s]
        lineups = {s["number"] for s in slots if s["lineup"]}
        kinds = {s["number"] for s in slots if not s["lineup"]} | {k for n in lineups for k, *_ in m.lineups[n] or ()} | {k for _, k in m.single.values()}
        totals["kinds"] += len(set(range(len(m.kinds))) - kinds)
        totals["line-ups"] += len(set(range(len(m.lineups))) - lineups)
        in_sets = {t for o in missions.objectives(d) for s in o[5] for t in s}
        totals["tasks"] += len(list(missions.tasks(d))) - len(in_sets)
        totals["empty missions"] += not list(missions.objectives(d))
    r.equal("kinds of people and line-ups that no group has, tasks in no objective, missions without objectives", tuple(totals[k] for k in ("kinds", "line-ups", "tasks", "empty missions")), (0, 0, 0, 3))


def main():
    arguments = sys.argv[1:]
    listing = "--list" in arguments
    arguments = [a for a in arguments if a != "--list"]
    program = None
    if len(arguments) == 3 and arguments[1] == "--memory":
        program = Program(pathlib.Path(arguments[2]).read_bytes())
    elif len(arguments) != 1:
        sys.exit("usage: check_unused.py DIRECTORY [--memory FILE] [--list]")
    disc, report = Disc(arguments[0]), Report(program, listing)
    for part in (files, names, interface, sounds, animation):
        part(disc, report)
    print(f"  {report.failed} claims failed, {report.skipped} were left out")
    return 1 if report.failed else 0


if __name__ == "__main__":
    sys.exit(main())
