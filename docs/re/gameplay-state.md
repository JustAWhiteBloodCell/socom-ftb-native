# Gameplay: the mission state, and whether runs repeat

UCUS98645, the PPSSPP revision in `tools/harness/pin.env` with the repository's patch. All gameplay findings are from
the first campaign mission (level folder `MOUNTAIN_SP`), default difficulty, the player's start. In these files `one-off` means seen by hand with no script kept, and is at most `likely`.

## State

`tools/harness/watch_gameplay_state.py ISO make` boots, walks the menus with no saved game and saves
`.harness/states/mission.ppst`; `... stances` derives a standing and a prone state from it. The script holds the steps,
and fails if the player does not walk in the state it made. The player starts crouching, as the engine has them (`sim::beginMission`).

- The state was made three times and the player was at the same addresses each time (three runs, `likely` in general).
  They are in `watch_gameplay_common.py`. They are heap addresses of this mission only.
- **The host's stick survives a load.** A state does not centre it. Every run must set it after loading. Missing this
  spoiled one set of measurements here.
- `gpu.stats.get` never answered in this build. Not looked into.

## Exact repeats in a mission (O5): no

`watch_gameplay_state.py ISO repeat`: 30 s of emulated time with stick input, six runs over two processes, RAM hashed
every 0.5 s.

| Finding | Confidence |
|---|---|
| Runs are often identical at first and then part: two batches of five runs against the first gave 5.0, 2.0, 5.0, 5.0, 5.0 s and 5.5, 1.0, 30.0, 30.0, 1.0 s of exact repeat | confirmed (two batches of the script) |
| It is neither the process (two of the 30 s matches were across processes) nor always the same point | confirmed |
| A changed stick value differs at the first sample, so the comparison is not blind | confirmed |
| The player's position then differs by at most 0.65 units over the 30 s | one batch |
| Where they part the clock is off by 6 to 36 CPU ticks; the first differences in RAM are animation floats, in the last bits | one-off |

The game passes the time a frame took, in microseconds, to everything that moves
([gameplay-player.md](gameplay-player.md)). So a few ticks of drift in emulation change the simulation. The cause of the
drift is unknown. Tried without success: the JIT, IR and interpreter cores (all part, the interpreter included);
waiting for the stop event instead of polling. Not tried: PPSSPP's separate sound-mixing thread, which headless turns on
by default on this machine (`guess`).

The script fails only if its control does; the times above are reported, as they vary.

What this means: compare an engine with the harness on quantities with a tolerance, not on RAM hashes. Within one frame
the measurements below are exact to the last digits printed.
