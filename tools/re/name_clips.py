#!/usr/bin/env python3
"""usage: name_clips.py DIRECTORY OUT

Search for the names behind the hashes of FTB2's clips, actions and styles (docs/re/animsets.md). Writes one name a line.
The names are the game's: OUT must stay out of the repository.

The hashes are CRC-32 of names that are mostly not on the disc, so names are put together from words: those of the disc's
text entries, and ordinary English ones. Some matches are chance. Each pass therefore runs against as many random
hashes too, and the matches it has there are printed beside the real ones.
"""
import pathlib
import random
import re
import sys
import zlib

from check_actions import raw
from check_animations import clips
from check_animsets import ACTIONS, STYLES, animsets, table, uses

ORDINARY = """a aim air alert ambush arm arms attack back backward backwards bandage beg begin bend binoculars blast bleed blind
boat body bored bow breach breathe burn call camera car cards carry celebrate chair chat check cheer chest choke cigarette
clap climb close come cook cough cover cower crate crawl crawling creep crouch cry cuff dance dead death deploy dig dive
dock door down drag draw drink drive drop drunk dying eat end enter escort examine exit explosion fall fast fidget fire fish flash
flinch follow forward forwards freeze front get go grab grenade ground guard gun halt hand hands hang hard head heal heavy
help hide high hit hold hop hurt idle in injured inspect jog jump keyboard kick knee kneel knife ladder land laugh launcher
lay lean leap ledge left leg legs lever lie lift light limp listen load lock look loop low march medium mount mounted move
neck nod off on open out over panic pass peek phone pick pickup pistol place plant plead point prone pull pump punch push radio
raise reach read ready relaxed release reload rest restrained retreat rifle right roll rope row run salute scan scared scratch search
set shake shoot shot shotgun shoulder shrug shuffle side sidestep signal sit slap sleep slide slow smoke sneak sniper soft spin
squat stab stairs stance stand standing start stealth step stir stomach stomp stop strafe stretch stumble stun surface
surrender suspicious swap sweep swim swing switch tackle take talk tap throw thrust tired toss touch tread trip turn twitch type
typing under up use vault victory villager vomit wade wait wake walk wall wash watch water wave weapon whistle wipe work wounded
write yawn yell civilian civ male female soldier hostage enemy around computer conversation flashbang to away
both together small large big tall one two three first second third main lower upper full""".split()


def words_of(directory):
    found = {w.encode() for w in ORDINARY} | {b"%d" % n for n in range(1, 10)} | {b"%02d" % n for n in range(1, 10)}
    for path in directory.rglob("*"):
        if path.suffix.lower() == ".zdb":
            data = path.read_bytes()
            for entry in raw(data, b"ZRDR"):
                found |= set(re.findall(rb"[a-z0-9]{2,12}", entry.lower()))
    return found


def join(starts, ends, wanted):
    """Every start + end whose hash is wanted."""
    for start in starts:
        crc = zlib.crc32(start)
        for end in ends:
            if (h := zlib.crc32(end, crc)) in wanted:
                yield h, start + end


