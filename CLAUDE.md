# socom-me

A C++ engine that runs SOCOM PSP games from the player's own disc image, Fireteam Bravo 2 first.
The design is in [docs/architecture.md](docs/architecture.md), the RE workflow in [docs/re/README.md](docs/re/README.md).

## Hard rules

1. **No game content in this repository, in any form.** No assets, text, levels, code, screenshots or
   save states, and no hand-made substitutes for them. Content comes from the player's disc at run time.
   Derived data lives in the local cache or `.harness/`, both ignored by git. Nothing downloads a disc.
   One exception: up to six small pictures of our own engine's output in `docs/screenshots/`, made by
   `tools/screenshots.py` for the README. Never PPSSPP's output, and never anything else.
2. **No decompiler or disassembly output in this repository, verbatim or reworded.** RE produces a
   written spec in `docs/re/` (format layouts, constants, observed behaviour) in our own words. Engine
   code is written from the spec. Do not port a routine line by line.
3. **No PPSSPP code in the engine.** PPSSPP is GPL; it is a separate process we talk to over a socket.
4. **Every RE claim carries evidence**: how it was observed, and a confidence of `confirmed`, `likely`
   or `guess`. Confirmed means a harness run reproduces it, or
   for a file format, a checker in `tools/re/` passes on every such file. Never write a guess as a fact.
5. **Disc data is hostile input.** Parsers bounds-check every read, return errors, and have tests for
   truncated and corrupt input. Test fixtures are synthetic and built in the test.

## Engine invariants

- **State**: everything the simulation reads lives in one state object that can be serialized. No mutable
  globals, statics or singletons in simulation code. A new field lands with its save, load and test.
  Save states carry a version, the disc ID and a checksum; a mismatch is refused, never half-loaded.
- **Determinism**: fixed-step simulation. No wall clock, no unseeded randomness, no iteration over
  unordered containers or pointer-keyed maps. Same state plus same inputs gives the same next state.
- **Speed** changes how often steps run, never the size of a step.
- **Simulation never depends on rendering, audio, platform or input code.** Accurate and Enhanced are
  render settings and must produce identical simulation state.
- **Cache**: a converted asset's key is source hash, converter name, converter version, and options.
  Any change to a converter's output bumps its version. A stale or corrupt entry is rebuilt silently.

## Code

- C++23, warnings are errors, no exceptions across module boundaries. RAII only, no owning raw pointers.
- Small modules under `src/<module>/` with one-way dependencies. No `utils` or `common` dumping grounds.
- Comments say why, only where the code does not, in one or two lines of plain technical English. A spec
  reference such as `(gameplay-ai.md, "Finding the way")` stands in for the evidence. No restating the code, no
  history (what it did before, sweep counts, who found it): that goes in the commit body or `docs/re/`.
  No commented-out code, and no TODO without an entry in `docs/open-items.md`.
- Commit messages: the first line says what changed, concisely, at most 72 characters, for example
  `ai: paths skip grid cells of kinds 0, 8, 9 and 10`. The body after it is the longer account: why,
  evidence and confidence, before and after numbers, and what was not verified.
- No stubs that pretend to work: unsupported paths return an error that names what is missing.
- Fix causes. If a workaround is unavoidable, record it in `docs/open-items.md`.

## Working beside other sessions

Other sessions work on this project at the same time. Before researching, planning or building something, take its
capability: `tools/claim.py take NAME "what you will do"`. If it is held, do not build it under another name: ask the
holder for what you need. Never break a claim unless the user says so. How: [docs/capabilities.md](docs/capabilities.md).

History is a straight line: no merge commits. Bring `main` into a branch with `git rebase main`, then run `tools/check.py`
yourself, as hooks do not run in a rebase. `main` only moves by fast-forward. Never rebase what is on `main`.

## Done means

`tools/check.py` passes, behaviour changes have a test, docs match the code, and the summary says what
was not verified. A milestone updates the README's current state, and a visible change also its screenshots
(`tools/screenshots.py IMAGE`, then look at them). The commit hook runs the same check; do not bypass it.
