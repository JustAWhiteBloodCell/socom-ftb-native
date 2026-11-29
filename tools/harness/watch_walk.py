#!/usr/bin/env python3
"""Check the blends of docs/re/animations.md against the player walking. Takes an FTB2 ISO, its extracted files and the
folder with the states that watch_gameplay_state.py makes. Needs numpy. Compares numbers only.

Walks at several speeds in three stances. Reads what the game mixes for the player, and compares the clips, weights and
the advance of the phase in a frame with what follows from the speed. Then compares the bones it draws with the mix.
"""
import pathlib
import struct
import sys

import numpy as np

import watch_gameplay_common as game
from psp import launch
from watch_animation import characters, rotation

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_actions import raw  # noqa: E402
from check_animations import blends, clips  # noqa: E402

# In the player's object: the places of the clips being mixed, of 24 bytes (hex) each: the address of a clip, then its weight at 4,
# the phase at C.
PLACES = [game.PLAYER + 0x1058 + 0x24 * k for k in range(8)]
WALKS = [(0, 50), (0, 60), (0, 80), (0, 100), (0, 115), (0, 127), (0, -60), (0, -80), (0, -127), (90, 0), (-90, 0), (127, 0)]


def weights(parts, speed):
    """What to mix at a speed, by clip. parts as blends() gives them."""
    for k, (clip, _, high) in enumerate(parts):
        if k + 1 == len(parts) or speed < parts[k + 1][1]:
            return {clip: 1.0}
        following, low, _ = parts[k + 1]
        if speed < high:
            share = (speed - low) / (high - low)
            return {clip: 1 - share, following: share}
    return {}


def mixing(psp, known):
    """{hash of a clip: (weight, phase)} of what the player's object mixes."""
    out = {}
    for at in PLACES:
        clip, weight, _, phase = struct.unpack("<I3f", psp.read(at, 16))
        if 0x08800000 <= clip < 0x0A000000 - 96 and not clip & 3:
            words = struct.unpack("<24I", psp.read(clip, 96))
            if words[9] in known and words[14] == 0x3F800000 and words[8] & 255:
                out[words[9]] = weight, phase
    return out


def rotations(entry, at, phase):
    """{bone: quaternion} of a clip."""
    words = struct.unpack_from("<24I", entry, at)
    frames = words[8] & 255
    out = {}
    for bone, _, keys, counts in struct.iter_unpack("<4I", entry[words[0]:words[1]]):
        q = np.frombuffer(entry, "<i2", counts >> 16, keys).reshape(-1, 4) / 32767
        if len(q) > 1:
            place = phase % 1 * frames
            a, b, t = q[int(place) % frames], q[(int(place) + 1) % frames], place % 1
            q = a * (1 - t) + (b if a @ b >= 0 else -b) * t
        else:
            q = q[0]
        out[bone] = q / np.linalg.norm(q)
    return out


def mixed(entry, shares, phase):
    out = {}
    for clip, share in shares.items():
        for bone, q in rotations(entry, clip, phase).items():
            if bone not in out:
                out[bone] = q * share
            else:
                out[bone] = out[bone] + (q if out[bone] @ q >= 0 else -q) * share
    return {bone: q / np.linalg.norm(q) for bone, q in out.items()}


def error(pose, local):
    """Half of the bones are within this."""
    shared = [b for b in local if b in pose]
    return float(np.median([np.abs(rotation(pose[b]) - local[b]).max() for b in shared])) if len(shared) >= 12 else 9.0


def main(disc, directory, states):
    sets = [e for p in sorted(directory.rglob("*")) if p.suffix.lower() == ".zdb" for e in raw(p.read_bytes(), b"BONE")]
    entry = sets[0]
    info, found = {}, []
    for at, w, _ in clips(entry):
        info[w[9]] = at
    for parts in blends(entry).values():
        found.append(parts)
        for clip, _, _ in parts:
            info[struct.unpack_from("<I", entry, clip + 0x24)[0]] = clip
    hash_of = {at: h for h, at in info.items()}
    units = {at: struct.unpack_from("<f", entry, at + 0x34)[0] for at in info.values()}
    claims = game.Claims()
    two = 0
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        for state in ("mission-stand", "mission", "mission-prone"):
            for x, y in WALKS:
                game.buttons(psp, ltrigger=False)
                game.start(psp, states / f"{state}.ppst")
                game.buttons(psp, ltrigger=x != 0)
                game.stick(psp, x / 127, y / 127)
                psp.run_for(1_300_000)
                rates, shares, before, speed, wrong = [], {}, None, 0.0, 0
                for _ in range(10):
                    game.next_player_step(psp)
                    velocity = game.vector(psp, game.LOCAL_VELOCITY)
                    speed = max(abs(v) for v in velocity)
                    now, dt = mixing(psp, info), game.f32(psp, game.FRAME_TIME)
                    candidates = [weights(parts, speed) for parts in found]
                    own = {info[h]: v for h, v in now.items()}
                    fits = [c for c in candidates if c.keys() == own.keys() and all(abs(c[k] - own[k][0]) < 2e-3 for k in c)]
                    wrong += not fits
                    if fits:
                        shares = fits[0]
                        phase = next(iter(own.values()))[1]
                        wrong += any(abs(v[1] - phase) > 1e-5 for v in own.values())
                        if before is not None:
                            step = (phase - before[0] + 0.5) % 1 - 0.5
                            rates.append(step / before[1])
                        before = phase, dt
                    else:
                        before = None
                expected = sum(s * speed / units[c] for c, s in shares.items()) if shares else 0
                measured = float(np.median(rates)) if rates else 0
                back = measured < 0
                two += len(shares) == 2
                claims.check(not wrong and rates and abs(abs(measured) - expected) < 0.002 * expected + 1e-4,
                             f"{state} stick {x},{y}: speed {speed:.2f}, {len(shares)} clips, weights {[round(v, 4) for v in shares.values()]}, "
                             f"phase/s {measured:.4f}, expected {expected:.4f}{' backwards' if back else ''}")
        for y in (60, 80, 100):
            game.buttons(psp, ltrigger=False)
            game.start(psp, states / "mission-stand.ppst")
            game.stick(psp, 0, y / 127)
            psp.run_for(1_300_000)
            game.next_player_step(psp)
            now = mixing(psp, info)
            own = {info[h]: v[0] for h, v in now.items()}
            phase = next(iter(now.values()))[1]
            _, people = characters(psp, directory)
            # The frame drawn can be a few later than the one read.
            best = []
            for name, share in (("the mix", own), *((f"only {hash_of[c]:08x}", {c: 1.0}) for c in own),
                                ("the weights the other way round", dict(zip(own, reversed(list(own.values())))))):
                errors = [(error(mixed(entry, share, p), local), p) for _, _, local in people for p in np.arange(0, 1, 1 / 400)]
                best.append((*min(errors), name))
            print(f"  stick 0,{y}: phase read {phase:.3f}; " + "; ".join(f"{n}: within {e:.4f} at phase {p:.3f}" for e, p, n in best))
            claims.check(best[0][0] < 0.01 and all(best[0][0] < 0.5 * b[0] for b in best[1:]), f"stick 0,{y}: the drawn pose is the mix")
        game.stick(psp)
    print(f"{two} walks mixed two clips")
    return claims.done() or (0 if two else 1)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_walk.py ISO DIRECTORY STATES")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