def passes(words, names, wanted):
    """Yields (what, matches). Later passes start from the names known by then."""
    def known():
        return set(names.values())

    def pieces():
        return {p for n in known() for p in n.split(b"_")} | {w.encode() for w in ORDINARY}

    yield "one word", join([b""], words, wanted)
    ordinary = sorted(w.encode() for w in ORDINARY)
    yield "two ordinary words", join([w + s for w in ordinary for s in (b"_", b"")], ordinary, wanted)
    numbers = [b"%d" % n for n in range(10)] + [b"%02d" % n for n in range(10)]
    numbered = sorted(w + n for w in words if len(w) < 10 for n in numbers)
    yield "one word and a number", join([b""], numbered, wanted)
    yield "an ordinary word, and one with a number", join(
        [w + b"_" for w in ordinary], sorted(w + n for w in ordinary for n in numbers), wanted)
    yield "three ordinary words", join([a + b"_" + b + b"_" for a in ordinary for b in ordinary], ordinary, wanted)
    for _ in range(2):
        yield "any word and a known name", join([w + b"_" for w in sorted(words)], sorted(known()), wanted)
        # A name is of who, how and what; who is a first word that several names have.
        firsts = [n.split(b"_")[0] for n in known() if b"_" in n]
        who = sorted({f for f in firsts if firsts.count(f) >= 3})
        yield "a known name without its first word", join([b""], {n.split(b"_", 1)[1] for n in known() if b"_" in n}, wanted)
        bases = known() | {n.split(b"_", 1)[1] for n in known() if b"_" in n}
        yield "a known name and a word", join([b + s for b in sorted(bases) for s in (b"_", b"")], sorted(pieces()), wanted)
        yield "a known name and a number", join(sorted(known()), numbers + [b"_" + n for n in numbers], wanted)
        yield "a known name and any word", join([b + b"_" for b in sorted(known())], sorted(words), wanted)
        yield "a known name with a word put in", join(
            [w + b"_" + p + b"_" for w in who for p in sorted(pieces())], sorted(bases), wanted)
        yield "who, and two words", join(
            [w + b"_" + p + s for w in who for p in sorted(pieces()) for s in (b"_", b"")], sorted(pieces()), wanted)


def main():
    directory, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    clip = {w[9] for p in directory.rglob("*") if p.suffix.lower() == ".zdb"
            for e in raw(p.read_bytes(), b"BONE") for _, w, _ in clips(e)}
    entry, = animsets(directory)
    action, style = set(table(entry, ACTIONS)[0]), set(table(entry, STYLES)[0])
    wanted = clip | action | style
    # Ten times as many, to measure chance matches that come less than once.
    seeded = random.Random(1)
    control = set()
    while len(control) < 10 * len(wanted):
        control.add(seeded.getrandbits(32))
    control -= wanted
    words = words_of(directory)
    print(f"{len(wanted)} hashes, {len(words)} words")
    names, expected = {}, 0.0
    for what, matches in passes(words, names, wanted | control):
        new, chance = {}, set()
        for h, name in matches:
            if h in control:
                chance.add(h)
            elif h not in names and (h not in new or len(name) < len(new[h])):
                new[h] = name
        names.update(new)
        expected += len(chance) / 10
        print(f"  {what}: {len(new)} new, {len(chance) / 10:.1f} expected by chance")
    print(f"named {len(names)}, at most {expected:.0f} of them expected by chance: clips {len(clip & set(names))} of {len(clip)}, "
          f"actions {len(action & set(names))} of {len(action)}, styles {len(style & set(names))} of {len(style)}")

    # A check that the hashes do not enter into: the name of a clip should say what the clip is used for.
    by_number = {w[0x58 // 4] & 0x3FF: w[9] for p in directory.rglob("*") if p.suffix.lower() == ".zdb"
                 for e in raw(p.read_bytes(), b"BONE") for _, w, _ in clips(e)}
    pairs = [(names[by_number[n]], [names[a] for a in found if a in names])
             for n, found in uses(entry).items() if by_number.get(n) in names]
    pairs = [(c, a) for c, a in pairs if a]
    alike = [bool(set(c.split(b"_")) & {w for x in a for w in x.split(b"_")}) for c, a in pairs]
    mixed = [a for _, a in pairs]
    seeded.shuffle(mixed)
    other = sum(bool(set(c.split(b"_")) & {w for x in a for w in x.split(b"_")}) for (c, _), a in zip(pairs, mixed))
    print(f"clips that share a word with an action they are used for: {sum(alike)} of {len(alike)} ({other} with the actions shuffled)")
    out.write_bytes(b"".join(n + b"\n" for n in sorted(set(names.values()))))


if __name__ == "__main__":
    sys.exit(main())
