# Harness

PPSSPPHeadless at a pinned revision (`tools/harness/pin.env`), driven over its WebSocket debugger.

PPSSPP 1.20.4, the current Flatpak release, has no save-state events in the debugger. The pinned
master revision has `game.state.save`, `load`, `verify` and `rewind`, so none of that is patched. One patch is carried, see below.

Build (Flatpak with org.freedesktop.Sdk; no sudo):

    tools/harness/bootstrap.sh

Set `PPSSPP_LOCAL=/path/to/checkout` to clone from a local checkout. Nothing there is modified.

It draws with Vulkan, which needs `--device=dri` for a graphics card and else runs on the CPU. Where PPSSPP has no Vulkan, `launch` says so and takes
software. `HARNESS_GRAPHICS` (`vulkan`, `software`, `null`) picks another; null draws nothing and takes no screenshots.

- **A script that reads what was drawn** asks for `launch(..., graphics="software")`, whatever the variable says: screenshots that are
  compared, and video memory, which Vulkan does not write. Display lists, registers and memory are the same either way. Pictures of Vulkan are for looking at.
- **Runs repeat within a renderer, not across them.** From states in three missions (four states), two processes with two loads each had the same RAM
  at seven points to 5.5 s with Vulkan, and so with software. But in a mission the two renderers part in the first frame, by a few CPU ticks
  (from an early menu they agree for 5.5 s). Do not compare RAM hashes of one with the other.
- Claims of 18 `watch_*` scripts were run with Vulkan, and none changed; the others were not. It ran on one card (Intel Iris Pro 580).
- With Vulkan a request to stop the CPU soon after `resume` is often lost, so `pause` asks again until it stops.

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
