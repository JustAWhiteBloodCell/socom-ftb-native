#!/usr/bin/env python3
"""The gate for every commit: repository rules, build, tests. See CLAUDE.md."""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAX_BYTES = 256 * 1024
TEXT = {".md", ".h", ".cpp", ".py", ".sh", ".txt", ".env", ".frag", ".vert", ".comp", ".patch", ""}
TEXT_NAMES = {".gitignore", ".clang-format", "pre-commit"}
# Simulation must not reach outward, and no module outside platform may use SDL.
INCLUDE_RULES = [("src/sim/", re.compile(r'#include [<"](render|platform|audio|SDL|vulkan)')),
                 ("src/disc/", re.compile(r'#include [<"](vfs|formats|convert|cache|render|platform|sim|SDL|vulkan)')),
                 ("src/vfs/", re.compile(r'#include [<"](formats|convert|cache|render|platform|sim|SDL|vulkan)')),
                 ("src/cache/", re.compile(r'#include [<"](disc|vfs|formats|convert|render|platform|sim|SDL|vulkan)')),
                 ("src/assets/", re.compile(r'#include [<"](render|platform|sim|SDL|vulkan)')),
                 ("src/convert/", re.compile(r'#include [<"](assets|render|platform|sim|SDL|vulkan)')),
                 ("src/render/", re.compile(r'#include [<"](platform|sim|SDL)')),
                 ("src/formats/", re.compile(r'#include [<"](render|platform|sim|SDL|vulkan)'))]
NONDETERMINISM = re.compile(r"std::(random_device|chrono::\w*clock|unordered_\w+)|\b(rand|time|clock)\(")


def tracked():
    out = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
                         cwd=ROOT, check=True, capture_output=True).stdout
    return [p for p in out.decode().split("\0") if p and (ROOT / p).is_file()]


def lint(paths):
    problems = []
    for rel in paths:
        path = ROOT / rel
        data = path.read_bytes()
        if path.suffix not in TEXT and path.name not in TEXT_NAMES:
            problems.append(f"{rel}: file type not on the allow list (no game data, no binaries)")
            continue
        if len(data) > MAX_BYTES or b"\0" in data:
            problems.append(f"{rel}: too large or binary")
            continue
        text = data.decode("utf-8")
        for prefix, rule in INCLUDE_RULES:
            if rel.startswith(prefix) and rule.search(text):
                problems.append(f"{rel}: forbidden include ({rule.search(text).group(0)})")
        if rel.startswith("src/sim/") and NONDETERMINISM.search(text):
            problems.append(f"{rel}: nondeterministic ({NONDETERMINISM.search(text).group(0)})")
        if rel.startswith("src/") and re.search(r"\b(TODO|FIXME|HACK)\b", text):
            problems.append(f"{rel}: put it in docs/open-items.md instead")
    return problems


def run(*cmd):
    print("+", *cmd, flush=True)
    return subprocess.run(cmd, cwd=ROOT).returncode == 0


# The host lacks development headers, so everything is built and run in the Flatpak SDK.
# devel: LeakSanitizer needs ptrace.
SDK = ["flatpak", "run", "--allow=devel", f"--filesystem={ROOT}", "--command=sh", "org.freedesktop.Sdk", "-c",
       'cd "$0" && exec "$@"', str(ROOT)]


def main():
    problems = lint(tracked())
    for problem in problems:
        print(problem, file=sys.stderr)
    if problems:
        return 1
    ok = (run(*SDK, "cmake", "-S", ".", "-B", "build/check-sdk", "-G", "Ninja", "-DSOCOM_SANITIZE=ON")
          and run(*SDK, "cmake", "--build", "build/check-sdk")
          and run(*SDK, "ctest", "--test-dir", "build/check-sdk", "--output-on-failure")
          and run(sys.executable, "-m", "unittest", "discover", "-s", "tools/harness", "-p", "test_*.py"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
