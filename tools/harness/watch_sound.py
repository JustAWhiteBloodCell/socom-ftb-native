#!/usr/bin/env python3
"""Check docs/re/sound-banks.md against the game: change the click of the cross button in RAM and read what the sound library is asked.

    watch_sound.py ISO [NAME...]    needs .harness/states/ui-campaign.ppst (watch_ui_menus.py ISO make); NAME runs only those checks
"""
import math
import struct
import sys
import zlib

from psp import launch
from watch_ui_common import STATES

CALLS = {"SetVoice": 4, "SetVolume": 3, "SetPitch": 2, "SetKeyOn": 1, "SetADSR": 6}  # arguments read
REGISTERS = ["a1", "a2", "a3", "t0", "t1", "t2"]
CLICK = 13  # its sound in the UI bank
TICK = 1e6 / 258.4


class Watch:
    def __init__(self, psp):
        self.psp, self.state = psp, STATES / "ui-campaign.ppst"
        psp.load(self.state)
        memory = bytes(psp.read(0x08800000, 0x1800000))
        at = -1
        while (at := memory.find(b"SBlk", at + 1)) >= 0:
            if struct.unpack_from("<3H", memory, at + 0x16) == (29, 89, 36):
                break
        self.block = 0x08800000 + at
        grains, = struct.unpack_from("<I", memory, at + 0x20)
        self.parts, = struct.unpack_from("<I", memory, at + 0x34)
        self.sound = self.block + 0x40 + 12 * CLICK
        first, = struct.unpack("<I", psp.read(self.sound + 8, 4))
        self.first = first
        self.tone = self.parts + (struct.unpack("<I", psp.read(first, 4))[0] & 0xFFFFFF)
        if not grains <= first < self.parts:
            raise SystemExit("the UI bank is not where it was")
        self.at = {}
        for f in psp.client.call("hle.func.list")["functions"]:
            name = f["name"].removeprefix("zz___sce").removeprefix("Sas")
            if f["name"].startswith("zz___sceSas") and name in CALLS:
                self.at[f["address"]] = name
                psp.client.call("cpu.breakpoint.add", address=f["address"], enabled=True, log=False)

    def run(self, us):
        out, end = [], self.psp.status()["us"] + us
        while (now := self.psp.status()["us"]) < end:
            self.psp.client.call("cpu.runUntilTime", relativeUs=end - now)
            while not (status := self.psp.status())["stepping"]:
                pass
            name = self.at.get(status["pc"])
            if status["us"] < end and name:
                out.append((status["us"], name, [self.psp.register(r) for r in REGISTERS[:CALLS[name]]]))
        return out

    def click(self, pokes, more=0):
        self.psp.load(self.state)
        for address, data in pokes:
            self.psp.write(address, data)
        self.psp.client.call("input.buttons.send", buttons={"cross": True})
        out = self.run(70_000)
        self.psp.client.call("input.buttons.send", buttons={"cross": False})
        return out + (self.run(more) if more else [])

    def first_of(self, name, pokes):
        return next(args[1:] for _, what, args in self.click(pokes) if what == name)

    def program(self, *grains, more=400_000, pokes=()):
        """Plays the grains instead of the click's: [(tone, time in us)], a tone by its place among the parts."""
        data = b"".join(struct.pack("<Ii", kind << 24 | value & 0xFFFFFF, wait) for kind, value, wait in grains)
        samples = {}
        for k in (0, 4, 6):  # three tones of the bank with samples of their own
            samples.setdefault(struct.unpack("<I", self.psp.read(self.parts + 24 * k + 16, 4))[0], k)
        voices, played = {}, []
        for us, what, args in self.click([(self.first, data), (self.sound + 4, bytes([len(grains)])), *pokes], more):
            if what == "SetVoice":
                voices[args[0]] = samples.get(args[1])
            elif what == "SetKeyOn":
                played.append((voices.get(args[0]), us))
        return [(k, us - played[0][1]) for k, us in played]


def square(v):
    return v * v // 127


def volume(sound, tone, pan):
    folded = pan if -90 <= pan <= 90 else (180 - pan if pan > 0 else -180 - pan)
    angle = math.radians(45 + folded / 2)
    full = square(sound) * square(tone) / 127 / 127 * 4096
    return full * math.cos(angle), full * math.sin(angle)


def check_volume(w, claim):
    for sound, tone in [(100, 127), (100, 110), (100, 90), (100, 64), (100, 33), (100, 10), (127, 110), (90, 110), (64, 110), (10, 110)]:
        got = w.first_of("SetVolume", [(w.sound, bytes([sound])), (w.tone + 1, bytes([tone]))])
        want = volume(sound, tone, 0)
        claim(all(abs(a - b) <= 2 for a, b in zip(got, want)), f"volume {sound} and {tone} is {got}, worked out {want[0]:.1f}")


