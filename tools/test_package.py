import contextlib
import io
import json
import os
import pathlib
import plistlib
import subprocess
import tempfile
import unittest
from unittest import mock

import package


class Fake(unittest.TestCase):
    """The systems' own tools are not here, so made-up ones answer for them."""

    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.at = pathlib.Path(scratch.name).resolve()
        self.links, self.commands = {}, []
        for name, fake in (("output", self.output), ("run", lambda *words: self.ran([str(word) for word in words]))):
            patch = mock.patch.object(package, name, fake)
            patch.start()
            self.addCleanup(patch.stop)

    def file(self, path, text="x"):
        path = self.at / path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def ran(self, words):
        self.commands.append(words)

    def package(self, *words):
        self.told = io.StringIO()
        with contextlib.redirect_stderr(self.told), contextlib.redirect_stdout(self.told):
            return package.main([str(word) for word in words])


class Windows(Fake):
    def setUp(self):
        super().setUp()
        for program in package.PROGRAMS:
            self.file(f"build/{program}.exe")
            self.links[f"{program}.exe"] = ["KERNEL32.dll", "api-ms-win-crt-heap-l1-1-0.dll", "SDL3.dll"]
        self.links["socom_play.exe"].append("avcodec-61.dll")
        self.links["avcodec-61.dll"] = ["avutil-59.dll", "ntdll.dll"]
        self.links["SDL3.dll"] = ["libgcc_s_seh-1.dll", "USER32.dll"]
        for name in ("SDL3", "libgcc_s_seh-1", "vulkan-1", "unused"):
            self.file(f"msys/bin/{name}.dll")
        for name in ("avcodec-61", "avutil-59"):
            self.file(f"av/bin/{name}.dll")
        self.license = self.file("av/COPYING.LGPLv2.1")
        self.listed = [self.file("msys/share/licenses/some/LICENSE.txt"), self.at / "msys/share/doc/none.txt"]
        patch = mock.patch.dict(os.environ, {"MINGW_PREFIX": str(self.at / "msys")})
        patch.start()
        self.addCleanup(patch.stop)

    def output(self, *words):
        if words[0] == "objdump":
            return "".join(f"\tDLL Name: {name}\n" for name in self.links.get(pathlib.Path(words[-1]).name, []))
        if words[1] == "-Qqo":
            return "mingw-w64-ucrt-x86_64-" + pathlib.Path(words[-1]).stem + "\n"
        return "".join(f"{path}\n" for path in self.listed)

    def make(self):
        return self.package("windows", self.at / "build", self.at / "out", "--libraries", self.at / "av/bin", "--license", self.license)

    def names(self):
        return sorted(path.name for path in (self.at / "out").iterdir())

    def test_brings_what_is_needed(self):
        self.assertEqual(self.make(), 0, self.told.getvalue())
        self.assertEqual(self.names(), sorted(["SDL3.dll", "avcodec-61.dll", "avutil-59.dll", "libgcc_s_seh-1.dll", "licenses",
                                               "socom_launcher.exe", "socom_menu.exe", "socom_play.exe"]))
        licenses = {path.name for path in (self.at / "out/licenses").iterdir()}
        self.assertIn("LICENSE", licenses)
        self.assertIn("given-COPYING.LGPLv2.1", licenses)
        self.assertIn("mingw-w64-ucrt-x86_64-SDL3-LICENSE.txt", licenses)

    def test_brings_the_loader_that_windows_may_lack(self):
        self.links["socom_menu.exe"].append("VULKAN-1.dll")
        self.assertEqual(self.make(), 0)
        self.assertIn("VULKAN-1.dll", self.names())

    def test_refuses_what_is_nowhere(self):
        self.links["avutil-59.dll"] = ["other.dll"]
        self.assertEqual(self.make(), 1)
        self.assertIn("error: avutil-59.dll needs other.dll", self.told.getvalue())

    def test_refuses_without_licenses(self):
        self.listed = []
        self.assertEqual(self.make(), 1)
        self.assertIn("no license", self.told.getvalue())

    def test_refuses_a_folder_that_exists(self):
        (self.at / "out").mkdir()
        self.assertEqual(self.make(), 1)


