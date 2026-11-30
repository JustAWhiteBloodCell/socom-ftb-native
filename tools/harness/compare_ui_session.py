#!/usr/bin/env python3
"""Compare the engine's menus with PPSSPP's while they open and close each other. Takes an FTB2 ISO, its extracted files and the
socom_ui_play program.

    compare_ui_session.py ISO DIRECTORY SOCOM_UI_PLAY WALK|all

Needs the states that watch_ui_menus.py makes. The engine opens the first movie of a walk and gets the same presses; which movies
follow is up to the movies. All draws of every frame are compared, in order. Variables of scripts are given once, at the start; texts of
the program's variables as they are drawn.
"""
import collections
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

from compare_ui_play import BITS, LIBRARY, PREFIXES, TEXT, given, record, same
from psp import ROOT, HarnessError, launch
sys.path.insert(0, str(ROOT / "tools" / "re"))
from check_gameplay_script import BLOCK_HEADER, animations, blocks, locals_of, symbols  # noqa: E402
from check_gameplay_zrdr import entries  # noqa: E402
from watch_ui_common import STATES, Claims, libraries, movie, placements

# state, what is pressed at which frame, frames, the first movie
WALKS = {
    "extras": ("ui-saved", {2: "cross", 100: "down", 120: "down", 140: "down", 160: "cross", 250: "cross", 280: "down", 300: "down", 320: "circle", 350: "circle",
                            450: "down"}, 480, "lobby_Main"),
    "profile": ("ui-saved", {2: "cross", 100: "up", 130: "cross", 220: "down", 250: "cross", 300: "down", 330: "right", 360: "circle", 400: "circle"}, 500, "lobby_Main"),
    "popup": ("ui-saved", {2: "cross", 100: "up", 130: "cross", 230: "right", 260: "right", 300: "cross", 330: "down", 350: "down", 380: "cross", 430: "left",
                           450: "right", 470: "cross", 500: "down", 530: "circle"}, 600, "lobby_Main"),
    "yes": ("ui-saved", {2: "cross", 100: "up", 130: "cross", 230: "right", 260: "right", 300: "cross", 330: "down", 350: "down", 380: "cross", 430: "left",
                         450: "cross"}, 560, "lobby_Main"),
    "campaign": ("ui-campaign", {2: "circle", 60: "circle", 140: "cross", 300: "cross", 340: "right", 370: "down", 400: "left", 430: "up"}, 480, "lobby_Main"),
    "missions": ("ui-campaign", {2: "circle", 60: "circle", 140: "cross", 300: "cross"} | {360 + 40 * i: way for i, way in enumerate(
        "right right right right up up right right right left left down down".split())}, 900, "lobby_Main"),
    "lobby": ("ui-campaign", {2: "circle", 60: "circle", 140: "cross", 300: "cross", 400: "cross", 520: "cross", 640: "cross", 720: "cross", 760: "down", 790: "down",
                              820: "down", 850: "up", 880: "circle", 920: "right", 980: "cross", 1010: "down", 1040: "circle", 1080: "right", 1200: "right"}, 1320, "lobby_Mission"),
}
# Read off the bars of the options, in hundredths of their full width, so the bars themselves prove nothing.
OPTIONS = {"uivar_MUSIC_VOLUME": 85, "uivar_DIALOG_VOLUME": 100, "uivar_SOUND_VOLUME": 100, "uivar_STICK_SENSITIVITY": 64, "uivar_STICK_DEADZONE": 20}
LATE, POPUP = 1, 0x8737774D
# Walks in which the engine runs the menus' scripts too.
SCRIPTED = {"yes", "campaign", "missions", "lobby"}
# And in which the map's own script is replaced, in both, by one that sets all missions to be played.
UNLOCKED, MAP_SCRIPT = {"missions"}, "OpsMapVO"
# What the engine has to know itself in those walks.
OWN = tuple("MissionInfo_" + what for what in "Name Terrain Description LongDescription IntelDossier IntelTextureCaption DeployText".split()) + tuple("armory_" + what for what in (
    "primaryWeaponName secondaryWeaponName equipName1 equipName2 equipName3 quantityEq1 quantityEq2 quantityEq3 primAttachName1 primAttachName2 secAttachName".split()))
