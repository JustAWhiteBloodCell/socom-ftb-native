"""Tests of tools/harness/overrides_iso.py on made-up files."""
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent / "harness"))
import overrides_iso as iso  # noqa: E402


class OverridesIsoTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.at = pathlib.Path(self.temporary.name)
        (self.at / "A").mkdir()
        (self.at / "A" / "ONE.ZDB").write_bytes(b"\x11" * 3)
        (self.at / "TWO.BIN").write_bytes(b"\x22" * 5)
        self.image = self.at / "disc.iso"
        self.image.write_bytes(bytes(range(256)) * 32)  # four sectors

    def tearDown(self):
        self.temporary.cleanup()

    def test_manifest(self):
        self.assertEqual(iso.parse_manifest("2048 10 3 A/ONE.ZDB\n4096 5 5 TWO BIN\n"), [(2048, 10, 3, "A/ONE.ZDB"), (4096, 5, 5, "TWO BIN")])
        self.assertEqual(iso.parse_manifest(""), [])
        for bad in ("2048 10 3", "x 10 3 A", "-1 10 3 A", "2048 10 3.5 A"):
            with self.assertRaises(iso.Refused):
                iso.parse_manifest(bad)

    def test_copy_has_the_files_in_place_filled_with_zeros(self):
        patches = iso.plan([(2048, 10, 3, "A/ONE.ZDB"), (4096, 5, 5, "TWO.BIN")], self.at, self.image.stat().st_size)
        out = self.at / "copy.iso"
        iso.write(self.image, out, patches)
        disc, copy = self.image.read_bytes(), out.read_bytes()
        self.assertEqual(len(copy), len(disc))
        self.assertEqual(copy[2048:2058], b"\x11" * 3 + bytes(7))
        self.assertEqual(copy[4096:4101], b"\x22" * 5)
        self.assertEqual(copy[:2048], disc[:2048])
        self.assertEqual(copy[2058:4096], disc[2058:4096])
        self.assertEqual(copy[4101:], disc[4101:])
        self.assertFalse((self.at / "copy.iso.part").exists())

    def test_refused(self):
        size = self.image.stat().st_size
        cases = {
            "grows": [(2048, 2, 3, "A/ONE.ZDB")],
            "not as said": [(2048, 10, 4, "A/ONE.ZDB")],
            "not at a sector": [(2049, 10, 3, "A/ONE.ZDB")],
            "past the end": [(6144, 4096, 3, "A/ONE.ZDB")],
            "overlap": [(2048, 4096, 3, "A/ONE.ZDB"), (4096, 5, 5, "TWO.BIN")],
        }
        for name, manifest in cases.items():
            with self.subTest(name), self.assertRaises(iso.Refused):
                iso.plan(manifest, self.at, size)
        with self.assertRaises(FileNotFoundError):
            iso.plan([(2048, 10, 3, "NONE")], self.at, size)

    def test_a_failed_copy_leaves_nothing(self):
        out = self.at / "copy.iso"
        with self.assertRaises(OSError):
            iso.write(self.image, out, [(0, b"x"), (-1, b"y")])
        self.assertFalse(out.exists())
        self.assertFalse((self.at / "copy.iso.part").exists())

    def test_iso_and_work_tree(self):
        self.assertFalse(iso.is_iso(self.image))
        disc = bytearray(0x9000)
        disc[0x8001:0x8006] = b"CD001"
        self.image.write_bytes(disc)
        self.assertTrue(iso.is_iso(self.image))
        (self.at / "tree" / ".git").mkdir(parents=True)
        (self.at / "tree" / ".harness" / "x").mkdir(parents=True)
        self.assertTrue(iso.in_work_tree(self.at / "tree"))
        self.assertFalse(iso.in_work_tree(self.at / "tree" / ".harness" / "x"))


if __name__ == "__main__":
    unittest.main()
