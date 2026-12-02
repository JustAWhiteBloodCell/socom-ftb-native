"""Tests of tools/harness/overrides_iso.py on made-up files."""
import pathlib
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent / "harness"))
import overrides_iso as iso  # noqa: E402

S = iso.SECTOR


def entry(name, sector, size, directory=False):
    """A directory record."""
    raw = name.encode()
    length = 33 + len(raw) + (len(raw) + 1) % 2
    out = bytearray(length)
    out[0] = length
    out[2:10] = iso.both(sector)
    out[10:18] = iso.both(size)
    out[25] = iso.DIRECTORY if directory else 0
    out[32] = len(raw)
    out[33:33 + len(raw)] = raw
    return bytes(out)


def made_up_disc():
    """22 sectors: the volume at 16, the root at 18 with A/ at 19 and TWO.BIN at 21, A/ONE.ZDB at 20."""
    disc = bytearray(22 * S)
    disc[iso.VOLUME:iso.VOLUME + 6] = b"\x01CD001"
    disc[iso.VOLUME + iso.VOLUME_SECTORS:iso.VOLUME + iso.VOLUME_SECTORS + 8] = iso.both(22)
    root = entry("\0", 18, S, True)
    disc[iso.VOLUME + iso.ROOT:iso.VOLUME + iso.ROOT + len(root)] = root
    records = entry("\0", 18, S, True) + entry("\1", 18, S, True) + entry("A", 19, S, True) + entry("TWO.BIN;1", 21, 5)
    disc[18 * S:18 * S + len(records)] = records
    records = entry("\0", 19, S, True) + entry("\1", 18, S, True) + entry("ONE.ZDB;1", 20, 10)
    disc[19 * S:19 * S + len(records)] = records
    disc[20 * S:20 * S + 10] = b"\x33" * 10
    disc[21 * S:21 * S + 5] = b"\x44" * 5
    return bytes(disc)


class OverridesIsoTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.at = pathlib.Path(self.temporary.name)
        (self.at / "A").mkdir()
        self.disc = made_up_disc()
        self.image = self.at / "disc.iso"
        self.image.write_bytes(self.disc)

    def tearDown(self):
        self.temporary.cleanup()

    def read_at(self, place, count):
        return self.disc[place:place + count]

    def copy(self, manifest):
        patches, _ = iso.plan(manifest, self.at, self.read_at, len(self.disc))
        out = self.at / "copy.iso"
        iso.write(self.image, out, patches)
        self.assertFalse((self.at / "copy.iso.part").exists())
        return out.read_bytes()

    def test_manifest(self):
        self.assertEqual(iso.parse_manifest("2048 10 3 A/ONE.ZDB\n4096 5 5 TWO BIN\n"), [(2048, 10, 3, "A/ONE.ZDB"), (4096, 5, 5, "TWO BIN")])
        self.assertEqual(iso.parse_manifest(""), [])
        for bad in ("2048 10 3", "x 10 3 A", "-1 10 3 A", "2048 10 3.5 A"):
            with self.assertRaises(iso.Refused):
                iso.parse_manifest(bad)

    def test_record(self):
        at, sector, size = iso.record(self.read_at, len(self.disc), "a/one.zdb")
        self.assertEqual((sector, size), (20, 10))
        self.assertEqual(self.disc[at + 33:at + 42], b"ONE.ZDB;1")
        self.assertEqual(iso.record(self.read_at, len(self.disc), "TWO.BIN")[1:], (21, 5))
        for bad in ("A/NONE", "TWO.BIN/X", "A"):
            with self.subTest(bad), self.assertRaises(iso.Refused):
                iso.record(self.read_at, len(self.disc), bad)

    def test_damaged_directories_are_refused(self):
        for place, value in ((iso.VOLUME + 1, b"X"), (18 * S + 34 + 34, b"\x05"), (iso.VOLUME + iso.ROOT + 10, iso.both(1 << 30))):
            disc = bytearray(self.disc)
            disc[place:place + len(value)] = value
            with self.subTest(place), self.assertRaises(iso.Refused):
                iso.record(lambda p, n: bytes(disc[p:p + n]), len(disc), "A/ONE.ZDB")

    def test_in_place_filled_with_zeros(self):
        (self.at / "A" / "ONE.ZDB").write_bytes(b"\x11" * 3)
        (self.at / "TWO.BIN").write_bytes(b"\x22" * 5)
        copy = self.copy([(20 * S, 10, 3, "A/ONE.ZDB"), (21 * S, 5, 5, "TWO.BIN")])
        self.assertEqual(len(copy), len(self.disc))
        self.assertEqual(copy[20 * S:20 * S + 10], b"\x11" * 3 + bytes(7))
        self.assertEqual(copy[21 * S:21 * S + 5], b"\x22" * 5)
        self.assertEqual(copy[:20 * S], self.disc[:20 * S])
        self.assertEqual(copy[21 * S + 5:], self.disc[21 * S + 5:])

    def test_a_larger_file_goes_to_the_end(self):
        grown = bytes(range(256)) * 9  # more than a sector
        (self.at / "A" / "ONE.ZDB").write_bytes(grown)
        (self.at / "TWO.BIN").write_bytes(b"\x22" * 6)
        copy = self.copy([(20 * S, 10, len(grown), "A/ONE.ZDB"), (21 * S, 5, 6, "TWO.BIN")])
        self.assertEqual(len(copy), 25 * S)
        self.assertEqual(copy[22 * S:22 * S + len(grown)], grown)
        self.assertEqual(copy[24 * S:24 * S + 6], b"\x22" * 6)
        self.assertEqual(copy[20 * S:22 * S], self.disc[20 * S:22 * S])
        self.assertEqual(copy[iso.VOLUME + iso.VOLUME_SECTORS:iso.VOLUME + iso.VOLUME_SECTORS + 8], iso.both(25))
        read = lambda p, n: copy[p:p + n]  # noqa: E731
        self.assertEqual(iso.record(read, len(copy), "A/ONE.ZDB")[1:], (22, len(grown)))
        self.assertEqual(iso.record(read, len(copy), "TWO.BIN")[1:], (24, 6))

    def test_refused(self):
        (self.at / "A" / "ONE.ZDB").write_bytes(b"\x11" * 3)
        cases = {
            "not as said": [(20 * S, 10, 4, "A/ONE.ZDB")],
            "not where the directory says": [(21 * S, 10, 3, "A/ONE.ZDB")],
            "not the size the directory says": [(20 * S, 11, 3, "A/ONE.ZDB")],
            "not on the disc": [(20 * S, 10, 3, "A/TWO.ZDB")],
        }
        for name, manifest in cases.items():
            with self.subTest(name), self.assertRaises(iso.Refused):
                iso.plan(manifest, self.at, self.read_at, len(self.disc))
        with self.assertRaises(FileNotFoundError):
            iso.plan([(21 * S, 5, 3, "TWO.BIN")], self.at, self.read_at, len(self.disc))

    def test_a_failed_copy_leaves_nothing(self):
        out = self.at / "copy.iso"
        with self.assertRaises(OSError):
            iso.write(self.image, out, [(0, b"x"), (-1, b"y")])
        self.assertFalse(out.exists())
        self.assertFalse((self.at / "copy.iso.part").exists())

    def test_iso_and_work_tree(self):
        self.assertTrue(iso.is_iso(self.image))
        self.image.write_bytes(bytes(0x9000))
        self.assertFalse(iso.is_iso(self.image))
        (self.at / "tree" / ".git").mkdir(parents=True)
        (self.at / "tree" / ".harness" / "x").mkdir(parents=True)
        self.assertTrue(iso.in_work_tree(self.at / "tree"))
        self.assertFalse(iso.in_work_tree(self.at / "tree" / ".harness" / "x"))


if __name__ == "__main__":
    unittest.main()
