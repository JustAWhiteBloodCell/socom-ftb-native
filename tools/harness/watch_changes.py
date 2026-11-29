#!/usr/bin/env python3
"""Check how docs/re/animations.md says the game goes from one animation to another, on the player. Takes an FTB2 ISO, its
extracted files and the folder with the states that watch_gameplay_state.py makes. Needs numpy. Compares numbers only.

Makes the player start, stop, turn round, change speed and stance. Follows the rule on its own, from the clips the game
chose, the speeds and the times of the frames, and compares the place in the turn and the share of the new pose with
what the game has in every frame.
"""
import collections
import pathlib
import struct
import sys

import numpy as np

import watch_gameplay_common as game
from psp import launch
from watch_walk import PLACES, mixed

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_actions import raw  # noqa: E402
from check_animations import blends, clips  # noqa: E402

# In the player's object: addresses of its bones, in the order of the skeleton. A bone: position at 0, the one it fades from
# at 10, rotation at 20, the one it fades from at 30.
BONES, BONE_COUNT, FIRST_BONE = 0x1140, 20, 1
FADE, FADE_BACK, FADE_PRONE = 0.15, 0.3, 0.17
NEAR = 10
PRONE = 3


class Clips:
    def __init__(self, entry):
        self.entry, self.at, self.blend = entry, {}, {}
        for at, w, _ in clips(entry):
            if w[8] & 255:
                self.at[w[9]] = at
        for parts in blends(entry).values():
            for clip, _, _ in parts:
                self.at[struct.unpack_from("<I", entry, clip + 0x24)[0]] = clip
                # The highest speed of a blend it is in. Those of one clip differ only for clips that are not seen here.
                self.blend[clip] = max(self.blend.get(clip, 0), parts[-1][2])

    def words(self, at):
        return struct.unpack_from("<24I", self.entry, at)

    def floats(self, at):
        return struct.unpack_from("<24f", self.entry, at)

    def frames(self, at):
        return self.words(at)[8] & 255

    def repeats(self, at):
        return bool(self.words(at)[22] >> 20 & 1)


def frame(psp, known):
    """What the game has for the player in one frame."""
    game.next_player_step(psp)
    ram = psp.read(game.PLAYER, 0x2400)
    mix = {}
    for place in PLACES:
        clip, weight, _, phase, _, _, rate = struct.unpack_from("<I6f", ram, place - game.PLAYER)
        if 0x08800000 <= clip < 0x0A000000 - 96 and not clip & 3:
            words = struct.unpack("<24I", psp.read(clip, 96))
            if words[9] in known.at and words[14] == 0x3F800000 and words[8] & 255:
                mix[known.at[words[9]]] = weight, phase, rate
    bones = {}
    for k, at in enumerate(struct.unpack_from(f"<{BONE_COUNT}I", ram, BONES)):
        values = np.frombuffer(ram, "<f4", 16, at - game.PLAYER).astype(float)
        bones[k] = values[8:12], values[12:16], values[0:3], values[4:7]
    return {"dt": game.f32(psp, game.FRAME_TIME), "velocity": np.array(struct.unpack_from("<3f", ram, 0x30)), "mix": mix,
            "bones": bones, "stance": ram[0x618]}


def matched(first, known):
    """{place in the list of bones: hash}, from a frame that is in a clip's pose."""
    pose = mixed(known.entry, {c: v[0] for c, v in first["mix"].items()}, next(iter(first["mix"].values()))[1])
    out = {}
    for k, (now, *_) in first["bones"].items():
        error, bone = min((min(np.abs(now - q).max(), np.abs(now + q).max()), b) for b, q in pose.items())
        if error < 3e-3:
            out[k] = bone
    return out


def share(one, known, names):
    """How much of the new pose is in what is shown, from all bones that differ enough, or None."""
    pose = mixed(known.entry, {c: v[0] for c, v in one["mix"].items()}, next(iter(one["mix"].values()))[1])
    found = []
    for k, bone in names.items():
        if bone not in pose:
            continue
        now, before, *_ = one["bones"][k]
        new = pose[bone] if pose[bone] @ before >= 0 else -pose[bone]
        now = now if now @ before >= 0 else -now
        way = new - before
        if np.linalg.norm(way) > 0.03:
            # Of the straight line between them, whose points are made to have length 1.
            x, y = now @ before / (before @ before), now @ new / (new @ new)
            c = before @ new
            b = (y - x * c) / (1 - c * c)
            a = (x - y * c) / (1 - c * c)
            found.append(b / (a + b))
    return float(np.median(found)) if len(found) >= 4 else None


