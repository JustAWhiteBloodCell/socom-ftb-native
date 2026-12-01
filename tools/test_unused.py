import pathlib
import struct
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent / "re"))
import check_unused_refs as refs  # noqa: E402

LUI, ORI, ADDIU, SW = 0x0F, 0x0D, 0x09, 0x2B


def instruction(op, source, target, low):
    return op << 26 | source << 21 | target << 16 | low


def code(*instructions):
    return struct.pack(f"<{len(instructions)}I", *instructions)


def container(*listed):
    """A ZDB with (name, type, bytes) entries."""
    table, data = b"", b""
    for name, tag, entry in listed:
        table += name.encode().ljust(64, b"\0") + tag.encode() + struct.pack("<5I", 0, len(data), len(entry), zlib.crc32(entry), 0)
        data += entry
    head = bytearray(0xC8)
    struct.pack_into("<I", head, 0x10, 0xC8 + len(table))
    struct.pack_into("<I", head, 0xC4, len(listed))
    return bytes(head) + table + data


class Constants(unittest.TestCase):
    def test_two_halves(self):
        self.assertEqual(refs.constants(code(instruction(LUI, 0, 4, 0x1234), instruction(ORI, 4, 4, 0xABCD))), {0x1234ABCD})

    def test_the_second_half_of_an_addition_has_a_sign(self):
        self.assertEqual(refs.constants(code(instruction(LUI, 0, 4, 0x1235), instruction(ADDIU, 4, 5, 0xFFFF))), {0x1234FFFF})

    def test_another_register_is_another_number(self):
        self.assertEqual(refs.constants(code(instruction(LUI, 0, 4, 0x1234), instruction(ORI, 6, 4, 1), instruction(SW, 4, 4, 2))), set())

    def test_one_first_half_for_two_numbers(self):
        self.assertEqual(refs.constants(code(instruction(LUI, 0, 4, 1), instruction(ORI, 4, 5, 2), instruction(ORI, 4, 6, 3))), {0x10002, 0x10003})

    def test_a_first_half_that_is_loaded_anew_ends_it(self):
        self.assertEqual(refs.constants(code(instruction(LUI, 0, 4, 1), instruction(LUI, 0, 4, 2), instruction(ORI, 4, 4, 5))), {0x20005})

    def test_code_that_is_cut_off(self):
        self.assertEqual(refs.constants(code(instruction(LUI, 0, 4, 1))[:3]), set())


class Names(unittest.TestCase):
    def test_spellings(self):
        found = refs.spellings("prefix_Name.tif other")
        for name in ("prefix_Name.tif other", "prefix_Name.tif", "prefix_Name", "Name", "other", "OTHER", "name.tif"):
            self.assertIn(name, found)

    def test_movies(self):
        found = refs.movie_names("Do:system_Play Box.swf")
        for name in ("Box.swf", "box.swf", "Play.swf"):
            self.assertIn(refs.crc(name), found)


class Program(unittest.TestCase):
    def test_it_is_found_wherever_it_is(self):
        image = bytearray(0x500000)
        image[refs.MARK_AT:refs.MARK_AT + len(refs.MARK)] = refs.MARK
        image[0x490000:0x490008] = b"a_Thing\0"
        struct.pack_into("<2I", image, 0x5000, instruction(LUI, 0, 4, 7), instruction(ORI, 4, 4, 9))
        program = refs.Program(b"before" * 10 + bytes(image))
        self.assertTrue(program.has(refs.crc("Thing")))
        self.assertTrue(program.has(0x70009))
        self.assertFalse(program.has(refs.crc("Else")))

    def test_memory_without_it(self):
        with self.assertRaises(ValueError):
            refs.Program(b"\0" * 64)


class Disc(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        run = pathlib.Path(directory.name) / "RUN" / "LEVEL"
        run.mkdir(parents=True)
        script = struct.pack("<2I", refs.crc("Named"), 0) + b"Some_Text\0\0\0"
        table = struct.pack("<2I", refs.crc("Alone"), 0) + b"Only here\0\0\0"
        (run / "A.ZDB").write_bytes(container(("other.ZDB", "DEP_", b""), ("a", "ZANM", script), ("t", "LOCZ", table)))
        (run / "B.ZDB").write_bytes(container(("a", "ZANM", script)))
        self.disc = refs.Disc(directory.name)

    def test_a_copy_counts_once(self):
        self.assertEqual([(f, t) for f, _, t, _ in self.disc.unique], [("LEVEL/A.ZDB", "ZANM"), ("LEVEL/A.ZDB", "LOCZ")])
        self.assertEqual(len(self.disc.all), 4)

    def test_dependencies(self):
        self.assertEqual(self.disc.depends, {"OTHER.ZDB"})

    def test_who_has_a_hash(self):
        found = self.disc.where({refs.crc("Named"), refs.crc("Alone"), 5})
        self.assertEqual(dict(found), {refs.crc("Named"): {"ZANM"}, refs.crc("Alone"): {"LOCZ"}})
        self.assertEqual(dict(self.disc.where({refs.crc("Alone")}, "LOCZ")), {})

    def test_names_without_those_of_one_type(self):
        self.assertIn(refs.crc("Text"), self.disc.names())
        self.assertIn(refs.crc("Only"), self.disc.names())
        self.assertNotIn(refs.crc("Only"), self.disc.names("LOCZ"))


if __name__ == "__main__":
    unittest.main()
