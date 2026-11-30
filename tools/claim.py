#!/usr/bin/env python3
"""Says which session works on what, so that two do not build the same thing. See docs/capabilities.md.

usage: claim.py board | take NAME GOAL | release NAME [--abandon] | break NAME "THE USER'S WORDS" | guard
"""
import contextlib
import fcntl
import fnmatch
import json
import os
import pathlib
import re
import subprocess
import sys
import time

STALE_HOURS = 12
CAPABILITIES = "docs/capabilities.md"


class Refused(Exception):
    pass


class Repo:
    def __init__(self, where="."):
        self.where = where
        self.root = pathlib.Path(self.git("rev-parse", "--show-toplevel").strip())
        self.where = self.root
        self.common = (self.root / self.git("rev-parse", "--git-common-dir").strip()).resolve()
        self.claims = self.common / "claims"
        self.me = self.git("symbolic-ref", "--quiet", "--short", "HEAD", check=False).strip()

    def git(self, *args, check=True):
        done = subprocess.run(["git", *args], cwd=self.where, capture_output=True, text=True)
        if check and done.returncode:
            raise Refused(f"git {' '.join(args)}: {done.stderr.strip()}")
        return done.stdout

    @contextlib.contextmanager
    def locked(self):
        """One at a time, so that a goal is checked against claims that stay as they are."""
        self.claims.mkdir(exist_ok=True)
        with open(self.claims / ".lock", "w") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            yield

    def names(self, *args):
        return {name for name in self.git(*args, "-z").split("\0") if name}

    def alone(self):
        return self.git("worktree", "list", "--porcelain").count("worktree /") < 2

    def capabilities(self):
        """Of the working tree: name to (entries of words, paths)."""
        out = {}
        for line in (self.root / CAPABILITIES).read_text().splitlines():
            cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
            if line.startswith("| ") and len(cells) == 3 and cells[0] != "Capability":
                out[cells[0]] = ([entry.split() for entry in cells[1].lower().split(",") if entry.strip()], cells[2].split())
        return out

    def held(self):
        out = {}
        for path in sorted(self.claims.glob("*.json")) if self.claims.is_dir() else []:
            try:
                out[path.stem] = json.loads(path.read_text())
            except FileNotFoundError:
                pass  # released meanwhile
            except ValueError:
                out[path.stem] = {"owner": "?", "goal": "unreadable claim", "since": 0}
        return out

    def changed(self):
        """What is different from HEAD or new, as git sees it, so that files written from a shell count too."""
        records = self.git("status", "--porcelain", "-z", "--no-renames", "-uall").split("\0")
        files = {record[3:] for record in records if record}
        if self.git("rev-parse", "--quiet", "--verify", "MERGE_HEAD", check=False).strip():
            # Brought in by a merge.
            files -= self.names("diff", "--name-only", "--no-renames", "HEAD...MERGE_HEAD")
        return files


def about(goal, entries):
    words = re.findall(r"[a-z0-9]+", goal.lower())
    return any(all(any(word.startswith(start) for word in words) for start in entry) for entry in entries)


def owners_of(file, capabilities):
    return [name for name, (_, paths) in capabilities.items() if any(fnmatch.fnmatchcase(file, path) for path in paths)]


def describe(name, claim):
    hours = (time.time() - claim["since"]) / 3600
    return f"{name}: held by {claim['owner']} for {hours:.1f} h{' (stale?)' if hours > STALE_HOURS else ''}: {claim['goal']}"


def board(repo):
    lines = [describe(name, claim) + (" <- you" if claim["owner"] == repo.me else "") for name, claim in repo.held().items()]
    return lines or ["nothing is held"]


def take(repo, name, goal):
    capabilities = repo.capabilities()
    if not repo.me:
        raise Refused("no branch is checked out, so there is no name to hold it under")
    if not goal.strip():
        raise Refused("say what you will do")
    if name not in capabilities or name == "shared":
        raise Refused(f"{name}: no such capability. The list is {CAPABILITIES}: {' '.join(n for n in capabilities if n != 'shared')}")
    with repo.locked():
        take_locked(repo, name, goal.strip(), capabilities)


def take_locked(repo, name, goal, capabilities):
    for other, claim in repo.held().items():
        if claim["owner"] != repo.me and other != name and about(goal, capabilities.get(other, ([], []))[0]):
            raise Refused(f"that is also about what another holds. {describe(other, claim)}")
    path, mine = repo.claims / f"{name}.json", repo.claims / f".{name}.{os.getpid()}"
    mine.write_text(json.dumps({"owner": repo.me, "goal": goal, "since": time.time()}))
    try:
        os.link(mine, path)  # all at once, and only if there is none
    except FileExistsError:
        claim = repo.held().get(name)
        if not claim or claim["owner"] != repo.me:
            raise Refused(describe(name, claim) if claim else f"{name}: just released, try again") from None
        os.replace(mine, path)  # its own: a new goal
    finally:
        mine.unlink(missing_ok=True)


