#!/usr/bin/env python3
"""Run a disc in the pinned PPSSPPHeadless and drive it. See docs/harness.md."""
import argparse
import base64
import contextlib
import hashlib
import os
import pathlib
import signal
import socket
import subprocess
import sys
import time

from wsclient import Client, HarnessError

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
WORK = ROOT / ".harness"
BINARY = WORK / "ppsspp" / "build" / "PPSSPPHeadless"
USER_RAM = 0x08800000
USER_RAM_SIZE = 0x01800000
GRAPHICS = ("vulkan", "software", "null")
NO_GRAPHICS = b"Failed to initialize graphics API"


class Psp:
    def __init__(self, client, graphics):
        self.client, self.graphics = client, graphics

    def status(self):
        return self.client.call("cpu.status")

    def pause(self):
        # Asked again: soon after a resume the request is lost, rarely with software and often with Vulkan.
        deadline = time.monotonic() + 30
        asked = 0.0
        while not self.status()["stepping"]:
            now = time.monotonic()
            if now > deadline:
                raise HarnessError("the CPU does not stop")
            if now - asked > 0.1:
                asked = now
                self.client.send("cpu.stepping")
            time.sleep(0.0005)

    def resume(self):
        self.client.send("cpu.resume")

    # The exact operations below leave the CPU paused: a state taken or loaded while it runs lands
    # some frames away from where it was asked for. Headless applies state operations while paused.

    def _state(self, op, **params):
        self.pause()
        return self.client.call(f"game.state.{op}", wait=True, timeout=60, **params)

    def save(self, path):
        self._state("save", path=str(pathlib.Path(path).resolve()))

    def load(self, path):
        self._state("load", path=str(pathlib.Path(path).resolve()))

    def verify(self):
        self._state("verify")

    def run_for(self, us, timeout=120):
        """Run an exact stretch of emulated time, then stop."""
        self.pause()
        self.client.events.clear()
        target = self.client.call("cpu.runUntilTime", relativeUs=us)["targetUs"]
        # Polled: for a very short run the cpu.stepping event has been seen not to arrive.
        deadline = time.monotonic() + timeout
        while True:
            now = self.status()
            if now["stepping"]:
                if now["us"] < target:
                    raise HarnessError(f"stopped at {now['us']} us, before {target} us")
                return now
            if time.monotonic() > deadline:
                raise HarnessError(f"still running at {now['us']} us, target {target} us")
            time.sleep(0.0005)

    def run_to(self, address, timeout=60):
        """Run until the CPU is about to execute an address, then stop there."""
        self.pause()
        self.client.call("cpu.breakpoint.add", address=address, enabled=True, log=False)
        try:
            self.client.send("cpu.resume")
            deadline = time.monotonic() + timeout
            while True:
                now = self.status()
                if now["stepping"] and now["pc"] == address:
                    return
                if time.monotonic() > deadline:
                    raise HarnessError(f"did not reach {address:08x}")
                time.sleep(0.0005)
        finally:
            self.pause()
            self.client.call("cpu.breakpoint.remove", address=address)

    def register(self, name):
        return self.client.call("cpu.getReg", name=name)["uintValue"]

    def set_register(self, name, value):
        self.client.call("cpu.setReg", name=name, value=value)

    def press(self, button, frames=4, run_us=500_000):
        """Press a button from a paused CPU and run an exact stretch that covers its release."""
        self.pause()
        ticket = self.client.send("input.buttons.press", button=button, duration=frames)
        # Make sure the press is queued before any emulated time passes.
        self.status()
        early = [m for m in self.client.events if m.get("ticket") == ticket]
        if not early:
            self.run_for(run_us)
            early = [m for m in self.client.events if m.get("ticket") == ticket]
        if not early:
            early = [self._await(ticket)]
        if early[0]["event"] == "error":
            raise HarnessError(f"press {button}: {early[0]['message']}")

    def _await(self, ticket):
        deadline = time.monotonic() + 5
        while True:
            message = self.client.recv(deadline)
            if message.get("ticket") == ticket:
                return message

    def read(self, address, size):
        return base64.b64decode(self.client.call("memory.read", address=address, size=size)["base64"])

    def write(self, address, data):
        self.client.call("memory.write", address=address, base64=base64.b64encode(data).decode())

    def screenshot(self, path):
        # The debugger only reads the framebuffer while stopped. Leaves the CPU paused.
        self.pause()
        uri = self.client.call("gpu.buffer.screenshot", type="uri")["uri"]
        pathlib.Path(path).write_bytes(base64.b64decode(uri.split(",", 1)[1]))

    def ram_hash(self):
        digest = hashlib.sha256()
        for at in range(0, USER_RAM_SIZE, 0x100000):
            digest.update(self.read(USER_RAM + at, 0x100000))
        return digest.hexdigest()