MISSIONS = "P1a P2a P2b P2c P3a P4a P4b P5a P6a P7a P7b P7c P7d P8a".split()
# The lobby of a mission is opened by itself, as by the map.
AFTER_MAP = ["call OpsMap_SetMission P1a 0", f"start {MAP_SCRIPT}"]
# How many frames of the first movie have not been seen: in the first one that is drawn it is further.
AHEAD = {"lobby": 1}
# Frames that differ, not understood: docs/re/ui-menus.md.
UNLIKE = {"extras": 2, "popup": 1, "campaign": 1, "missions": 1}


def main(disc, directory, program, only=None):
    claims, libs = Claims(), libraries(directory)
    with tempfile.TemporaryDirectory(dir=ROOT / ".harness") as work, launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for name, (state, presses, count, first) in WALKS.items():
            if only and name != only:
                continue
            psp.load(STATES / f"{state}.ppst")
            psp.client.call("input.buttons.send", buttons=dict.fromkeys(BITS, False))
            if name in UNLOCKED:
                unlock(psp, directory)
            lib, frames = record(psp, presses, count, libs)
            compare(claims, lib, frames, presses, name, first, program, disc, pathlib.Path(work))
    return claims.done()


def unlock(psp, directory):
    """Writes other commands over those of the map's script: REGION_CMD for each mission, and a text of nothing over the rest."""
    data = next(p for p in pathlib.Path(directory).rglob("*") if p.name.upper() == "UI_FLASH.ZDB").read_bytes()
    _, entry = next(iter(entries(data, b"ZANM")))
    names = symbols(entry)
    script = next(a for a in animations(entry) if names[locals_of(entry, a)[1]] == zlib.crc32(MAP_SCRIPT.encode()))
    at, length = next(iter(blocks(entry, script)))
    old = entry[at + BLOCK_HEADER:at + length]
    memory = psp.read(0x08800000, 0x1800000)
    if memory.count(old) != 1:
        raise HarnessError(f"the map's script is {memory.count(old)} times in memory")
    new = b"".join(struct.pack("<4I", 0x0040005A, zlib.crc32(m.encode()), 0xFFFFFFFF, 1) for m in MISSIONS)
    rest = len(old) - len(new)
    new += struct.pack("<4I", rest // 4 << 20 | 0x7E, 0, 0, 0xFFFFFFFF) + bytes(rest - 16)
    psp.write(0x08800000 + memory.find(old), new)


def compare(claims, lib, frames, presses, walk, first, program, disc, work):
    number = next(i for i, m in enumerate(lib.movies) if m.hash == movie(first))
    begin = next(n for n, (seen, *_) in enumerate(frames) if number in seen)
    places = collections.defaultdict(set)
    for i, film in enumerate(lib.movies):
        if any(i in seen for seen, *_ in frames):
            for kind, index, m, _ in placements(film, film.main):
                if kind == TEXT and film.texts[index][0] != 0xFFFF:
                    variable = film.strings[film.texts[index][0]:].split(b"\0")[0].decode()
                    variable = variable.removeprefix("local_") if variable.removeprefix("local_").split("_")[0] in PREFIXES else variable
                    if variable.split("_")[0] in PREFIXES and not variable.startswith("popup_") and not (walk in SCRIPTED and variable in OWN):
                        places[i, variable].add((m[4], m[5] + film.texts[index][5]))
    script = [f"host {p}" for p in PREFIXES if p != "popup"] + (["scripts", "start ResetCampaignData"] if walk in SCRIPTED else []) + (
        [f"unlock {MAP_SCRIPT} {' '.join(MISSIONS)}"] if walk in UNLOCKED else []) + (AFTER_MAP if walk == "lobby" else []) + [f"session {first}"] + [f"give {k} {v}" for k, v in OPTIONS.items()]
    values = {}
    for i, film in enumerate(lib.movies):
        if any(i in seen for seen, *_ in frames):
            values |= given(film, frames[max(begin - 1, 0)][2])
    script += [f"give {k} {v}" for k, v in values.items()]
    bits = {n - begin + LATE: BITS[b] for n, b in presses.items() if n >= begin}
    if walk in ("campaign", "missions", "lobby"):
        # The state is from after the first entry into the campaign, which takes this back.
        script.append("give valve_CampaignDataReset 0")
    # A movie's own copy of such a variable is made before its text is seen.
    for (i, variable), at in places.items():
        if f"local_{variable}".encode() in lib.movies[i].strings:
            texts = (text for _, shown, *_ in frames[begin:] for (x, y), text in shown.get(i, {}).items() if any(abs(x - p) <= 10.5 and abs(y - q) <= 10.5 for p, q in at))
            script += [f"give {variable} {text}" for text in list(texts)[:1]]
    ahead = AHEAD.get(walk, 0)
    script += ["step 0"] * ahead
    for n in range(begin, len(frames)):
        for (i, variable), at in places.items():
            for (x, y), text in frames[n][1].get(i, {}).items():
                if any(abs(x - p) <= 10.5 and abs(y - q) <= 10.5 for p, q in at):
                    script.append(f"give {variable} {text}")
        script.append(f"step {bits.get(n - begin, 0):X}")
    (work / "script").write_text("\n".join(script) + "\n")
    done = subprocess.run(["flatpak", "run", f"--filesystem={ROOT}", f"--filesystem={disc}:ro", f"--command={program}", "org.freedesktop.Sdk", str(disc),
                           LIBRARY, str(work / "script")], capture_output=True, text=True)
    if done.returncode:
        raise HarnessError(done.stderr)
    ours, told = [], []
    for line in done.stdout.splitlines():
        words = line.split(" ")
        if words[0] == "frame":
            ours.append([])
        elif words[0] in ("call", "set", "problems"):
            told.append((len(ours), line))
        else:
            v = [float(w) for w in words[5:]]
            ours[-1].append((int(words[0]), tuple(map(int, words[1:5])), list(zip(v[::2], v[1::2]))))
    ours = ours[ahead:]
    theirs = [frames[n][3] for n in range(begin, len(frames))]
    good = [same(a, b) for a, b in zip(ours, theirs)]
    wrong = [n for n, ok in enumerate(good) if not ok]
    shown = []
    for seen, *_ in frames[begin:]:
        names = tuple(lib.movies[i].hash for i in seen)
        if not shown or shown[-1] != names:
            shown.append(names)
    claims.check(len(wrong) <= UNLIKE.get(walk, 0), f"{walk}: {sum(good)} of {len(good)} frames are the same draws, {len(shown)} sets of movies" + (f"; not {wrong[:12]}" if wrong else ""))
    if walk == "popup":
        there = [n for n, (seen, *_) in enumerate(frames) if any(lib.movies[i].hash == POPUP for i in seen)]
        claims.check(len(there) > 20 and there[-1] < len(frames) - 20, f"a popup is there for {len(there)} of these, with a button pressed, and goes")
    for n in wrong[:2]:
        at = next((k for k, (a, b) in enumerate(zip(ours[n], theirs[n])) if not same([a], [b])), None)
        print(f"    frame {n}: {len(ours[n])} and {len(theirs[n])} draws, the first other is {at}: "
              + ("" if at is None else f"{ours[n][at][:2]} {ours[n][at][2][:1]} against {theirs[n][at][:2]} {theirs[n][at][2][:1]}")
              + f"; PPSSPP draws {[f'{lib.movies[i].hash:08X}' for i in frames[begin + n][0]]}")
    calls = collections.Counter(line for _, line in told if line.startswith("call"))
    print(f"    asked of the program: {len(calls)} calls not answered here", flush=True)


if __name__ == "__main__":
    # All of them are minutes to most of an hour, so that has to be asked for: docs/harness.md, Footguns.
    if len(sys.argv) != 5 or sys.argv[4] not in (*WALKS, "all"):
        sys.exit(f"usage: compare_ui_session.py ISO DIRECTORY SOCOM_UI_PLAY WALK|all\n  WALK: {', '.join(WALKS)}. all is only for major milestones")
    sys.exit(main(pathlib.Path(sys.argv[1]).resolve(), sys.argv[2], pathlib.Path(sys.argv[3]).resolve(), None if sys.argv[4] == "all" else sys.argv[4]))
