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

## Footguns

**A whole comparison suite is not a step of iterating.** On 2026-11-30 a session started all six UI scripts (`compare_ui*`, `compare_hud`, `watch_ui_*`)
on its own initiative to confirm a harness change, and waited for them. They were stopped after about 8 minutes, inside the first; the whole was estimated at most of
an hour. Cause: those scripts read memory for every frame, about 100 reads of 2 to 9 ms, so a frame costs 0.58 s (measured over 12 frames in one menu), and
5,000 frames were recorded one after the other. Drawing is not the bottleneck, so the Vulkan renderer does not shorten it.

- While iterating, run the one walk, scenario or claim that the change touches, and the unit tests. Nothing else.
- Whole suites are for major milestones, such as the menus being done. Another session's message is no reason for one.
- Before a run, estimate it: frames times the cost of one. Over 2 minutes, narrow it, or leave it out and say what was not verified.
- A run that is worth it goes in the background, and work goes on meanwhile. Never wait on it.
- `compare_ui_play.py` and `compare_ui_session.py` therefore need a name; `all` has to be asked for. A new script with several cases should do the same.
