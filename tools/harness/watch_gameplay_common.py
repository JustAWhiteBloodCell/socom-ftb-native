"""What the watch_gameplay_* scripts share: where things are in the mission state, and how to drive it.

Addresses are of the heap in the state that watch_gameplay_state.py makes. They were the same in two states made
separately; `position` fails loudly if the object there does not look like the player.
"""
import math
import struct

from psp import WORK, HarnessError

CROUCH = WORK / "states" / "mission.ppst"
STAND = WORK / "states" / "mission-stand.ppst"
PRONE = WORK / "states" / "mission-prone.ppst"

PLAYER = 0x09BCB580
POSITION, LOCAL_VELOCITY, WORLD_VELOCITY, MATRIX = PLAYER + 0x18, PLAYER + 0x30, PLAYER + 0x3C, PLAYER + 0x90
MOVE_STATE, STANCE = PLAYER + 0x368, PLAYER + 0x618
FRAME_TIME, FRAME_CLOCK = 0x08CF33D8, 0x08CF33DC
PAD_STICK = 0x09B5CFD8
EYE, EYE_TARGET = 0x09BC7E8C, 0x09BC7E98
# Once per frame and character, with the character in a0.
CHARACTER_STEP = 0x08AB3C00


def use_player(at):
    """Take the player at another address: other missions have another heap."""
    global PLAYER, POSITION, LOCAL_VELOCITY, WORLD_VELOCITY, MATRIX, MOVE_STATE, STANCE
    PLAYER = at
    POSITION, LOCAL_VELOCITY, WORLD_VELOCITY, MATRIX = at + 0x18, at + 0x30, at + 0x3C, at + 0x90
    MOVE_STATE, STANCE = at + 0x368, at + 0x618


def u32(psp, at):
    return struct.unpack("<I", psp.read(at, 4))[0]


def f32(psp, at):
    return struct.unpack("<f", psp.read(at, 4))[0]


def vector(psp, at):
    return struct.unpack("<3f", psp.read(at, 12))


def position(psp):
    rows = [vector(psp, MATRIX + 16 * k) for k in range(3)]
    if any(abs(sum(x * x for x in row) - 1) > 1e-3 for row in rows):
        raise HarnessError("no player at the expected address: the state is not the mission state")
    return vector(psp, POSITION)


def yaw(psp):
    """Angle of the facing direction, from +z to +x. The third row of the matrix points backwards."""
    back = vector(psp, MATRIX + 32)
    return math.atan2(-back[0], -back[2])


def stick(psp, x=0, y=0):
    psp.client.call("input.analog.send", stick="left", x=x, y=y)


def buttons(psp, **held):
    psp.client.call("input.buttons.send", buttons=held)


def start(psp, state, settle=50_000):
    """Load a state with the stick centred. The stick is the host's and survives a load, so it is always set."""
    psp.load(state)
    stick(psp)
    psp.run_for(settle)


def next_player_step(psp):
    while True:
        psp.run_to(CHARACTER_STEP)
        if psp.register("a0") == PLAYER:
            return


def turn_rate(psp, n=6):
    """Radians per second on each of n frames. What a frame did used the frame time read before it."""
    out, last = [], None
    for _ in range(n + 1):
        next_player_step(psp)
        now = yaw(psp), f32(psp, FRAME_TIME)
        if last:
            out.append(math.remainder(now[0] - last[0], 2 * math.pi) / last[1])
        last = now
    return out


class Claims:
    def __init__(self):
        self.bad = self.count = 0

    def check(self, ok, what):
        self.count += 1
        self.bad += not ok
        print(f"  {'ok ' if ok else 'BAD'} {what}", flush=True)

    def done(self):
        print(f"{self.count - self.bad} of {self.count} claims hold")
        return 1 if self.bad or not self.count else 0
