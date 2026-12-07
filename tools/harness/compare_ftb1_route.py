#!/usr/bin/env python3
"""Walk CHILE_VILLAGE's way from the start to the village in the game and in the engine, both steered to the same points
by the same rule, and compare the two ways (docs/re/missions-ftb1.md, "Walking to the village").

usage: compare_ftb1_route.py FTB1_ISO SIM_RUN [STATE]
STATE is a saved state in WORK/states with the player free at (1985, -70.5, 2435) (qa-ftb1-o39-free.ppst). The game's
hints pause it; the script presses cross when the player has not moved for two turns, and those turns are left out of the
comparison. sim_run has the level's collision only, no people. Runs sim_run in the Flatpak SDK. Compares numbers only.
"""
import math
import pathlib
import struct
import subprocess
import sys

from psp import ROOT, WORK, launch
from watch_gameplay_common import Claims, stick

POSITION = 0x08D55360  # gameplay-player.md, "Fireteam Bravo 1"
LEVEL = "PSP_GAME/USRDIR/RUN/CHILE_VILLAGE/ISLAND_V.ZDB"
START, YAW, CROUCHED = (1985.0, -70.5, 2435.0), 1.5707963, 1
# Found by a search over the level's ground: north along x 2148, then east along z 2664, past the first two guards' route.
WAY = [(2112, 2452), (2145, 2500), (2148, 2610), (2196, 2660), (2300, 2664), (2450, 2664), (2600, 2672)]
TURN = 6  # steps of 1/60 s between looks at the stick
NEAR = 15  # a point is reached this near


class Steer:
    """Steers by the way last gone, as the facing matrix is not steady while walking."""

    def __init__(self):
        self.last, self.heading, self.next, self.reached = START, math.pi / 2, 0, []

    def stick(self, at, steps):
        while self.next < len(WAY) and math.hypot(WAY[self.next][0] - at[0], WAY[self.next][1] - at[2]) < NEAR:
            self.reached.append(steps)
            self.next += 1
        if self.next == len(WAY):
            return None
        if math.hypot(at[0] - self.last[0], at[2] - self.last[2]) > 0.5:
            self.heading = math.atan2(at[0] - self.last[0], at[2] - self.last[2])
        self.last = at
        off = math.degrees(math.remainder(math.atan2(WAY[self.next][0] - at[0], WAY[self.next][1] - at[2]) - self.heading, 2 * math.pi))
        return round(max(-1.0, min(1.0, -off / 30)) * 4) / 4  # stick right turns toward lower headings


def in_game(disc, state):
    steer, way, steps = Steer(), [], 0
    with launch(disc, stopped=True, graphics="null") as psp:
        psp.load(state)
        stick(psp)
        psp.run_for(16_667 * 3)
        still = 0
        while steps < 3600:
            at = struct.unpack("<3f", psp.read(POSITION, 12))
            if way and at == way[-1]:
                still += 1
                if still >= 2:
                    psp.client.send("input.buttons.press", button="cross", duration=4)
                    psp.status()
                    still = 0
                psp.run_for(16_667 * TURN)
                continue
            still = 0
            way.append(at)
            x = steer.stick(at, steps)
            if x is None:
                break
            stick(psp, x, 1.0)
            psp.run_for(16_667 * TURN)
            steps += TURN
        stick(psp)
    return way, steer.reached


def byte(v):
    return int(min(255, max(0, 128 + math.copysign(round(abs(v) * 127), v))))


def in_engine(disc, program):
    run = subprocess.Popen(["flatpak", "run", "--allow=devel", f"--filesystem={ROOT}", f"--filesystem={disc}:ro", "--env=XDG_CACHE_HOME=/tmp",
                            "--command=stdbuf", "org.freedesktop.Sdk", "-oL", str(program.resolve()), str(disc), LEVEL, *map(str, START), str(YAW),
                            str(CROUCHED)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
    steer, way, steps, at = Steer(), [], 0, START
    while steps < 3600:
        way.append(at)
        x = steer.stick(at, steps)
        if x is None:
            break
        run.stdin.write(f"{TURN} {byte(x)} {byte(-1.0)} 0 0 0 0\n")
        run.stdin.flush()
        for _ in range(TURN):
            line = run.stdout.readline().split()
        at = tuple(float(v) for v in line[1:4])
        steps += TURN
    run.stdin.close()
    run.wait()
    return way, steer.reached


def main(disc, program, state):
    claims = Claims()
    game, game_reached = in_game(disc, state)
    own, own_reached = in_engine(disc, program)
    print("  reported: steps to each point, game", game_reached, "engine", own_reached)
    print("  reported: ends, game", [round(v, 1) for v in game[-1]], "engine", [round(v, 1) for v in own[-1]])
    claims.check(len(game_reached) == len(WAY), f"the game's player reaches the village ({len(game_reached)} of {len(WAY)} points)")
    claims.check(len(own_reached) == len(WAY), f"the engine's does ({len(own_reached)} of {len(WAY)} points)")
    apart = [min(math.dist((p[0], p[2]), (q[0], q[2])) for q in game) for p in own]
    high = [abs(p[1] - min(game, key=lambda q: math.dist((p[0], p[2]), (q[0], q[2])))[1]) for p in own]
    claims.check(max(apart) < 20 and sorted(apart)[len(apart) // 2] < 5,
                 f"the engine's way keeps to the game's: at most {max(apart):.1f} from it, half within {sorted(apart)[len(apart) // 2]:.1f}")
    claims.check(max(high) < 3, f"at the game's heights: at most {max(high):.1f} apart")
    # The step a hint comes in counts as moving though it is partly paused, so the game's times run a little long.
    late = max((g - e for g, e in zip(game_reached, own_reached)), default=0)
    claims.check(-12 <= late <= 60, f"each point reached at about the same time: the game at most {late} steps later")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    sys.exit(main(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]),
                  WORK / "states" / (sys.argv[3] if len(sys.argv) == 4 else "qa-ftb1-o39-free.ppst")))
