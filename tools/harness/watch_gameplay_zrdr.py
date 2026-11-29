#!/usr/bin/env python3
"""Check docs/re/gameplay-zrdr.md against the running game: what values of the dynamics entry do. Takes an FTB2 ISO,
its extracted files, and the states that watch_gameplay_state.py makes.

Each value is changed in the game's own copy; what it should change must change as the spec says, and nothing else.
"""
import math
import pathlib
import struct
import sys

import watch_gameplay_camera as camera
from psp import launch
from watch_gameplay_common import (CROUCH, EYE, FRAME_TIME, LOCAL_VELOCITY, POSITION, STAND, WORLD_VELOCITY, Claims, buttons, f32,
                                   next_player_step, position, start, stick, turn_rate, vector)

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_zrdr import entries, pairs, parse  # noqa: E402

# Field of the dynamics entry: where the game keeps it, and how it stores it.
TABLE = {"gravity": (0x08D60020, 1), "land_fall_rate": (0x08D6002C, 1), "land_hard_fall_rate": (0x08D60030, 1),
         "ground_touch_distance": (0x08D60034, 1), "max_slope": (0x08D60038, "cos"), "step_height": (0x08D6003C, 1),
         "stand_turn_factor": (0x08D6005C, 1), "crouch_turn_factor": (0x08D60060, 1), "prone_turn_factor": (0x08D60064, 1),
         "turn_maxrate": (0x08D6006C, 1), "rotation_throttle_scalar": (0x08D60074, 1), "rotation_throttle_exponent": (0x08D60078, 1),
         "init_aim_pitch": (0x08D6008C, "rad"), "max_aim_pitch": (0x08D60090, "rad"), "min_aim_pitch": (0x08D60094, "rad"),
         "cam_offset_stand_x": (0x08D60208, 1), "cam_offset_stand_y": (0x08D6020C, 1), "cam_offset_stand_z": (0x08D60210, 1)}
TURN_SCALE, TURN_INPUT = 2.5798, 0.92082  # not found in any entry


def stored(value, how):
    return math.cos(math.radians(value)) if how == "cos" else math.radians(value) if how == "rad" else float(value)


def turn(values, stance, t):
    u = TURN_INPUT * t
    return TURN_SCALE * values["turn_maxrate"] * values[f"{stance}_turn_factor"] * (
        values["rotation_throttle_scalar"] * u + u ** values["rotation_throttle_exponent"])


def measure(psp, change):
    """Everything the test looks at, with one value changed after every load."""
    def begin(state=STAND):
        start(psp, state)
        if change:
            psp.write(change[0], struct.pack("<f", change[1]))

    out = {}
    for name, state, amount in (("turn stand", STAND, 0.75), ("turn stand small", STAND, 0.35), ("turn crouch", CROUCH, 0.75)):
        begin(state)
        stick(psp, amount, 0)
        psp.run_for(300_000)
        out[name] = -turn_rate(psp, 1)[0]
    begin()
    x, y, z = position(psp)
    psp.write(POSITION, struct.pack("<3f", x, y + 100, z))
    last = None
    for _ in range(14):
        next_player_step(psp)
        now = vector(psp, WORLD_VELOCITY)[1], f32(psp, FRAME_TIME)
        pull = (now[0] - last[0]) / last[1] if last else 0
        last = now
    out["fall"] = pull
    begin()
    stick(psp, 0, 1)
    psp.run_for(900_000)
    out["run"] = -vector(psp, LOCAL_VELOCITY)[2]
    begin()
    psp.run_for(400_000)
    out["eye right"], out["eye up"], out["eye back"] = camera.local(psp, EYE)
    buttons(psp, right=True)
    psp.run_for(200_000)
    buttons(psp, right=False)
    stick(psp, 0, 1)
    psp.run_for(1_600_000)
    out["pitch limit"] = camera.pitch(psp)
    return out


def close(a, b):
    return abs(a - b) <= 0.002 * abs(b) + 1e-4


def main(disc, directory):
    claims, entry = Claims(), None
    for path in sorted(directory.rglob("*")):
        if path.suffix.lower() == ".zdb":
            entry = next((e for n, e in entries(path.read_bytes()) if n == "dynamics.rdr"), entry)
    values = {k: v[0] for k, v in pairs(parse(entry)).items() if len(v) == 1}
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND)
        for name, (at, how) in TABLE.items():
            claims.check(abs(f32(psp, at) - stored(values[name], how)) < 1e-4 * max(1, abs(f32(psp, at))), f"{name}: the game's copy at {at:08x} is the entry's {values[name]}")
        base = measure(psp, None)
        again = measure(psp, None)
        claims.check(all(abs(again[k] - base[k]) <= 0.35 if k.startswith(("eye", "pitch")) else close(again[k], base[k]) for k in base), "nothing changed: the same measurements twice")
        t = {"turn stand": 71 / 103, "turn crouch": 71 / 103, "turn stand small": 20 / 103}
        turns = {k: turn(values, "crouch" if "crouch" in k else "stand", v) for k, v in t.items()}
        claims.check(all(close(base[k], turns[k]) for k in turns), f"turning from the entry's values: {({k: round(v, 4) for k, v in base.items() if k in turns})}, spec {({k: round(v, 4) for k, v in turns.items()})}")
        for name, new in (("gravity", 100.0), ("stand_turn_factor", 2.4), ("crouch_turn_factor", 1.8), ("turn_maxrate", 3.0),
                          ("rotation_throttle_scalar", 0.4), ("rotation_throttle_exponent", 2.0), ("max_aim_pitch", 40.0),
                          ("cam_offset_stand_x", 3.0), ("cam_offset_stand_y", 12.0), ("cam_offset_stand_z", 27.0)):
            at, how = TABLE[name]
            got = measure(psp, (at, stored(new, how)))
            want = dict(base)
            if name == "gravity":
                want["fall"] = -new
            elif "turn" in name or "rotation" in name:
                changed = {**values, name: new}
                for k, v in t.items():
                    want[k] = turn(changed, "crouch" if "crouch" in k else "stand", v)
            elif name == "max_aim_pitch":
                want["pitch limit"] = base["pitch limit"] - (60 - new)
            else:
                axis = {"x": "eye right", "y": "eye up", "z": "eye back"}[name[-1]]
                factor = 2 if name[-1] == "x" else 1
                want[axis] = base[axis] + factor * (new - values[name])
            off = {k: (round(got[k], 3), round(want[k], 3)) for k in base
                   if not (abs(got[k] - want[k]) <= 0.35 if k.startswith("eye") or k.startswith("pitch") else close(got[k], want[k]))}
            # 0.35 for the eye and the pitch: the height moves with the animation, and the distance tilts the eye a little.
            claims.check(not off, f"{name} {values[name]} made {new}: as the spec says and nothing else" + (f"; but (got, want) {off}" if off else ""))
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_zrdr.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