def release(repo, name, abandon=False):
    claim = repo.held().get(name)
    if not claim or claim["owner"] != repo.me:
        raise Refused(f"{name}: you do not hold it")
    capabilities = repo.capabilities()
    mine = {file for file in repo.changed() if name in owners_of(file, capabilities)}
    if repo.git("rev-parse", "--quiet", "--verify", "refs/heads/main", check=False):
        mine |= {file for file in repo.names("diff", "--name-only", "refs/heads/main...HEAD") if name in owners_of(file, capabilities)}
    if mine and not abandon:
        raise Refused(f"{name}: not on main yet, so others cannot see it: {' '.join(sorted(mine)[:5])}. --abandon gives it up all the same")
    (repo.claims / f"{name}.json").unlink(missing_ok=True)


def break_claim(repo, name, words):
    claim = repo.held().get(name)
    if not claim or not words.strip():
        raise Refused(f"{name}: not held" if not claim else "give the user's words")
    with open(repo.claims / "broken.log", "a") as log:
        log.write(json.dumps({"name": name, "claim": claim, "by": repo.me, "words": words, "at": time.time()}) + "\n")
    (repo.claims / f"{name}.json").unlink(missing_ok=True)


def guard(repo):
    """What is wrong with the changes in this worktree, a line for each file."""
    if repo.alone():
        return []
    capabilities, held, problems = repo.capabilities(), repo.held(), []
    for file in sorted(repo.changed()):
        owners = owners_of(file, capabilities)
        if not owners:
            if file.startswith(("src/", "tests/", "docs/re/", "tools/")):
                problems.append(f"{file}: in no capability, add it to {CAPABILITIES}")
        elif "shared" not in owners and not any(held.get(name, {}).get("owner") == repo.me for name in owners):
            others = [describe(name, held[name]) for name in owners if name in held]
            problems.append(f"{file}: {'; '.join(others) if others else 'take ' + ' or '.join(owners) + ' first'}")
    return problems


def unlisted(repo, files):
    """Files that are in no capability, or in more than one."""
    capabilities = repo.capabilities()
    out = []
    for file in files:
        owners = owners_of(file, capabilities)
        if len(owners) > 1 or not owners and file.startswith(("src/", "tests/", "docs/re/", "tools/")):
            out.append(f"{file}: in {' and '.join(owners) or 'no capability'}, see {CAPABILITIES}")
    return out


def hook(kind):
    """For Claude Code. A fault in here must not stop anybody's work, so only a problem that was found says anything."""
    try:
        event = json.load(sys.stdin)
        repo = Repo(event.get("cwd") or ".")
        if not (repo.root / CAPABILITIES).exists():
            return 0  # a branch from before there were any
        if kind == "board":
            if not repo.alone():
                print(f"Capabilities held now (you are {repo.me or 'no branch'}; docs/capabilities.md). Before researching, planning or building, "
                      "take yours with tools/claim.py. If it is held, do not build it under another name: ask the holder.\n" + "\n".join(board(repo)))
            return 0
        problems = guard(repo)
        # Once for each set of problems, not after every command.
        seen = pathlib.Path(repo.git("rev-parse", "--path-format=absolute", "--git-dir").strip()) / "claim-guard"
        text = "\n".join(problems)
        before = seen.read_text() if seen.exists() else ""
        if text != before:
            seen.write_text(text)
            if problems:
                shown = problems[:10] + ([f"and {len(problems) - 10} more"] if len(problems) > 10 else [])
                print("Changed without holding the capability (tools/claim.py, docs/capabilities.md). Stop and take it, or if another "
                      "holds it, leave it to them:\n" + "\n".join(shown), file=sys.stderr)
                return 2
    except Exception as fault:  # noqa: BLE001
        print(f"claim.py: {fault}", file=sys.stderr)
        return 1  # shown to the user only
    return 0


def main(args):
    if args[:1] == ["hook"] and args[1:] in (["board"], ["guard"]):
        return hook(args[1])
    try:
        repo = Repo()
        match args:
            case ["board"]:
                print("\n".join(board(repo)))
            case ["take", name, goal]:
                take(repo, name, goal)
                print(f"{name} is yours ({repo.me})")
            case ["release", name] | ["release", name, "--abandon"]:
                release(repo, name, len(args) == 3)
                print(f"{name} is free")
            case ["break", name, words]:
                break_claim(repo, name, words)
                print(f"{name} is free")
            case ["guard"]:
                problems = guard(repo)
                print("\n".join(problems), end="\n" if problems else "")
                return 1 if problems else 0
            case _:
                print(__doc__, file=sys.stderr)
                return 2
    except Refused as why:
        print(f"refused: {why}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