def check_pan(w, claim):
    for pan in (1, 30, 60, 90, 135, 180, 225, 270, 359):
        got = w.first_of("SetVolume", [(w.tone + 4, struct.pack("<h", pan))])
        want = volume(100, 110, pan if pan <= 180 else pan - 360)
        claim(all(abs(a - b) <= 4 for a, b in zip(got, want)), f"pan {pan} is {got}, worked out {want[0]:.1f} {want[1]:.1f}")
    both = w.first_of("SetVolume", [(w.sound + 2, struct.pack("<h", 30)), (w.tone + 4, struct.pack("<h", 30))])
    claim(both == w.first_of("SetVolume", [(w.tone + 4, struct.pack("<h", 60))]), "pans of sound and tone add up")
    for register, value in ((0, 32), (1, 10)):
        got = [a[1:] for _, what, a in w.click([(w.tone + 4, struct.pack("<h", -1 - register)), (w.first, struct.pack("<IiIi", 30 << 24 | value << 8 | register, 0,
               1 << 24 | w.tone - w.parts, 0)), (w.sound + 4, b"\2")]) if what == "SetVolume"][0]
        want = volume(100, 110, 360 * value // 127)
        claim(all(abs(a - b) <= 8 for a, b in zip(got, want)), f"pan {-1 - register} takes register {register}: {got}")


def pitch(note, fine, bend=0):
    return 4463.2 * 2 ** ((60 + note + fine / 128 + bend) / 12)


def check_pitch(w, claim):
    for note, fine in [(-62, 66), (-60, 0), (-72, 0), (-48, 0), (-74, 66), (-80, 124), (-61, 0), (-60, 127), (-60, 64), (-100, 0), (-20, 0)]:
        got, = w.first_of("SetPitch", [(w.tone + 2, struct.pack("<bb", note, fine))])
        want = pitch(note, fine)
        claim(abs(got - want) <= max(1, want / 800), f"pitch of {note} and {fine} is {got}, worked out {want:.1f}")


def check_bend(w, claim):
    for steps, bend in [((100,), 100 / 127 * 6), ((50,), 50 / 127 * 6), ((-100,), -100 / 128 * 12), ((-50,), -50 / 128 * 12), ((20, 50), 70 / 127 * 6)]:
        grains = [(28 + i, v & (0xFFFFFF if i == 0 else 0xFF)) for i, v in enumerate(steps)] + [(1, w.tone - w.parts)]
        data = b"".join(struct.pack("<Ii", kind << 24 | v, 0) for kind, v in grains)
        got, = w.first_of("SetPitch", [(w.tone + 8, bytes([12, 6])), (w.first, data), (w.sound + 4, bytes([len(grains)]))])
        want = pitch(-62, 66, bend)
        claim(abs(got - want) <= want / 400, f"bends {steps} make {got}, worked out {want:.1f}")


def check_grains(w, claim):
    def tone(k, wait=0):
        return 1, 24 * k, wait

    def tones(*grains, **more):
        return [k for k, _ in w.program(*grains, **more)]

    for how, name, answers in ((0, "below", (0, 0, 1)), (1, "equal", (0, 1, 0)), (2, "above", (1, 0, 0)), (3, "always", (1, 1, 1))):
        for value, runs in zip((2, 3, 4), answers):
            got = tones((30, 3 << 8 | 5, 0), (34, value << 16 | how << 8 | 5, 0), tone(0), tone(4))
            claim(got == ([0, 4] if runs else [4]), f"test {name}, 3 with {value}: {got}")
    claim(tones(tone(0), (36, 1, 0), tone(4), (35, 1, 0), tone(6)) == [0, 6], "goes on at a marker")
    got = tones((21, 0, 0), (39, 0x103, 0), tone(0), tone(4), tone(6), (22, 0, 60), more=900_000)
    claim(got == [0, 4, 6, 0, 4], f"a cycle in a loop: {got}")
    claim(len(tones((25, 0x103, 0), tone(0), tone(4), tone(6))) == 1, "one of three by chance")
    claim(tones(tone(0), (38, 0, 0), tone(4))[:2] == [0, 4], "waits for a tone")
    got = w.program(tone(0), tone(4, 480), more=3_400_000)[1][1] - w.program(tone(0), tone(4, 240), more=2_000_000)[1][1]
    claim(abs(got - 240 * TICK) < 50_000, f"240 ticks take {got} us")
    once = tones((30, 5, 0), (21, 0, 0), tone(0), (32, 5, 0), (34, 0x020105, 0), (24, 0, 0), (22, 0, 60), more=900_000)
    claim(once and len(once) <= 2, "counting a register stops a loop")


def check_distance(w, claim):
    """A shot at a wall in the second mission, whose sound's two distances are changed."""
    psp, state = w.psp, STATES / "mission2.ppst"
    psp.load(state)
    memory, settings = bytes(psp.read(0x08800000, 0x1800000)), set()
    for text in (b".BUL_PLASTER", b".BUL_STONE"):
        name, at = struct.pack("<I", zlib.crc32(text)), -1
        while (at := memory.find(name, at + 1)) >= 0:
            pointer, = struct.unpack_from("<I", memory, at + 12)
            if 0x08800000 <= pointer < 0x0A000000 and memory[pointer - 0x08800000 + 1] == 4:
                settings.add(pointer)
    claim(len(settings) == 2, "the sounds' settings are found")

    def played(near, far):
        """The first volume of each sample."""
        psp.load(state)
        for pointer in settings:
            psp.write(pointer + 2, struct.pack("<HH", near, far))
        out = []
        for held, us in ((True, 250_000), (False, 200_000), (True, 500_000)):
            psp.client.call("input.buttons.send", buttons={"cross": held})
            out += w.run(us)
        psp.client.call("input.buttons.send", buttons={"cross": False})
        volumes, voices = {}, {}
        for _, what, args in out:
            if what == "SetVolume":
                volumes[args[0]] = args[1:3]
            elif what == "SetVoice":
                voices[args[0]] = args[1]
            elif what == "SetKeyOn" and args[0] in voices:
                yield voices[args[0]], volumes.get(args[0], (0, 0))

    without = {sample for sample, _ in played(0, 1)}

    def hit(near, far):
        return next((left for sample, (left, right) in played(near, far) if sample not in without and left == right), 0)

    full, places = hit(4000, 8000), []
    for near, far in ((0, 400), (0, 800), (0, 1600), (0, 3200), (100, 400)):
        got = hit(near, far)
        places.append(near + (1 - math.sqrt(got / full)) * (far - near) if full else 0)
        claim(full > 0 and abs(places[-1] - places[0]) <= (far - near) / 127 * 2 + 4, f"{near} to {far}: {got} of {full}, so {places[-1]:.0f} away")


def check_oscillator(w, claim):
    """Grain 4 before a tone that lasts a second: what it does to pitch and pan in its first turn, of 256 ticks."""
    tone = bytearray(w.psp.read(w.tone, 24))
    tone[2], tone[8], tone[9] = -100 & 255, 12, 12
    at = w.parts + 24 * 30

    def swing(target, shape, depth, what):
        record = struct.pack("<BBBBHHHHI", 0, target, 0, shape, 0x400, depth, 0, 0, 0x80000)
        data = struct.pack("<IiIi", 4 << 24 | 24 * 30, 0, 1 << 24 | w.tone - w.parts, 0)
        out = w.click([(at, record), (w.tone, bytes(tone)), (w.first, data), (w.sound + 4, b"\2")], 1_000_000)
        start = next(us for us, name, _ in out if name == "SetKeyOn")
        return [(us - start, args[1:]) for us, name, args in out if name == what and us > start]

    base = pitch(-100, 66)
    for target, depth, high, low in ((4, 256, 3.02, -3.0), (4, 512, 6.05, -5.95), (3, 256, 12.0, -12.0)):
        steps = [12 * math.log2(args[0] / base) for _, args in swing(target, 1, depth, "SetPitch")]
        claim(abs(max(steps) - high) < 0.15 and abs(min(steps) - low) < 0.15, f"target {target}, depth {depth}: {min(steps):.2f} to {max(steps):.2f} semitones")
    for shape, first, name in ((1, 1, "a sine"), (3, 0, "a triangle"), (4, 0, "a saw")):
        early = [12 * math.log2(args[0] / base) for us, args in swing(4, shape, 256, "SetPitch") if us < 60_000]
        claim(abs(early[0] - 3.02 * first) < 0.5, f"{name} begins at {early[0]:.2f}")
    turned = [math.degrees(math.atan2(args[1], args[0])) * 2 - 90 for _, args in swing(2, 1, 256, "SetVolume")]
    claim(abs(max(turned) - 45) < 3 and abs(min(turned) + 45) < 3, f"pan, depth 256: {min(turned):.0f} to {max(turned):.0f} degrees")


CHECKS = {"oscillator": check_oscillator, "distance": check_distance, "volume": check_volume, "pan": check_pan, "pitch": check_pitch, "bend": check_bend, "grains": check_grains}


def main():
    image, *names = sys.argv[1:]
    failed = total = 0

    def claim(ok, what):
        nonlocal failed, total
        total += 1
        failed += not ok
        print(("ok  " if ok else "BAD ") + what, flush=True)

    with launch(image, stopped=True, graphics="null") as psp:
        watch = Watch(psp)
        for name in names or CHECKS:
            CHECKS[name](watch, claim)
    print(f"{total - failed} of {total} claims hold")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
