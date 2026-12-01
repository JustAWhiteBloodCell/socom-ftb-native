#!/usr/bin/env python3
"""Makes a folder that starts without MSYS2 (Windows) or an app that starts without Homebrew (macOS), of what is built.

usage: package.py windows BUILD FOLDER [--libraries DIR]... [--license FILE]...
       package.py macos BUILD NAME.app [--license FILE]...

It has no game content, and downloads nothing. What the programs need is brought along, with its licenses, unless every
such system has it; anything else is an error. --libraries: where DLLs are looked for, before MSYS2's. On macOS build with
-DCMAKE_EXE_LINKER_FLAGS=-Wl,-headerpad_max_install_names, as paths in the programs get longer.
"""
import argparse
import json
import os
import pathlib
import plistlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PROGRAMS = ["socom_launcher", "socom_menu", "socom_play"]
# Of every Windows 10 and 11.
WINDOWS = set("""advapi32 bcrypt bcryptprimitives cfgmgr32 combase comctl32 comdlg32 crypt32 d3d11 dbghelp dinput8 dwmapi dxgi gdi32 hid imm32
    kernel32 kernelbase msvcrt ntdll ole32 oleaut32 opengl32 powrprof propsys psapi rpcrt4 secur32 setupapi shcore shell32 shlwapi ucrtbase user32
    userenv uxtheme version winmm winusb ws2_32""".split())
MACOS = ("/usr/lib/", "/System/Library/")
LICENSE = re.compile(r"(licen[sc]e|copying|copyright|notice)", re.IGNORECASE)


class Problem(Exception):
    pass


def output(*command):
    return subprocess.run([str(word) for word in command], check=True, capture_output=True, text=True).stdout


def run(*command):
    subprocess.run([str(word) for word in command], check=True)


def keep_licenses(folder, files):
    """files: (name of what it is of, path)."""
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copy(ROOT / "LICENSE", folder / "LICENSE")
    for name, path in files:
        if not path.is_file():
            raise Problem(f"no license at {path}")
        shutil.copy(path, folder / f"{name}-{path.name}")


# Windows

def imports(path):
    return re.findall(r"^\s*DLL Name: (\S+)", output("objdump", "-p", path), re.MULTILINE)


def windows_has(name):
    name = name.lower()
    return name.startswith(("api-ms-win-", "ext-ms-")) or name.removesuffix(".dll") in WINDOWS


def msys_licenses(library):
    package = output("pacman", "-Qqo", library).strip()
    paths = [pathlib.Path(line) for line in output("pacman", "-Qlq", package).splitlines()]
    found = [(package, path) for path in paths if "licenses" in path.parts and not str(path).endswith("/") and path.is_file()]
    if not found:
        raise Problem(f"{package}, which {library.name} is of, has no license to bring along")
    return found


def windows(build, folder, libraries, licenses):
    msys = pathlib.Path(os.environ.get("MINGW_PREFIX", "/ucrt64")) / "bin"
    # What MSYS2 has goes before what the system has: the Vulkan loader is only on systems with a driver for it.
    places = [{path.name.lower(): path for path in directory.glob("*.dll")} for directory in [*libraries, msys]]
    folder.mkdir(parents=True)
    todo = []
    for program in PROGRAMS:
        shutil.copy(build / f"{program}.exe", folder)
        todo.append(build / f"{program}.exe")
    brought, missing = {}, set()
    while todo:
        user = todo.pop()
        for name in imports(user):
            if name.lower() in brought:
                continue
            found = next((place[name.lower()] for place in places if name.lower() in place), None)
            if found is not None:
                brought[name.lower()] = found
                shutil.copy(found, folder / name)
                todo.append(found)
            elif not windows_has(name):
                missing.add(f"{user.name} needs {name}")
    if missing:
        raise Problem(", ".join(sorted(missing)) + ": neither to be brought along nor on every Windows")
    files = [("given", path) for path in licenses]
    for library in brought.values():
        if library.parent == msys:
            files += msys_licenses(library)
    keep_licenses(folder / "licenses", files)
    return sorted(brought)


# macOS

def needs(path):
    """What a program or library is linked to, without itself."""
    itself = output("otool", "-D", path).splitlines()[1:]
    lines = output("otool", "-L", path).splitlines()[1:]
    found = [line.split(" (compatibility")[0].strip() for line in lines if "(compatibility" in line]
    return [name for name in found if name not in itself]


def rpaths(path):
    return re.findall(r"cmd LC_RPATH\n.*\n\s*path (.*) \(offset", output("otool", "-l", path))


def resolve(name, user, program):
    """The file that a name in user means, if there is one. Both are where they were built or installed."""
    def place(text):
        return pathlib.Path(text.replace("@loader_path", str(user.parent)).replace("@executable_path", str(program.parent)))
    if name.startswith("@rpath/"):
        candidates = [place(path) / name.removeprefix("@rpath/") for path in [*rpaths(user), *rpaths(program)]]
        candidates.append(user.parent / name.removeprefix("@rpath/"))
    else:
        candidates = [place(name)]
    return next((path for path in candidates if path.is_file()), None)


