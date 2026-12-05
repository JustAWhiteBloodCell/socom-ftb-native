#!/usr/bin/env python3
"""usage: check_mission_play.py IMAGE [BUILD] [FOLDER]

The mission language end to end, on the player's disc: `socom_mission decompile` writes the sources of FOLDER (MOUNTAIN_SP
without it) into a directory of its own, the player's start is moved 20 to the side in its insertion script's source
(`place player at (X, Y, Z)`), and `socom_mission play` compiles it and plays it without a window. The player
must stand where the disc has them when the source is played unchanged, and 20 to the side when it is moved. Then the
mission grows: a task like its first and an objective like its first that needs it by its name, in the source of its MSNd, which
must play too; and a new script, like the one that places the player, places them 40 to the side in its stead, called by it
where it placed them, from a block that runs when it is called (mode 0x102), as the game wants (docs/re/story.md). Last, a
group like the first and an area of it alone, with people: there must be more of them than the disc has. And a map like
the first, in the source of its AIMm, which must play. BUILD is the
directory of the programs, build/release without it; nothing is written but below a temporary directory.
"""
import os
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

# One step of play is enough: the player stands where the mission begins them before anything moves them.
STEPS = ["--picture", "picture.ppm", "--do", "1,0,0,-", "--no-sound", "--people", "none"]
MOVED = 20.0


def run(words, cwd, env, people=False):
    done = subprocess.run(words, cwd=cwd, env=env, capture_output=True, text=True, timeout=600)
    found = re.search(r"^at (\S+) (\S+) (\S+)$", done.stdout, re.M)
    count = re.search(r"^people (\d+)$", done.stdout, re.M)
    if done.returncode != 0 or not found or not count:
        sys.exit(f"{' '.join(map(str, words))}: ended with {done.returncode}\n{done.stdout}{done.stderr}")
    return int(count.group(1)) if people else tuple(float(v) for v in found.groups())


def start_of(path):
    """The insertion script's place of the player, with its x."""
    text = path.read_text()
    found = re.search(r"place player at \((-?[0-9.]+), ", text)
    if not found:
        return None
    return text, found