def placed(one, known, bone):
    """Where the clips that are mixed put a bone."""
    out = np.zeros(3)
    for at, (weight, phase, _) in one["mix"].items():
        words = known.words(at)
        for name, keys, _, counts in struct.iter_unpack("<4I", known.entry[words[0]:words[1]]):
            if name == bone:
                p = np.frombuffer(known.entry, "<i2", counts & 0xFFFF, keys).reshape(-1, 3) / 256
                place = phase % 1 * known.frames(at)
                out += weight * (p[int(place) % len(p)] * (1 - place % 1) + p[(int(place) + 1) % len(p)] * (place % 1))
    return out


def eased(x):
    return 2 * x * x if x < 0.5 else 1 - 2 * (1 - x) ** 2


def rate_of(known, one, speed):
    return sum(w * speed / known.floats(c)[13] for c, (w, _, _) in one["mix"].items() if known.floats(c)[13])


def follow(rows, known, names, target, totals, problems, name):
    """Follows the rule through the frames of one run. target: velocity aimed at after the change, in the player's frame."""
    state = None
    changes = 0
    for i, one in enumerate(rows):
        dt = rows[i - 1]["dt"] if i else 0.0
        own = frozenset(one["mix"])
        place = next(iter(one["mix"].values()))[1]
        back = next(iter(one["mix"].values()))[2] < 0
        isblend = any(known.blend.get(c) for c in own)
        clip = next(iter(own))
        off = np.abs(one["velocity"] - target).max()
        if state is None:
            state = {"clips": own, "place": place, "elapsed": 9.0, "length": 1.0, "linear": True, "blend": isblend, "since": 9}
            continue
        restart = isblend and off >= NEAR
        if isblend and abs(off - NEAR) < 0.2:
            # What is aimed at is only known as what the speed ends at, so this close it is left to the game.
            before, now = rows[i - 1]["bones"], one["bones"]
            restart = max(np.abs(now[k][1] - before[k][0]).max() for k in now) < 1e-6
            totals["left to the game"] += 1
        if own != state["clips"]:
            changes += 1
            old = state["clips"]
            carry = all(known.repeats(c) or known.blend.get(c) for c in old | own)
            n = known.frames(clip)
            state.update(clips=own, elapsed=0.0, linear=isblend, blend=isblend)
            state["place"] = state["place"] if carry else (n - 1) / n if back else 0.0
            if isblend:
                backwards = target[2] > 0 or one["velocity"][2] > 1
                # Back from standing for a single frame, as when the speed goes through zero: as if it had gone on.
                passing = state["since"] == 1
                totals["passed through standing"] += passing
                state["length"] = FADE_PRONE if one["stance"] == PRONE else FADE_BACK if backwards and not passing else FADE
            else:
                state["length"] = known.floats(clip)[15]
            # A clip that is played once starts in the frame after, at its first frame.
            started = carry or isblend or known.repeats(clip)
            totals["carried over" if carry else "from the start"] += 1
            state["since"] = 0
        else:
            started = True
            if restart:
                state.update(elapsed=0.0, length=FADE, linear=True)
                totals["fades taken up again"] += 1
        state["elapsed"] += dt
        state["since"] += 1
        if isblend:
            highest = min(known.blend[c] for c in own)
            speed = min(np.linalg.norm(one["velocity"]), highest)
            other = min(np.abs(one["velocity"]).max(), highest)
            if abs(speed - other) > 1:
                by = rate_of(known, one, other)
                was = state["place"]
                totals["frames with two axes"] += 1
                totals["worst by the largest axis"] = max(totals["worst by the largest axis"], abs((place - was - (-by if back else by) * dt + 0.5) % 1 - 0.5))
                by = rate_of(known, one, speed)
                totals["worst by the length"] = max(totals["worst by the length"], abs((place - was - (-by if back else by) * dt + 0.5) % 1 - 0.5))
            rate = rate_of(known, one, speed)
        elif known.repeats(clip):
            rate = 1 / known.floats(clip)[11]
        else:
            n = known.frames(clip)
            rate = n / (n - 1) / known.floats(clip)[11]
        if started:
            state["place"] += -rate * dt if back else rate * dt
        if not isblend and not known.repeats(clip):
            n = known.frames(clip)
            state["place"] = min(max(state["place"], 0.0), (n - 1) / n)
        wrong = abs((place - state["place"] + 0.5) % 1 - 0.5)
        totals["places"] += 1
        totals["worst place"] = max(totals["worst place"], wrong)
        if wrong > 5e-4:
            problems.append(f"{name} frame {i}: place {place:.4f}, expected {state['place']:.4f}")
        state["place"] = place  # each frame is compared by itself
        x = min(state["elapsed"] / state["length"], 1.0)
        said = x if state["linear"] else eased(x)
        seen = share(one, known, names)
        if FIRST_BONE in names:
            _, _, now, before = one["bones"][FIRST_BONE]
            new = placed(one, known, names[FIRST_BONE])
            if x < 1 and np.abs(new - before).max() > 0.05:
                wrong = float(np.abs(now - (before + (new - before) * said)).max())
                totals["positions"] += 1
                totals["worst position"] = max(totals["worst position"], wrong)
                if wrong > 1e-3:
                    problems.append(f"{name} frame {i}: the first bone is off by {wrong:.4f}")
        if x < 1 and seen is not None:
            totals["shares"] += 1
            totals["worst share"] = max(totals["worst share"], abs(seen - said))
            if abs(seen - said) > 1e-3:
                problems.append(f"{name} frame {i}: share {seen:.4f}, expected {said:.4f}")
    totals["changes"] += changes
    return changes


