#!/usr/bin/env python3
"""usage: overrides_iso.py IMAGE OUT [--build DIR] [OPTIONS OF disc_overrides]

A copy of the player's ISO with the files that the overrides change written over the disc's own, at the same places, so
that a mod made with our tools can be played in the real game in PPSSPP (docs/design/overrides.md, section 8, B).
`disc_overrides IMAGE ... --compose` gives the files as the engine sees them; each must fit in the size the disc's file
has, and is filled up to it with zeros; one that does not fit, or a file that is added or removed, refuses the copy as a
whole, before anything is written. OUT is made whole or not at all, and only outside a git work tree or below .harness.
BUILD is the directory of the programs, build/release without it. ISO only: a CSO is refused.
"""
import pathlib
import shutil
import subprocess
import sys
import tempfile

SECTOR = 2048
ISO_MAGIC_AT, ISO_MAGIC = 0x8001, b"CD001"


class Refused(Exception):
    pass


def parse_manifest(text):
    """The lines of `--compose`: (place on the disc, size there, size now, path)."""
    out = []
    for line in text.splitlines():
        words = line.split(" ", 3)
        if len(words) != 4 or not all(word.isdigit() for word in words[:3]):
            raise Refused(f"not a line of --compose: {line!r}")
        out.append((int(words[0]), int(words[1]), int(words[2]), words[3]))
    return out


def plan(manifest, composed, image_size):
    """What to write where: (place, bytes filled up to the disc file's size). Refuses all if one does not fit."""
    out = []
    for place, size, now, path in manifest:
        data = (composed / path).read_bytes()
        if len(data) != now:
            raise Refused(f"{path}: {len(data)} bytes where --compose said {now}")
        if now > size:
            raise Refused(f"{path}: {now} bytes, more than the {size} the disc has room for; files that grow are not done (section 8, C)")
        if place % SECTOR or place + size > image_size:
            raise Refused(f"{path}: not where a file of the disc can be")
        out.append((place, data + bytes(size - now)))
    out.sort()
    for (a, data), (b, _) in zip(out, out[1:]):
        if a + len(data) > b:
            raise Refused("two files overlap")
    return out


def write(image, out, patches):
    """A copy of image with patches in it, as out, whole or not at all."""
    part = out.with_name(out.name + ".part")
    try:
        shutil.copyfile(image, part)
        with open(part, "r+b") as copy:
            for place, data in patches:
                copy.seek(place)
                copy.write(data)
        part.replace(out)
    finally:
        part.unlink(missing_ok=True)


def in_work_tree(place):
    at = place.resolve()
    if ".harness" in at.parts:
        return False
    return any((above / ".git").exists() for above in [at, *at.parents])


def is_iso(image):
    with open(image, "rb") as disc:
        disc.seek(ISO_MAGIC_AT)
        return disc.read(len(ISO_MAGIC)) == ISO_MAGIC


def main(args):
    if len(args) < 2:
        sys.exit(__doc__)
    image, out = pathlib.Path(args[0]).resolve(), pathlib.Path(args[1]).resolve()
    rest, build = list(args[2:]), pathlib.Path("build/release")
    if "--build" in rest:
        at = rest.index("--build")
        build = pathlib.Path(rest[at + 1])
        del rest[at:at + 2]
    if not is_iso(image):
        sys.exit(f"{image}: not an ISO; a copy is made of an ISO only")
    if in_work_tree(out.parent):
        sys.exit(f"{out} is in a git work tree, where what is made from a disc may not go")
    if out == image:
        sys.exit("OUT is the disc itself")
    with tempfile.TemporaryDirectory(dir=out.parent) as temporary:
        composed = pathlib.Path(temporary)
        done = subprocess.run([build.resolve() / "disc_overrides", image, *rest, "--compose", composed], capture_output=True, text=True, timeout=600)
        if done.returncode != 0:
            sys.exit(f"disc_overrides ended with {done.returncode}\n{done.stderr}")
        try:
            manifest = parse_manifest(done.stdout)
            if not manifest:
                sys.exit("the overrides change no file of the disc")
            patches = plan(manifest, composed, image.stat().st_size)
        except Refused as refused:
            sys.exit(str(refused))
        write(image, out, patches)
    for place, size, now, path in manifest:
        print(f"{path}: {now} of {size} bytes at {place}")
    print(f"written {out}")


if __name__ == "__main__":
    main(sys.argv[1:])
