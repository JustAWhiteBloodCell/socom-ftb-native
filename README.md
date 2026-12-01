# socom-me

A from-scratch C++ engine that runs the SOCOM games of the PSP from your own disc image, starting with
*SOCOM: U.S. Navy SEALs Fireteam Bravo 2*. Not an emulator: no PSP code runs in it. It comes without the games and
downloads nothing: you need an ISO or CSO of a disc you own.

| | |
|---|---|
| ![Three guards, two of them firing](docs/screenshots/shooting.png) | ![Two characters seen from behind in a level](docs/screenshots/walking.png) |
| ![A character and two guards in a room](docs/screenshots/character.png) | ![A level from above](docs/screenshots/level.png) |

The engine's own pictures, with art read from the disc. One view in both looks: [enhanced](docs/screenshots/mission-enhanced.png),
[accurate](docs/screenshots/mission-accurate.png) (480x272).

## Status

**In development.** You can go from the menus into any unlocked mission, walk, shoot and do most objectives.
All 14 missions reach their end in an automated test, ten of them by shortcuts; nobody has played one through by hand.
Last updated 2026-11-30.

<!-- One short line a row. Details belong in docs/, gaps in docs/open-items.md. -->
| | Part | Now |
|---|---|---|
| ✅ | Disc, models, textures, levels, animation | Read from the ISO or CSO |
| ✅ | Graphics | Vulkan and OpenGL, accurate or enhanced |
| ✅ | Movement, camera, collision | Close to the game's, odd on the steepest slopes |
| 🟡 | Shooting | The weapon wheel, frag grenades and medkits; no scopes, smoke or stun |
| 🟡 | Enemies and teammate | See, hear, chase, shoot and patrol; the teammate takes six orders |
| 🟡 | Missions | Scripts and objectives run; some orders and cutscenes are missing |
| 🟡 | Menus and HUD | Campaign works, and missions can be lost and played again; no films or profiles |
| 🟡 | Sound | Menus and missions; callouts in part, films are silent |
| 🟡 | Controls | Keyboard and mouse, gamepad, or the PSP's, changed and kept with F2 in a mission. Mouse (wheel and clicks in menus, no pointer) and gamepad untested by hand; the menus' own keys are fixed |
| 🟡 | Mods | Your own files in place of the disc's ([how](docs/design/overrides.md)) |
| 🟡 | Windows and macOS | Built on GitHub, never run |
| ❌ | Fireteam Bravo 1 | Images open, levels do not |
| ❌ | Multiplayer | Not started |

Behaviour is checked against PPSSPP, never a real PSP. Every known gap: [docs/open-items.md](docs/open-items.md).

## Play

Linux with Wayland, [Flatpak](https://flatpak.org), and Vulkan 1.3 or OpenGL 3.3:

```bash
flatpak install flathub org.freedesktop.Sdk//26.08
```

```bash
tools/launch.sh
```

The first run builds it. Choose your disc image and settings in the window, then play. **F2** in a mission shows the controls and changes them, **F1** the objectives.

Without the launcher (add `--help` for all options):

| | |
|---|---|
| `tools/menu.sh disc.iso --boot` | The game from its title screen |
| `tools/play.sh disc.iso MOUNTAIN_SP/ISLAND_M` | One mission |
| `tools/view.sh disc.iso MOUNTAIN_SP/ISLAND_M` | Look at a level or model |

<details><summary>Building for Windows and macOS</summary>

Never run there ([O23](docs/open-items.md)), so expect to fix things. You need a recent GCC, CMake, Ninja, SDL3 3.2 or later, zlib, Vulkan headers and loader, `glslc`,
and libavcodec with pkg-config: from MSYS2 on Windows, from Homebrew with MoltenVK on macOS. `-DSOCOM_LIBAVCODEC=OFF` builds without music and speech.

```bash
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build/release --target socom_launcher
```

GitHub also makes a Linux AppImage (x86-64, Debian 13 or newer) on each push to main, among the files of each run for those signed in. A folder for Windows (x86-64) and an app for macOS
(Apple silicon) that bring what they need along are written to be made there too, and have not been yet ([O23](docs/open-items.md)). Both are signed by nobody, so the system warns.
Their libavcodec is FFmpeg 7.1.5 with two decoders, as `tools/codec.sh` builds it, under the LGPL.

</details>

## Develop

`python3 tools/check.py` builds with sanitizers and runs all tests, without a disc or GPU. To run it on every commit:

```bash
git config core.hooksPath .githooks
```

| | |
|---|---|
| [CLAUDE.md](CLAUDE.md) | Rules for code and reverse engineering |
| [docs/architecture.md](docs/architecture.md) | Modules and decisions |
| [docs/re/](docs/re/README.md) | The game's formats and behaviour, with evidence |
| [docs/harness.md](docs/harness.md) | Checking those claims against PPSSPP |
| [docs/capabilities.md](docs/capabilities.md) | Who works on what |

No game content (those screenshots aside), disassembly or decompiler output in the repository, and no PPSSPP code in the engine.
Much of the code was written with an AI assistant, Claude.

## License

Copyright (C) 2026 the socom-me contributors.

socom-me is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
version. It comes without any warranty. See [LICENSE](LICENSE). SPDX: `GPL-3.0-or-later`.

The patches in `tools/harness/patches/` change PPSSPP and are under its license, `GPL-2.0-or-later`.

<details><summary>Third-party software</summary>

| Used, not in this repository | License |
|---|---|
| SDL3, zlib | Zlib |
| FFmpeg's libavcodec and libavutil (optional) | LGPL-2.1-or-later, GPL in some builds |
| Vulkan loader | Apache-2.0 |
| Vulkan headers | Apache-2.0 OR MIT |
| EGL and OpenGL headers | Apache-2.0, MIT |
| libglvnd (EGL) | MIT and others of its kind |
| shaderc's glslc, to build shaders | Apache-2.0 |
| PPSSPP, a separate program for checking | GPL-2.0-or-later |

</details>

The license covers this engine, not the art in the screenshots. It gives no rights to the games.

SOCOM is a trademark of its owner. This project is not affiliated with or endorsed by Sony Interactive Entertainment or
the games' developers.