class MacOS(Fake):
    def setUp(self):
        super().setUp()
        self.ids, self.paths = {}, {}
        brew = self.at / "brew"
        for formula, library in (("sdl3", "libSDL3.0.dylib"), ("vulkan-loader", "libvulkan.1.dylib"), ("molten-vk", "libMoltenVK.dylib")):
            path = self.file(f"brew/Cellar/{formula}/1/lib/{library}")
            self.file(f"brew/Cellar/{formula}/1/LICENSE.txt")
            self.ids[path.name] = f"{brew}/opt/{formula}/lib/{library}"
            (brew / "opt").mkdir(exist_ok=True)
            (brew / "opt" / formula).symlink_to(brew / "Cellar" / formula / "1")
        self.file("brew/Cellar/molten-vk/1/etc/vulkan/icd.d/MoltenVK_icd.json", '{"ICD": {"library_path": "elsewhere", "is_portability_driver": true}}')
        for name in ("libavcodec.61.dylib", "libavutil.59.dylib"):
            self.ids[name] = str(self.file(f"av/lib/{name}"))
        self.license = self.file("av/COPYING.LGPLv2.1")
        for program in package.PROGRAMS:
            self.file(f"build/{program}")
            self.links[program] = ["/usr/lib/libSystem.B.dylib", self.ids["libSDL3.0.dylib"]]
        self.links["socom_play"] += [self.ids["libvulkan.1.dylib"], "@rpath/libavcodec.61.dylib"]
        self.paths["socom_play"] = [str(self.at / "av/lib")]
        self.links["libavcodec.61.dylib"] = ["@loader_path/libavutil.59.dylib"]
        self.links["libMoltenVK.dylib"] = ["/System/Library/Frameworks/Metal.framework/Metal"]

    def output(self, *words):
        name = pathlib.Path(words[-1]).name
        itself = [self.ids[name]] if name in self.ids else []
        if words[0] == "brew":
            return f"{self.at / 'brew'}\n"
        if words[0] == "sw_vers":
            return "15.7.2\n"
        if words[1] == "-D":
            return "\n".join([f"{words[-1]}:", *itself]) + "\n"
        if words[1] == "-L":
            return "\n".join([f"{words[-1]}:", *(f"\t{one} (compatibility version 1.0.0, current version 1.0.0)" for one in [*itself, *self.links.get(name, [])])]) + "\n"
        return "".join(f"          cmd LC_RPATH\n      cmdsize 32\n         path {path} (offset 12)\n" for path in self.paths.get(name, []))

    def ran(self, words):
        super().ran(words)
        name = pathlib.Path(words[-1]).name
        if words[:2] == ["install_name_tool", "-id"]:
            self.ids[name] = words[2]
        elif words[:2] == ["install_name_tool", "-change"]:
            self.assertIn(words[2], self.links[name])
            self.links[name] = [words[3] if one == words[2] else one for one in self.links[name]]

    def make(self):
        return self.package("macos", self.at / "build", self.at / "x.app", "--license", self.license)

    def test_brings_what_is_needed(self):
        self.assertEqual(self.make(), 0, self.told.getvalue())
        inside = self.at / "x.app/Contents"
        self.assertEqual(sorted(path.name for path in (inside / "Frameworks").iterdir()),
                         ["libMoltenVK.dylib", "libSDL3.0.dylib", "libavcodec.61.dylib", "libavutil.59.dylib", "libvulkan.1.dylib"])
        for name in [*package.PROGRAMS, "libavcodec.61.dylib"]:
            self.assertTrue(all(one.startswith(("/usr/lib/", "@executable_path/../Frameworks/")) for one in self.links[name]), name)
        with open(inside / "Info.plist", "rb") as told:
            self.assertEqual(plistlib.load(told)["LSMinimumSystemVersion"], "15.0")

    def test_the_loader_finds_the_driver(self):
        self.make()
        icd = self.at / "x.app/Contents/Resources/vulkan/icd.d/MoltenVK_icd.json"
        told = json.loads(icd.read_text())["ICD"]
        self.assertTrue((icd.parent / told["library_path"]).resolve().is_file())
        self.assertTrue(told["is_portability_driver"])

    def test_programs_are_where_the_launcher_looks(self):
        self.make()
        for program in ("socom_menu", "socom_play"):
            self.assertTrue((self.at / "x.app/Contents/Resources" / program).is_file())

    def test_licenses(self):
        self.make()
        self.assertEqual({path.name for path in (self.at / "x.app/Contents/Resources/licenses").iterdir()},
                         {"LICENSE", "given-COPYING.LGPLv2.1", "sdl3-LICENSE.txt", "vulkan-loader-LICENSE.txt", "molten-vk-LICENSE.txt"})

    def test_signs_after_all_changes_and_the_app_last(self):
        self.make()
        kinds = [words[0] for words in self.commands]
        self.assertLess(max(i for i, kind in enumerate(kinds) if kind == "install_name_tool"), kinds.index("codesign"))
        signed = [words[-1] for words in self.commands if words[:2] == ["codesign", "--force"]]
        self.assertEqual(signed[-1], str(self.at / "x.app"))

    def test_refuses_what_is_nowhere(self):
        self.links["socom_menu"].append("@rpath/libother.dylib")
        self.assertEqual(self.make(), 1)
        self.assertIn("error: socom_menu needs @rpath/libother.dylib", self.told.getvalue())

    def test_refuses_two_of_a_name(self):
        self.links["socom_menu"].append(str(self.file("elsewhere/libSDL3.0.dylib")))
        self.assertEqual(self.make(), 1)
        self.assertIn("another libSDL3.0.dylib", self.told.getvalue())

    def test_refuses_what_was_not_changed(self):
        self.ran = lambda words: None
        with mock.patch.object(package, "run", lambda *words: None):
            self.assertEqual(self.make(), 1)
        self.assertIn("still needs", self.told.getvalue())

    def test_refuses_without_licenses(self):
        (self.at / "brew/Cellar/sdl3/1/LICENSE.txt").unlink()
        self.assertEqual(self.make(), 1)
        self.assertIn("sdl3", self.told.getvalue())


