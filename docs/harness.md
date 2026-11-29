# Harness

PPSSPPHeadless at a pinned revision (`tools/harness/pin.env`), driven over its WebSocket debugger.

PPSSPP 1.20.4, the current Flatpak release, has no save-state events in the debugger. The pinned
master revision has `game.state.save`, `load`, `verify` and `rewind`, so none of that is patched. One patch is carried, see below.

Build (Flatpak with org.freedesktop.Sdk; no sudo):

    tools/harness/bootstrap.sh

Set `PPSSPP_LOCAL=/path/to/checkout` to clone from a local checkout. Nothing there is modified.

`HARNESS_GRAPHICS=null` draws nothing and takes no screenshots. It ran the mission scripts with the same claims holding, in a third
of the time (one-off). The default, software, is what comparisons of pictures use. Vulkan did not reach the GPU here, in a virtual machine.

Boot, run, save, take a screenshot:

    tools/harness/psp.py DISC --run 20 --save .harness/states/menu.ppst --screenshot .harness/menu.png

Check save and load on a disc:

    tools/harness/smoke.py DISC

- `Psp.save`, `load`, `verify`, `run_for` and `press` pause first and leave the CPU paused. From one state, the
  same calls give the same RAM, also in another process. `resume` gives that up: where the CPU is then depends
  on the host.
- `run_to` stops at an address, `register` and `set_register` read and change the stopped CPU. Together they can
  make the game run one of its routines on chosen input, as `watch_texture_setup.py` does.
- Times are emulated microseconds. Use `run_for`, never a host sleep, to get to a point.
- The memory stick is `.harness/memstick`, separate from any installed PPSSPP.
- The debugger listens on loopback only.
- States are only promised to load in the revision that wrote them.
- `tools/harness/patches/` holds changes to the pinned build, applied by `bootstrap.sh`. The only one makes
  `cpu.runUntilTime` keep its deadline when it falls in the moment PPSSPP is changing frames. Without it the
  stop was lost and the game ran on (seen at deadlines of 5,000 and 4,001 us steps).
- `launch(stopped=True)` waits at the entry point, for watching a boot. Otherwise the game runs for a
  host-dependent time before the first call.