def brew_licenses(library):
    """Of the formula whose keg a library is in."""
    parts = library.resolve().parts
    if "Cellar" not in parts:
        return []
    at = parts.index("Cellar")
    formula, keg = parts[at + 1], pathlib.Path(*parts[:at + 3])
    found = [(formula, path) for path in sorted(keg.iterdir()) if path.is_file() and LICENSE.match(path.name)]
    if not found:
        raise Problem(f"{formula}, which {library.name} is of, has no license to bring along")
    return found


def macos(build, app, licenses):
    inside, frameworks = app / "Contents/MacOS", app / "Contents/Frameworks"
    resources = app / "Contents/Resources"
    for directory in (inside, frameworks, resources / "vulkan/icd.d"):
        directory.mkdir(parents=True)
    brew = pathlib.Path(output("brew", "--prefix").strip())
    # Nothing links to the driver: the Vulkan loader finds it by the file that says where it is.
    driver = brew / "opt/molten-vk/lib/libMoltenVK.dylib"
    brought = {}  # by name, where it was found
    todo, changes, missing = [], [], set()
    for program in PROGRAMS:
        todo.append((build / program, build / program, inside / program))
    todo.append((driver, build / PROGRAMS[0], frameworks / driver.name))
    brought[driver.name] = driver
    while todo:
        user, program, copy = todo.pop()
        shutil.copy(user, copy)
        copy.chmod(0o755)
        for name in needs(user):
            if name.startswith(MACOS):
                continue
            found, short = resolve(name, user, program), pathlib.PurePath(name).name
            if found is None:
                missing.add(f"{user.name} needs {name}")
                continue
            if short not in brought:
                brought[short] = found
                todo.append((found, program, frameworks / short))
            elif brought[short].resolve() != found.resolve():
                missing.add(f"{user.name} needs another {short}")
            changes.append((copy, name, f"@executable_path/../Frameworks/{short}"))
    if missing:
        raise Problem(", ".join(sorted(missing)) + ": neither to be brought along nor on every macOS")
    for library in sorted(brought):
        run("install_name_tool", "-id", f"@executable_path/../Frameworks/{library}", frameworks / library)
    for copy, before, after in changes:
        run("install_name_tool", "-change", before, after, copy)
    files = [("given", path) for path in licenses]
    for library in brought.values():
        files += brew_licenses(library)
    keep_licenses(resources / "licenses", files)
    # Of the bundle's Resources the loader reads this, and takes the path from where it lies.
    icd = next((brew / "opt/molten-vk").rglob("MoltenVK_icd.json"), None)
    if icd is None:
        raise Problem("MoltenVK has no MoltenVK_icd.json")
    told = json.loads(icd.read_text())
    told["ICD"]["library_path"] = f"../../../Frameworks/{driver.name}"
    (resources / "vulkan/icd.d/MoltenVK_icd.json").write_text(json.dumps(told, indent=1) + "\n")
    # In a bundle SDL's base path is Resources, where a program looks for the one beside it.
    for program in PROGRAMS[1:]:
        (resources / program).symlink_to(f"../MacOS/{program}")
    # What was made for the system here does not run on an older one.
    least = output("sw_vers", "-productVersion").strip().split(".")[0] + ".0"
    with open(app / "Contents/Info.plist", "wb") as out:
        plistlib.dump({"CFBundleName": "socom-me", "CFBundleDisplayName": "socom-me", "CFBundleIdentifier": "me.socom.launcher",
                       "CFBundleExecutable": PROGRAMS[0], "CFBundlePackageType": "APPL", "CFBundleVersion": "0", "CFBundleShortVersionString": "0",
                       "LSMinimumSystemVersion": least, "NSHighResolutionCapable": True}, out)
    # What is changed has to be signed anew, inside first. Ad hoc: by nobody.
    for path in [*sorted(frameworks.iterdir()), *(inside / program for program in PROGRAMS[1:]), app]:
        run("codesign", "--force", "--sign", "-", path)
    run("codesign", "--verify", "--deep", "--strict", app)
    # As it is now, not as it was meant.
    for path in [*sorted(frameworks.iterdir()), *(inside / program for program in PROGRAMS)]:
        for name in needs(path):
            if not name.startswith((*MACOS, "@executable_path/../Frameworks/")):
                raise Problem(f"{path.name} still needs {name}")
    return sorted(brought)


def main(words):
    parser = argparse.ArgumentParser(usage=__doc__)
    parser.add_argument("system", choices=["windows", "macos"])
    parser.add_argument("build", type=pathlib.Path)
    parser.add_argument("folder", type=pathlib.Path)
    parser.add_argument("--libraries", type=pathlib.Path, action="append", default=[])
    parser.add_argument("--license", type=pathlib.Path, action="append", default=[])
    given = parser.parse_args(words)
    try:
        if given.folder.exists():
            raise Problem(f"{given.folder} exists")
        brought = windows(given.build, given.folder, given.libraries, given.license) if given.system == "windows" else macos(given.build, given.folder, given.license)
    except Problem as problem:
        print(f"error: {problem}", file=sys.stderr)
        return 1
    except subprocess.CalledProcessError as problem:
        print(f"error: {' '.join(problem.cmd)}: {(problem.stderr or '').strip()}", file=sys.stderr)
        return 1
    print("brought along: " + ", ".join(brought))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
