#!/usr/bin/env python3
"""usage: overrides_iso.py IMAGE OUT [--build DIR] [OPTIONS OF disc_overrides]

A copy of the player's ISO with the files that the overrides change in place of the disc's own, so that a mod made with
our tools can be played in the real game in PPSSPP (docs/design/overrides.md, section 8). `disc_overrides IMAGE ...
--compose` gives the files as the engine sees them. One that fits in the size the disc's file has goes where that file is,
filled up to it with zeros (B). One that is larger goes after the end of the image, and its directory record and the
volume's size are changed to say so (C); the disc's bytes stay where they were. A file that is added or removed, or a
directory that cannot be read, refuses the copy as a whole, before anything is written. OUT is made whole or not at all,
and only outside a git work tree or below .harness. BUILD is the directory of the programs, build/release without it.
ISO only: a CSO is refused.
"""
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile

SECTOR = 2048
ISO_MAGIC_AT, ISO_MAGIC = 0x8001, b"CD001"
VOLUME = 16 * SECTOR      # the primary volume descriptor
VOLUME_SECTORS = 80       # in it: the volume's size in sectors, little then big endian
ROOT = 156                # in it: the root's directory record
RECORD_PLACE = 2          # in a record: sector, size (each little then big endian), flags, name length, name
RECORD_FLAGS, RECORD_NAME = 25, 32
DIRECTORY = 0x02
MOST_IN_A_DIRECTORY = 1 << 24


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


def both(value):
    """A number as ISO9660 keeps it twice: little endian, then big."""
    return struct.pack("<I", value) + struct.pack(">I", value)


def record(read_at, image_size, path):
    """Where the directory record of path is in the image, and the sector and size it gives."""
    volume = read_at(VOLUME, SECTOR)
    if len(volume) != SECTOR or volume[0] != 1 or volume[1:6] != ISO_MAGIC:
        raise Refused("no primary volume descriptor")
    sector, size = struct.unpack_from("<I", volume, ROOT + RECORD_PLACE)[0], struct.unpack_from("<I", volume, ROOT + RECORD_PLACE + 8)[0]
    found, parts = None, path.split("/")
    for depth, part in enumerate(parts):
        if size > MOST_IN_A_DIRECTORY or (sector * SECTOR + size) > image_size:
            raise Refused(f"{path}: a directory that does not fit in the image")
        found = None
        for index in range((size + SECTOR - 1) // SECTOR):
            at = (sector + index) * SECTOR
            data = read_at(at, SECTOR)
            if len(data) != SECTOR:
                raise Refused(f"{path}: a directory past the end of the image")
            pos = 0
            while pos < SECTOR and data[pos] != 0:
                length = data[pos]
                if length < RECORD_NAME + 1 or pos + length > SECTOR or RECORD_NAME + 1 + data[pos + RECORD_NAME] > length:
                    raise Refused(f"{path}: a damaged directory record")
                name = data[pos + RECORD_NAME + 1:pos + RECORD_NAME + 1 + data[pos + RECORD_NAME]].split(b";")[0]
                if name.decode("latin-1").upper() == part.upper():
                    found = (at + pos, *struct.unpack_from("<I", data, pos + RECORD_PLACE), struct.unpack_from("<I", data, pos + RECORD_PLACE + 8)[0], data[pos + RECORD_FLAGS])
                    break
                pos += length
            if found:
                break
        if not found:
            raise Refused(f"{path}: not in the image's directories")
        is_directory = bool(found[3] & DIRECTORY)
        if is_directory != (depth < len(parts) - 1):
            raise Refused(f"{path}: {part} is {'a directory' if is_directory else 'a file'}")
        sector, size = found[1], found[2]
    return found[0], sector, size


def plan(manifest, composed, read_at, image_size):
    """What to write where, as (place, bytes); and the image's size after it. Refuses all if one cannot be."""
    patches, end = [], (image_size + SECTOR - 1) // SECTOR * SECTOR
    in_place = []
    for place, size, now, path in manifest:
        at, sector, had = record(read_at, image_size, path)
        if sector * SECTOR != place or had != size:
            raise Refused(f"{path}: the directory says {had} bytes at {sector * SECTOR}, --compose {size} at {place}")
        data = (composed / path).read_bytes()
        if len(data) != now:
            raise Refused(f"{path}: {len(data)} bytes where --compose said {now}")
        if now <= size:
            in_place.append((place, data + bytes(size - now)))
            continue
        padded = data + bytes(-now % SECTOR)
        patches.append((end, padded))
        patches.append((at + RECORD_PLACE, both(end // SECTOR) + both(now)))
        end += len(padded)
    in_place.sort()
    for (a, data), (b, _) in zip(in_place, in_place[1:]):
        if a + len(data) > b:
            raise Refused("two files overlap")
    if end > image_size:
        patches.append((VOLUME + VOLUME_SECTORS, both(end // SECTOR)))
    return in_place + patches, max(end, image_size)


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
            with open(image, "rb") as disc:
                def read_at(place, count):
                    disc.seek(place)
                    return disc.read(count)
                patches, _ = plan(manifest, composed, read_at, image.stat().st_size)
        except Refused as refused:
            sys.exit(str(refused))
        write(image, out, patches)
    for place, size, now, path in manifest:
        print(f"{path}: {now} bytes, {'in its place' if now <= size else 'moved to the end'} (the disc has {size} at {place})")
    print(f"written {out}")


if __name__ == "__main__":
    main(sys.argv[1:])