class Codec(unittest.TestCase):
    """As far as it goes without downloading anything: with made-up programs before the system's."""

    def run_with(self, **programs):
        with tempfile.TemporaryDirectory() as where:
            at = pathlib.Path(where)
            for name, text in programs.items():
                (at / name).write_text("#!/bin/sh\n" + text)
                (at / name).chmod(0o755)
            done = subprocess.run([pathlib.Path(__file__).parent / "codec.sh", at / "prefix"], env={**os.environ, "PATH": f"{at}:{os.environ['PATH']}"},
                                  capture_output=True, text=True)
            return done.returncode, done.stdout + done.stderr

    def test_tells_which_step_failed(self):
        code, told = self.run_with(curl="echo no such host\nexit 6\n")
        self.assertEqual(code, 1)
        self.assertIn("error: codec: download failed", told)
        self.assertIn("no such host", told)

    # What the checksum's program is called, and what it adds, differs.
    DOWNLOAD = 'while [ "$1" != -o ]; do shift; done\necho made up >"$2"\n'

    def test_refuses_another_file(self):
        code, told = self.run_with(curl=self.DOWNLOAD)
        self.assertEqual(code, 1)
        self.assertIn("error: codec: checksum 01: another file: ", told)

    def test_takes_a_checksum_in_either_form(self):
        for after in ("  -", ""):
            code, told = self.run_with(curl=self.DOWNLOAD, sha256sum=f'echo "de668509caf9e35e3cd162473441fdb29538c6d96ed080292b3cf9e6fc5d558f{after}"\n', tar="echo not an archive\nexit 1\n")
            self.assertEqual(code, 1)
            self.assertIn("codec: checksum\n", told)
            self.assertIn("error: codec: unpack 01: not an archive", told)


if __name__ == "__main__":
    unittest.main()
