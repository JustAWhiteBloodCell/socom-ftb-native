#!/usr/bin/env python3
"""The gate for every commit: repository rules, build, tests. See CLAUDE.md."""
import os
import pathlib
import re
import subprocess
import sys

import claim

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAX_BYTES = 256 * 1024
TEXT = {".md", ".yml", ".h", ".cpp", ".py", ".sh", ".txt", ".env", ".frag", ".vert", ".comp", ".patch", ""}
# The one exception to no images: the engine's own output for the README, from tools/screenshots.py. See rule 1.
SCREENSHOT = re.compile(r"docs/screenshots/[a-z-]+\.png")
SCREENSHOTS, SCREENSHOT_BYTES, SCREENSHOT_WIDTH = 6, 512 * 1024, 800
TEXT_NAMES = {".gitignore", ".clang-format", "pre-commit"}
SETTINGS = ".claude/settings.json"  # the hooks that every session runs
# Simulation must not reach outward, and no module outside platform may use SDL.
INCLUDE_RULES = [("src/sim/", re.compile(r'#include [<"](render|platform|audio|SDL|vulkan)')),
                 ("src/disc/", re.compile(r'#include [<"](vfs|formats|convert|cache|render|platform|sim|SDL|vulkan)')),
                 ("src/vfs/", re.compile(r'#include [<"](formats|convert|cache|render|platform|sim|SDL|vulkan)')),
                 ("src/cache/", re.compile(r'#include [<"](disc|vfs|formats|convert|render|platform|sim|SDL|vulkan)')),
                 ("src/assets/", re.compile(r'#include [<"](render|platform|sim|SDL|vulkan)')),
                 ("src/convert/", re.compile(r'#include [<"](assets|render|platform|sim|SDL|vulkan)')),
                 ("src/script/", re.compile(r'#include [<"](assets|convert|cache|render|platform|sim|ui|SDL|vulkan)')),
                 ("src/ui/", re.compile(r'#include [<"](assets|convert|cache|render|platform|sim|SDL|vulkan)')),
                 ("src/render/", re.compile(r'#include [<"](platform|sim|SDL)')),
                 ("src/", re.compile(r'#include "apps/')),
                 ("src/formats/", re.compile(r'#include [<"](render|platform|sim|SDL|vulkan)'))]
NONDETERMINISM = re.compile(r"std::(random_device|chrono::\w*clock|unordered_\w+)|\b(rand|time|clock)\(")


def tracked():
    out = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
                         cwd=ROOT, check=True, capture_output=True).stdout
    return [p for p in out.decode().split("\0") if p and (ROOT / p).is_file()]


def screenshot_problem(data):
    """What is wrong with a screenshot, or None. Only the chunks that the script writes, so nothing else rides along."""
    if len(data) > SCREENSHOT_BYTES:
        return "screenshot too large"
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        return "not a PNG"
    kinds, at = [], 8
    while at < len(data):
        size = int.from_bytes(data[at:at + 4], "big")
        kinds.append(data[at + 4:at + 8])
        at += size + 12
    if at != len(data) or kinds != [b"IHDR", b"IDAT", b"IEND"]:
        return "not a PNG of tools/screenshots.py"
    if int.from_bytes(data[16:20], "big") > SCREENSHOT_WIDTH:
        return "screenshot too wide"
    return None


def lint(paths):
    problems = []
    screenshots = [p for p in paths if SCREENSHOT.fullmatch(p)]
    if len(screenshots) > SCREENSHOTS:
        problems.append(f"docs/screenshots: more than {SCREENSHOTS}")
    for rel in paths:
        path = ROOT / rel
        data = path.read_bytes()
        if rel in screenshots:
            if problem := screenshot_problem(data):
                problems.append(f"{rel}: {problem}")
            continue
        if path.suffix not in TEXT and path.name not in TEXT_NAMES and rel != SETTINGS:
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
# One compiler cache for every worktree, kept on the host (tools/build_env.sh).
SDK = ["flatpak", "run", "--allow=devel", f"--filesystem={ROOT}",
       *subprocess.run([str(ROOT / "tools" / "build_env.sh")], check=True, capture_output=True, text=True).stdout.split(),
       "--command=sh", "org.freedesktop.Sdk", "-c", 'cd "$0" && exec "$@"', str(ROOT)]
# Text only, nothing that is built or run: a commit of these alone needs the rules, not the build.
DOCS_ONLY = re.compile(r"(docs/.*\.md|README\.md)")


def only_docs(paths):
    """Whether a commit of these paths changes nothing that is built or tested."""
    return bool(paths) and all(DOCS_ONLY.fullmatch(p) for p in paths)


def staged():
    out = subprocess.run(["git", "diff", "--cached", "--name-only", "-z"], cwd=ROOT, check=True, capture_output=True).stdout
    return [p for p in out.decode().split("\0") if p]


def main():
    repo = claim.Repo(ROOT)
    problems = lint(tracked()) + claim.unlisted(repo, tracked()) + claim.guard(repo)
    for problem in problems:
        print(problem, file=sys.stderr)
    if problems:
        return 1
    # The commit hook passes --staged; the gate before main never does, so it always builds.
    if "--staged" in sys.argv[1:] and only_docs(staged()):
        print("only docs staged: rules checked, build and tests skipped")
        return 0
    # The tests share nothing, so they run side by side: the slowest sets the time, not the sum.
    jobs = str(max(2, (os.cpu_count() or 4) // 2))
    ok = (run(*SDK, "cmake", "-S", ".", "-B", "build/check-sdk", "-G", "Ninja", "-DSOCOM_SANITIZE=ON")
          and run(*SDK, "cmake", "--build", "build/check-sdk")
          and run(*SDK, "ctest", "--test-dir", "build/check-sdk", "--output-on-failure", "-j", jobs)
          and run(sys.executable, "-m", "unittest", "discover", "-s", "tools/harness", "-p", "test_*.py")
          and run(sys.executable, "-m", "unittest", "discover", "-s", "tools", "-p", "test_*.py"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