def free_port():
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def port_open(port):
    with socket.socket() as probe:
        return probe.connect_ex(("127.0.0.1", port)) == 0


def wanted_graphics(asked):
    """What to draw with: what a script asks for, else HARNESS_GRAPHICS, else Vulkan."""
    graphics = asked or os.environ.get("HARNESS_GRAPHICS") or "vulkan"
    if graphics not in GRAPHICS:
        raise HarnessError(f"{'graphics' if asked else 'HARNESS_GRAPHICS'} is {graphics}, not one of {', '.join(GRAPHICS)}")
    return graphics


def start(disc, graphics, realtime, timeout, stopped):
    """(process, client, port) of a PPSSPP that has booted the disc. None if it has no such graphics."""
    # A fresh port per launch, so a leftover instance can never answer in place of this one.
    port = free_port()
    memstick = WORK / "memstick"
    memstick.mkdir(parents=True, exist_ok=True)
    cmd = ["flatpak", "run", "--die-with-parent", f"--filesystem={WORK}", f"--filesystem={disc}:ro", "--share=network"]
    cmd += ["--device=dri"] if graphics == "vulkan" else []
    cmd += [f"--command={BINARY}", "org.freedesktop.Sdk", f"--debugger{'' if stopped else '-run'}={port}", f"--graphics={graphics}",
            f"--memstick={memstick}"] + (["--realtime"] if realtime else []) + [str(disc)]
    with open(WORK / "ppsspp.log", "wb") as log:
        proc = subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT)
    client = None
    try:
        deadline = time.monotonic() + timeout
        while True:
            if proc.poll() is not None:
                if NO_GRAPHICS in (WORK / "ppsspp.log").read_bytes():
                    stop(proc, client, port)
                    return None
                raise HarnessError(f"PPSSPP exited with {proc.returncode}, see {WORK / 'ppsspp.log'}")
            try:
                client = client or Client.connect(port)
                if client.call("game.status").get("game"):
                    return proc, client, port
            except ConnectionError:
                pass
            if time.monotonic() > deadline:
                raise HarnessError("PPSSPP did not boot the disc in time")
            time.sleep(0.25)
    except BaseException:
        stop(proc, client, port)
        raise


def stop(proc, client, port):
    if client:
        client.close()
    # SIGTERM to `flatpak run` alone left the sandboxed process running. Kill its parent outright:
    # --die-with-parent then takes the sandbox down. Emulator state is never worth flushing here.
    proc.send_signal(signal.SIGKILL)
    proc.wait()
    deadline = time.monotonic() + 10
    while port_open(port):
        if time.monotonic() > deadline:
            raise HarnessError(f"PPSSPP is still listening on port {port}")
        time.sleep(0.1)


@contextlib.contextmanager
def launch(disc, realtime=False, timeout=60, stopped=False, graphics=None):
    """Boot a disc and yield a Psp. The process ends with the block.

    stopped: wait at the entry point, so a run can be watched from its first instruction. Otherwise the
    game runs for a host-dependent time before the first call.

    graphics: "software" for a script that reads what was drawn, whether as a screenshot or in video memory. It is the
    one that claims about pictures were made with, and Vulkan does not write video memory. Otherwise HARNESS_GRAPHICS
    decides, and without it Vulkan, or software where PPSSPP has no Vulkan. null draws nothing.
    """
    disc = pathlib.Path(disc).resolve()
    graphics = wanted_graphics(graphics)
    started = start(disc, graphics, realtime, timeout, stopped)
    if started is None and graphics == "vulkan":
        print("harness: PPSSPP has no Vulkan here, so this runs with software, which is slower", file=sys.stderr, flush=True)
        graphics = "software"
        started = start(disc, graphics, realtime, timeout, stopped)
    if started is None:
        raise HarnessError(f"PPSSPP has no {graphics}, see {WORK / 'ppsspp.log'}")
    proc, client, port = started
    try:
        yield Psp(client, graphics)
    finally:
        stop(proc, client, port)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc")
    parser.add_argument("--load", help="state to load first")
    parser.add_argument("--run", type=float, default=0, help="emulated seconds to run")
    parser.add_argument("--press", action="append", default=[], help="button to press, in order")
    parser.add_argument("--save", help="state to save at the end")
    parser.add_argument("--screenshot", help="PNG to write at the end")
    args = parser.parse_args()
    with launch(args.disc) as psp:
        if args.load:
            psp.load(args.load)
        if args.run:
            psp.run_for(int(args.run * 1_000_000))
        for button in args.press:
            psp.press(button)
        if args.save:
            psp.save(args.save)
        if args.screenshot:
            psp.screenshot(args.screenshot)
    return 0


if __name__ == "__main__":
    sys.exit(main())
