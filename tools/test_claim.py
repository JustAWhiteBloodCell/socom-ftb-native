import contextlib
import io
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

import claim

LIST = """| Capability | Words | Paths |
|---|---|---|
| shared | | README.md docs/capabilities.md src/hub.cpp |
| scripts | run script, interpreter | src/script/* |
| menus | menu | src/ui/* |
"""
TOOL = pathlib.Path(claim.__file__).resolve()


class Claims(unittest.TestCase):
    def setUp(self):
        # A commit hook's own repository must not be the one these tests work on.
        clean = {name: value for name, value in os.environ.items() if not name.startswith("GIT_")}
        clean |= {"GIT_CONFIG_GLOBAL": os.devnull, "GIT_CONFIG_NOSYSTEM": "1"}
        for who in ("AUTHOR", "COMMITTER"):
            clean |= {f"GIT_{who}_NAME": "t", f"GIT_{who}_EMAIL": "t@example.invalid"}
        patch = mock.patch.dict(os.environ, clean, clear=True)
        patch.start()
        self.addCleanup(patch.stop)
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.top = pathlib.Path(scratch.name)
        self.git("init", "-q", "-b", "main", "main", at=self.top)
        self.write("main", "docs/capabilities.md", LIST)
        self.write("main", "src/ui/a.cpp", "1")
        self.commit("main")
        for name in ("one", "two"):
            self.git("worktree", "add", "-q", "-b", name, str(self.top / name))

    def git(self, *args, at=None):
        return subprocess.run(["git", *args], cwd=at or self.top / "main", check=True, capture_output=True, text=True).stdout

    def write(self, tree, file, text):
        path = self.top / tree / file
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def commit(self, tree):
        self.git("add", "-A", at=self.top / tree)
        self.git("commit", "-qm", "x", at=self.top / tree)

    def repo(self, tree):
        return claim.Repo(self.top / tree)

    def refused(self, *args, why=""):
        with self.assertRaisesRegex(claim.Refused, why):
            args[0](*args[1:])

    def test_one_holder(self):
        claim.take(self.repo("one"), "scripts", "the first")
        self.refused(claim.take, self.repo("two"), "scripts", "the second", why="held by one.*the first")
        claim.take(self.repo("one"), "scripts", "another goal")
        self.assertIn("another goal", claim.board(self.repo("two"))[0])
        self.assertNotIn("you", claim.board(self.repo("two"))[0])
        self.assertIn("you", claim.board(self.repo("one"))[0])
        self.refused(claim.release, self.repo("two"), "scripts")
        claim.release(self.repo("one"), "scripts")
        claim.take(self.repo("two"), "scripts", "the second")

    def test_not_under_another_name(self):
        claim.take(self.repo("one"), "scripts", "Run the menus' scripts")
        self.refused(claim.take, self.repo("two"), "menus", "Running a mission's scripts", why="also about")
        claim.take(self.repo("two"), "menus", "Draw a script of menus")
        claim.take(self.repo("two"), "menus", "interpret")
        claim.release(self.repo("one"), "scripts")
        claim.take(self.repo("two"), "menus", "Running a mission's scripts")

    def test_bad_takes(self):
        for name, goal in (("nothing", "x"), ("shared", "x"), ("../x", "x"), ("menus", " ")):
            self.refused(claim.take, self.repo("one"), name, goal)
        self.git("checkout", "-q", "--detach", at=self.top / "one")
        self.refused(claim.take, self.repo("one"), "menus", "x", why="no branch")

    def test_race(self):
        for _ in range(5):
            takers = [subprocess.Popen([sys.executable, TOOL, "take", "menus", "x"], cwd=self.top / tree, stdout=subprocess.PIPE,
                                       stderr=subprocess.DEVNULL, text=True) for tree in ("main", "one", "two")]
            done = [(taker.communicate()[0], taker.returncode) for taker in takers]
            self.assertEqual(sorted(code for _, code in done), [0, 1, 1], done)
            (self.top / "main/.git/claims/menus.json").unlink()

    def test_takes_wait_for_each_other(self):
        with self.repo("one").locked():
            taker = subprocess.Popen([sys.executable, TOOL, "take", "menus", "x"], cwd=self.top / "two", stdout=subprocess.DEVNULL)
            with self.assertRaises(subprocess.TimeoutExpired):
                taker.wait(0.5)
        self.assertEqual(taker.wait(10), 0)

    def test_guard(self):
        self.assertEqual(claim.guard(self.repo("one")), [])
        for file in ("src/script/new.cpp", "src/odd.cpp", "src/hub.cpp", "README.md", "notes.txt"):
            self.write("one", file, "x")
        self.write("one", "src/ui/a.cpp", "2")
        claim.take(self.repo("two"), "scripts", "g")
        problems = claim.guard(self.repo("one"))
        self.assertEqual(len(problems), 3, problems)
        self.assertRegex(problems[0], "src/odd.cpp: in no capability")
        self.assertRegex(problems[1], "src/script/new.cpp: scripts: held by two")
        self.assertRegex(problems[2], "src/ui/a.cpp: take menus first")
        claim.take(self.repo("one"), "menus", "g")
        self.assertEqual(len(claim.guard(self.repo("one"))), 2)
        self.assertEqual(claim.guard(self.repo("two")), [])

    def test_guard_staged_deleted_renamed(self):
        self.git("mv", "src/ui/a.cpp", "src/ui/b.cpp", at=self.top / "one")
        self.assertEqual([p.split(":")[0] for p in claim.guard(self.repo("one"))], ["src/ui/a.cpp", "src/ui/b.cpp"])

    def test_guard_merge(self):
        self.write("two", "src/script/a.cpp", "x")
        self.commit("two")
        self.write("one", "README.md", "x")
        self.commit("one")
        self.git("merge", "-q", "--no-commit", "--no-ff", "two", at=self.top / "one")
        self.assertEqual(claim.guard(self.repo("one")), [])
        self.write("one", "src/ui/own.cpp", "x")
        self.assertEqual(len(claim.guard(self.repo("one"))), 1)

    def test_lone_clone(self):
        self.git("worktree", "remove", "--force", str(self.top / "one"))
        self.git("worktree", "remove", "--force", str(self.top / "two"))
        self.write("main", "src/ui/a.cpp", "2")
        self.assertEqual(claim.guard(self.repo("main")), [])

    def test_release_only_from_main(self):
        claim.take(self.repo("one"), "menus", "g")
        self.write("one", "src/ui/new.cpp", "x")
        self.refused(claim.release, self.repo("one"), "menus", why="not on main yet")
        self.commit("one")
        self.refused(claim.release, self.repo("one"), "menus", why="src/ui/new.cpp")
        self.git("merge", "-q", "--ff-only", "one")
        claim.release(self.repo("one"), "menus")
        claim.take(self.repo("one"), "menus", "g")
        self.write("one", "src/ui/new.cpp", "y")
        claim.release(self.repo("one"), "menus", abandon=True)

    def test_break(self):
        claim.take(self.repo("one"), "menus", "g")
        self.refused(claim.break_claim, self.repo("two"), "menus", " ")
        claim.break_claim(self.repo("two"), "menus", "give it to two")
        claim.take(self.repo("two"), "menus", "g")
        self.assertEqual(json.loads((self.top / "main/.git/claims/broken.log").read_text())["words"], "give it to two")

    def test_odd_claims(self):
        claim.take(self.repo("one"), "menus", "g")
        path = self.top / "main/.git/claims/menus.json"
        path.write_text("{")
        self.assertIn("unreadable", claim.board(self.repo("two"))[0])
        self.refused(claim.take, self.repo("two"), "menus", "g")
        path.write_text(json.dumps({"owner": "one", "goal": "g", "since": 0}))
        self.assertIn("stale?", claim.board(self.repo("two"))[0])

    def test_unlisted(self):
        repo = self.repo("main")
        self.assertEqual(claim.unlisted(repo, ["src/ui/a.cpp", "README.md", "LICENSE"]), [])
        self.assertEqual(len(claim.unlisted(repo, ["src/odd.cpp"])), 1)
        self.write("main", "docs/capabilities.md", LIST + "| more | | src/ui/a* |\n")
        self.assertRegex(claim.unlisted(repo, ["src/ui/a.cpp"])[0], "menus and more")

    def hook(self, kind, tree):
        out, err = io.StringIO(), io.StringIO()
        with mock.patch("sys.stdin", io.StringIO(json.dumps({"cwd": str(self.top / tree)}))), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = claim.hook(kind)
        return code, out.getvalue(), err.getvalue()

    def test_hooks(self):
        claim.take(self.repo("one"), "scripts", "a goal")
        code, out, _ = self.hook("board", "two")
        self.assertTrue(code == 0 and "you are two" in out and "a goal" in out)
        self.write("two", "src/script/a.cpp", "x")
        self.assertEqual(self.hook("guard", "two")[0], 2)
        self.assertEqual(self.hook("guard", "two"), (0, "", ""), "once")
        self.write("two", "src/script/b.cpp", "x")
        self.assertIn("b.cpp", self.hook("guard", "two")[2])
        self.assertEqual(self.hook("guard", "one")[0], 0)
        for file in ("a", "b"):
            (self.top / f"two/src/script/{file}.cpp").unlink()
        self.assertEqual(self.hook("guard", "two")[0], 0)
        self.write("two", "src/script/a.cpp", "x")
        self.assertEqual(self.hook("guard", "two")[0], 2, "again after it was right")
        # Nothing that goes wrong in a hook stops a session: only 2 does.
        self.assertEqual(self.hook("guard", "nowhere")[0], 1)
        (self.top / "two/docs/capabilities.md").unlink()
        self.assertEqual(self.hook("guard", "two"), (0, "", ""))


if __name__ == "__main__":
    unittest.main()
