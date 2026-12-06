"""Which commits the hook may let through without building: only those of text that nothing builds or runs."""
import unittest

import check


class OnlyDocs(unittest.TestCase):
    def test_docs_and_readme(self):
        self.assertTrue(check.only_docs(["docs/re/ftb1.md", "README.md", "docs/open-items.md"]))

    def test_anything_else_builds(self):
        for other in ["src/sim/combat.cpp", "tests/sim_test.cpp", "CMakeLists.txt", "tools/check.py", "docs/screenshots/level.png",
                      "docs/re/notes.txt", "tools/re/check_fonts_ftb1.py", "README.md.orig", "a/docs/x.md"]:
            with self.subTest(other=other):
                self.assertFalse(check.only_docs(["docs/re/ftb1.md", other]))

    def test_nothing_staged_builds(self):
        self.assertFalse(check.only_docs([]))


if __name__ == "__main__":
    unittest.main()