def main():
    if len(sys.argv) not in (2, 3, 4):
        sys.exit(__doc__)
    image = pathlib.Path(sys.argv[1]).resolve()
    build = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "build/release").resolve()
    folder = sys.argv[3] if len(sys.argv) > 3 else "MOUNTAIN_SP"
    with tempfile.TemporaryDirectory() as temporary:
        at = pathlib.Path(temporary)
        env = {**os.environ, "XDG_CACHE_HOME": str(at / "cache"), "XDG_DATA_HOME": str(at / "data")}
        sources = at / "missions"
        done = subprocess.run([build / "socom_mission", "decompile", image, folder, "--into", sources], env=env, capture_output=True, text=True, timeout=600)
        if done.returncode != 0:
            sys.exit(f"decompile ended with {done.returncode}\n{done.stderr}")
        starts = [(path, start_of(path)) for path in sorted(sources.glob("*_INS-*.ZANM.mission"))]
        starts = [(path, found) for path, found in starts if found]
        if not starts:
            sys.exit(f"no insertion script of {folder} places the player")
        path, (text, found) = starts[0]
        moved = repr(struct.unpack("<f", struct.pack("<f", float(found.group(1)) + MOVED))[0])
        edited = path.with_name("moved.mission")
        edited.write_text(text[:found.start(1)] + moved + text[found.end(1):])

        missions = sorted(sources.glob("SP-*.MSNd.mission"))
        if not missions:
            sys.exit(f"{folder} has no mission")
        mission = missions[0].read_text()
        tasks, objectives = mission.find("\ntasks {\n"), mission.find("\nobjectives {\n")
        count = mission[tasks:mission.find("\n}\n", tasks)].count("\n\ttask {")
        grown = missions[0].with_name("grown.mission")
        mission = mission[:mission.find("\n}\n", tasks) + 1] + "\ttask grown_task like @0 {\n\t}\n" + mission[mission.find("\n}\n", tasks) + 1:]
        end = mission.find("\n}\n", objectives) + 1
        grown.write_text(mission[:end] + "\tobjective like @0 {\n\t\tneeds [[grown_task]]\n\t}\n" + mission[end:])

        # A group like the first, and an area that has it alone, as many of it as the first area has.
        mission = missions[0].read_text()
        groups_at, areas_at = mission.find("\ngroups {\n"), mission.find("\nareas {\n")
        group_count = mission[groups_at:mission.find("\n}\n", groups_at)].count("\n\tgroup {")
        for section, record in sorted(((areas_at, "\tarea like @0 {\n\t\tgroups [[grown_group]]\n\t}\n"), (groups_at, "\tgroup grown_group like @0 {\n\t}\n")), reverse=True):
            end = mission.find("\n}\n", section) + 1
            mission = mission[:end] + record + mission[end:]
        crowded = missions[0].with_name("crowded.mission")
        crowded.write_text(mission)

        maps = sorted(sources.glob("SP-*.AIMm.mission"))
        if not maps:
            sys.exit(f"{folder} has no maps")
        mapped = maps[0].with_name("mapped.mission")
        mapped.write_text(maps[0].read_text() + "\nmap like @0 {\n}\n")

        # The script that places the player, as a new one of its own that it calls where it placed them.
        script = text.rfind("\nscript @", 0, found.start(1)) + 1
        script_end = text.find("\n}\n", script) + 3
        old = text[script:script_end]
        number = old[len("script @"):old.index(" {")]
        line_start = old.rfind("\n", 0, old.index("place player at")) + 1
        line_end = old.index("\n", line_start) + 1
        place = old[line_start:line_end]
        x = found.group(1)
        far = repr(struct.unpack("<f", struct.pack("<f", float(x) + 2 * MOVED))[0])
        new = old.replace(f"script @{number} {{", f"script grown_start like @{number} {{", 1).replace(place, place.replace(f"({x},", f"({far},", 1), 1)
        new = new[:new.index("]", new.index("\tsymbols ["))] + " grown_start" + new[new.index("]", new.index("\tsymbols [")):]
        header = new.rfind("\tsequence ", 0, new.index("place player at"))
        new = new[:header] + re.sub(r"mode 0x[0-9A-F]+", "mode 0x102", new[header:new.index("\n", header)], count=1) + new[new.index("\n", header):]
        indent = place[:len(place) - len(place.lstrip("\t"))]
        old_calling = old.replace(place, indent + "call grown_start\n", 1)
        old_calling = old_calling[:old_calling.index("]", old_calling.index("\tsymbols ["))] + " grown_start" + old_calling[old_calling.index("]", old_calling.index("\tsymbols [")):]
        scripted = text[:script] + old_calling + text[script_end:]
        scripted = scripted[:scripted.index("]", scripted.index("\nsymbols ["))] + " grown_start" + scripted[scripted.index("]", scripted.index("\nsymbols [")):]
        newscript = path.with_name("script.mission")
        newscript.write_text(scripted + "\n" + new)

        disc = run([build / "socom_play", image, folder, "--no-overrides", *STEPS], at, env)
        same = run([build / "socom_mission", "play", image, path, *STEPS], at, env)
        there = run([build / "socom_mission", "play", image, edited, *STEPS], at, env)
        larger = run([build / "socom_mission", "play", image, grown, *STEPS], at, env)
        other = run([build / "socom_mission", "play", image, newscript, *STEPS], at, env)
        crowd = [*STEPS[:STEPS.index("--people")], "--people", "1"]
        many = run([build / "socom_play", image, folder, "--no-overrides", *crowd], at, env, people=True)
        more = run([build / "socom_mission", "play", image, crowded, *crowd], at, env, people=True)
        wider = run([build / "socom_mission", "play", image, mapped, *STEPS], at, env)
        print(f"{path.name}: the disc's start at {disc[0]:.2f}, the unchanged source's {same[0]:.2f}, the moved one's {there[0]:.2f}")
        failures = []
        if same != disc:
            failures.append(f"the unchanged source plays elsewhere: {same} for {disc}")
        if abs(there[0] - disc[0] - MOVED) > 0.01 or there[1:] != disc[1:]:
            failures.append(f"the moved source does not stand {MOVED} to the side: {there} for {disc}")
        if larger != disc:
            failures.append(f"the grown mission plays elsewhere: {larger} for {disc}")
        else:
            print(f"{grown.name}: task {count} and an objective that needs it added, and played")
        if abs(other[0] - disc[0] - 2 * MOVED) > 0.01 or other[1:] != disc[1:]:
            failures.append(f"the new script does not place the player {2 * MOVED} to the side: {other} for {disc}")
        else:
            print(f"{newscript.name}: a new script like @{number} placed the player at {other[0]:.2f}")
        if more <= many:
            failures.append(f"a new group and area bring nobody: {more} people for {many}")
        else:
            print(f"{crowded.name}: group {group_count} and an area of it alone added: {more} people for the disc's {many}")
        if wider != disc:
            failures.append(f"with a map more the player stands elsewhere: {wider} for {disc}")
        else:
            print(f"{mapped.name}: a map like the first added, and played")
        for failure in failures:
            print("FAIL", failure)
        return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
