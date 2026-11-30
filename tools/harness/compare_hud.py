#!/usr/bin/env python3
"""Compare the engine's HUD movies with PPSSPP's in a mission. Takes an FTB2 ISO, its extracted files and the socom_ui_play program.

    compare_hud.py ISO DIRECTORY SOCOM_UI_PLAY

Needs the states that watch_gameplay_state.py makes. Health is written into the game's memory and a button changes the stance; the engine is told
the same at the frames that fit. How hidden the two are comes from PPSSPP's draws, as are names and ammunition.
"""
import pathlib
import struct
import subprocess
import sys
import tempfile

from compare_ui_play import BITS, COLOR, record
from compare_ui_session import libraries
from psp import ROOT, HarnessError, launch
from watch_gameplay_common import STAND
from watch_ui_common import Claims, movie, u32
from watch_ui_hud import CHARACTERS, HEALTH

LIBRARY = "PSP_GAME/USRDIR/RUN/FLASH.ZDB"
NAMES = ("weaponinfobox", "actions", "spinfobox")
LEAD = 40
# Bars of health stand up to two units, a tenth of a pixel, beside their place from frame to frame in PPSSPP. Others are within the usual 1.5.
BAR_PLACE, PLACE = 2.5, 1.5
# Alphas of the sign for how hidden someone is, and the frame of its clip, of 36.
HIDDEN = {255: 9, 248: 10, 234: 12, 219: 14, 205: 16, 191: 18, 184: 19, 177: 20, 170: 22, 155: 23, 148: 24, 141: 26, 127: 27, 120: 28, 113: 29, 106: 31, 91: 32,
          84: 33, 77: 35, 70: 35.6, 63: 36}
SIGN, PLAYER_AT, MATE_AT = (255, 229, 158), 4459, 4934


def is_bar(draw):
    return draw[0] == -1 and draw[1][3] == 153 and draw[1][2] == 0 and draw[1][0] + draw[1][1] > 200


def same(a, b):
    return len(a) == len(b) and all(
        s[0] == t[0] and len(s[2]) == len(t[2]) and all(abs(p - q) <= COLOR for p, q in zip(s[1], t[1]))
        and all(abs(p - q) <= (BAR_PLACE if is_bar(t) else PLACE) for x, y in zip(s[2], t[2]) for p, q in zip(x, y)) for s, t in zip(a, b))


def hidden(frame, at):
    return next((HIDDEN.get(d[1][3], 28) / 36 for d in frame if d[0] == -1 and d[1][:3] == SIGN and 9300 < d[2][0][0] < 9400 and abs(d[2][0][1] - at) < 3), 1)


def main(disc, directory, program):
    claims, libs = Claims(), libraries(directory)
    has = movie("spinfobox")
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(STAND)
        psp.client.call("input.buttons.send", buttons=dict.fromkeys(BITS, False))
        psp.run_for(500_000)
        player, mate = struct.unpack("<2I", psp.read(u32(psp, CHARACTERS), 8))
        full = struct.unpack("<f", psp.read(mate + HEALTH, 4))[0]
        lib, first = record(psp, {}, 10, libs, has)
        psp.write(player + HEALTH, struct.pack("<f", 0.6))
        second = record(psp, {}, 50, libs, has)[1]
        psp.write(mate + HEALTH, struct.pack("<f", 0.2))
        third = record(psp, {5: "triangle"}, 90, libs, has)[1]
    frames = first + second + third
    drawn = {tuple(lib.movies[i].hash for i in seen) for seen, *_ in frames}
    claims.check(drawn == {tuple(movie(n) for n in NAMES)}, f"the movies are {', '.join(NAMES)} in all {len(frames)} frames")
    texts = {(round(at[0]), round(at[1])): t for seen in frames[0][1].values() for at, t in seen.items()}
    best = None
    for lag in range(3):
        for stance in range(4, 9):
            good = play(program, disc, frames, texts, full, lag, 65 + stance)
            if best is None or sum(good) > sum(best[0]):
                best = good, lag, stance
    good, lag, stance = best
    # When the game tells of how hidden someone is is not known, only when it is drawn; so not the frames in which that changes.
    signs = [(hidden(f[3], PLAYER_AT), hidden(f[3], MATE_AT)) for f in frames]
    changes = {n for n in range(1, len(frames)) if signs[n] != signs[n - 1]}
    wrong = [n for n, ok in enumerate(good) if not ok]
    claims.check(set(wrong) <= changes and len(changes) < 12, f"{sum(good)} of {len(good)} frames are the same draws, and all but those {len(changes)} in which a sign for hiding changes; "
                 f"new stance seen {stance} frames after the press, health {lag}; not {wrong[:12]}")
    # Controls: without being told, or a frame late.
    for name, shift in (("a frame later", 1), ("a frame earlier", -1)):
        other = play(program, disc, frames, texts, full, lag + shift, 65 + stance)
        claims.check(sum(other) < sum(good), f"control: told of health {name}, {sum(other)} of {len(other)}")
    return claims.done()


def play(program, disc, frames, texts, mate, lag, stance):
    script = ["hud", f"fact name {texts[7900, 4680]}", f"fact mate.name {texts[7900, 5160]}", f"fact ammunition {texts[1000, 5160]}", "fact mode 3", "fact mate.posture 1",
              f"fact mate.health {mate}"]
    for n in range(-LEAD, len(frames)):
        # It goes two frames from what is told to what is drawn.
        shown = frames[min(max(n + 2, 0), len(frames) - 1)][3]
        script += [f"fact hidden {hidden(shown, PLAYER_AT)}", f"fact mate.hidden {hidden(shown, MATE_AT)}"]
        script += ["fact health 0.6"] * (n == 10 + lag) + ["fact mate.health 0.2"] * (n == 60 + lag) + ["fact posture 1"] * (n == stance) + ["step 0"]
    with tempfile.TemporaryDirectory(dir=ROOT / ".harness") as work:
        path = pathlib.Path(work) / "script"
        path.write_text("\n".join(script) + "\n")
        done = subprocess.run(["flatpak", "run", f"--filesystem={ROOT}", f"--filesystem={disc}:ro", f"--command={program}", "org.freedesktop.Sdk", str(disc), LIBRARY, str(path)],
                              capture_output=True, text=True)
    if done.returncode:
        raise HarnessError(done.stderr)
    ours = []
    for line in done.stdout.splitlines():
        words = line.split(" ")
        if words[0] == "frame":
            ours.append([])
        else:
            v = [float(w) for w in words[5:]]
            ours[-1].append((int(words[0]), tuple(map(int, words[1:5])), list(zip(v[::2], v[1::2]))))
    return [same(a, f[3]) for a, f in zip(ours[LEAD:], frames)]


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: compare_hud.py ISO DIRECTORY SOCOM_UI_PLAY")
    sys.exit(main(pathlib.Path(sys.argv[1]).resolve(), sys.argv[2], pathlib.Path(sys.argv[3]).resolve()))