def main(disc, directory, states):
    entry = next(e for p in sorted(directory.rglob("*")) if p.suffix.lower() == ".zdb" for e in raw(p.read_bytes(), b"BONE"))
    known = Clips(entry)
    claims, totals = game.Claims(), collections.Counter({"worst place": 0.0, "worst share": 0.0})
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)

        def run(name, frames, names, target):
            rows = [frame(psp, known) for _ in range(frames)]
            # What the speed ends at is what it was aimed at.
            aimed = rows[-1]["velocity"] if target is None else target
            problems = []
            changes = follow(rows, known, names, aimed, totals, problems, name)
            claims.check(changes and not problems, f"{name}: {changes} changes, {frames} frames" + "".join(f"\n      {p}" for p in problems[:4]))

        for state in ("mission-stand", "mission", "mission-prone"):
            for y in (0.45, 0.8, 1.0, -1.0):
                game.buttons(psp, ltrigger=False, triangle=False)
                game.start(psp, states / f"{state}.ppst", 400_000)
                names = matched(frame(psp, known), known)
                game.stick(psp, 0, y)
                run(f"{state} start {y}", 60, names, None)
                psp.run_for(300_000)
                game.stick(psp)
                run(f"{state} stop {y}", 45, names, np.zeros(3))
            game.start(psp, states / f"{state}.ppst", 400_000)
            names = matched(frame(psp, known), known)
            game.buttons(psp, triangle=True)
            rows = [frame(psp, known) for _ in range(10)]
            game.buttons(psp, triangle=False)
            rows += [frame(psp, known) for _ in range(130)]
            problems = []
            changes = follow(rows, known, names, np.zeros(3), totals, problems, state)
            claims.check(changes >= 2 and not problems, f"{state} change of stance: {changes} changes" + "".join(f"\n      {p}" for p in problems[:4]))
        game.start(psp, states / "mission-stand.ppst", 400_000)
        names = matched(frame(psp, known), known)
        game.stick(psp, 0, 0.5)
        psp.run_for(800_000)
        game.stick(psp, 0, 1.0)
        run("faster", 50, names, None)
        game.stick(psp, 0, 0.5)
        run("slower", 50, names, None)
        game.buttons(psp, ltrigger=True)
        game.stick(psp, 1, 0)
        run("to the side", 60, names, None)
        game.stick(psp, -1, 0)
        run("to the other side", 80, names, None)
        game.buttons(psp, ltrigger=False)
        game.stick(psp, 0, 0.8)
        run("from the side", 80, names, None)
        # Not from back to the side: what is aimed at then is not what the speed ends at.
        game.stick(psp, 0, -1.0)
        run("turned round", 60, names, None)
        game.stick(psp, 0, 1.0)
        run("and back", 60, names, None)
        game.stick(psp, 0, -1.0)
        run("and round again", 60, names, None)
        game.buttons(psp, ltrigger=False)
        game.stick(psp)
    print(f"{totals['changes']} changes ({totals['carried over']} carried the place over, {totals['from the start']} did not), "
          f"{totals['places']} places, worst off by {totals['worst place']:.4f}; {totals['shares']} shares, worst off by {totals['worst share']:.4f}; "
          f"{totals['fades taken up again']} frames took the fade up again, "
          f"{totals['left to the game']} frames too close to tell; {totals['passed through standing']} changes through a single frame of standing")
    print(f"{totals['frames with two axes']} frames with speed on two axes: place worst off by {totals['worst by the length']:.4f} with its length, "
          f"{totals['worst by the largest axis']:.4f} with the largest axis")
    print(f"{totals['positions']} positions of the first bone, worst off by {totals['worst position']:.4f}")
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_changes.py ISO DIRECTORY STATES")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
