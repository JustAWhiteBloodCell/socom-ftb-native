# socom-me

An open-source engine, written from scratch in C++, that aims to run the SOCOM games of the PSP from your own
disc image. *SOCOM: U.S. Navy SEALs Fireteam Bravo 2* comes first.

**It is not playable yet.** For now it reads the disc and shows what is on it.

It is not an emulator: no PSP code runs in it. It contains nothing of the games and downloads nothing. You need an
ISO or CSO image of a disc you own.

## What works

On Fireteam Bravo 2 (UCUS-98645):

- Reading ISO and CSO images, the game's archives, models, textures and levels
- Drawing levels with their placed objects, character lighting, fog, sky, moving textures and transparency in the game's order
- Characters moved by the game's animation clips
- Two looks: *accurate*, at the PSP's 480x272, and *enhanced*, at a higher resolution with antialiasing
- A cache of converted textures that rebuilds itself when it is out of date

Not yet: game logic, input, sound, missions, saving, multiplayer. Fireteam Bravo 1 images open, but its levels and models
are refused. Behaviour was compared with PPSSPP, in one mission, and never with a real PSP.
Known gaps are in [docs/open-items.md](docs/open-items.md).

## Try it

Linux, with [Flatpak](https://flatpak.org) and a driver for Vulkan 1.3. Everything else comes from the Flatpak SDK; 26.08 is the one in
use here:

```bash
flatpak install flathub org.freedesktop.Sdk//26.08
```

List the files with models:

```bash
tools/view.sh /path/to/disc.iso
```

Show one, by any part of its path:

```bash
tools/view.sh /path/to/disc.iso RUN/WOODLAND.ZDB --play
```

The first run builds the viewer. Drag to look, W A S D Q E to move, M to change between accurate and enhanced, T and G for the
next and previous animation. `tools/view.sh IMAGE --help` prints all keys and options. The window needs Wayland, and has
so far been run on the software driver only.

## Develop

The gate needs Python 3 too. It builds with sanitizers and runs all tests. None of them needs a disc or a GPU:

```bash
python3 tools/check.py
```

Run it on every commit:

```bash
git config core.hooksPath .githooks
```

| | |
|---|---|
| [docs/architecture.md](docs/architecture.md) | Modules and decisions |
| [docs/re/](docs/re/README.md) | File formats and behaviour of the game, each claim with its evidence |
| [docs/harness.md](docs/harness.md) | Driving PPSSPP to check those claims |
| [docs/open-items.md](docs/open-items.md) | What is unknown, missing or a known risk |
| [CLAUDE.md](CLAUDE.md) | Rules for code and for reverse engineering, for people and tools alike |

The rules that matter most: no game content in the repository, in any form; no disassembly or decompiler output, not even
reworded; engine code is written from the specs in `docs/re/`; no PPSSPP code in the engine.
Much of the code was written with an AI assistant, Claude.

## License

Copyright (C) 2026 the socom-me contributors.

socom-me is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
version. It comes without any warranty. See [LICENSE](LICENSE). SPDX: `GPL-3.0-or-later`.

The patches in `tools/harness/patches/` change PPSSPP and are under its license, `GPL-2.0-or-later`.

| Used, not included | License |
|---|---|
| SDL3, zlib | Zlib |
| Vulkan loader | Apache-2.0 |
| Vulkan headers | Apache-2.0 OR MIT |
| shaderc's glslc, to build shaders | Apache-2.0 |
| PPSSPP, a separate program for checking | GPL-2.0-or-later |

The license covers this engine. It gives no rights to the games.

SOCOM is a trademark of its owner. This project is not affiliated with or endorsed by Sony Interactive Entertainment or
the games' developers.
