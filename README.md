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
All 14 missions reach their end in an automated test, with the steps and the objectives' states that the game had; nobody has played one through by hand.
Last updated 2026-12-02.

<!-- One short line a row. Details belong in docs/, gaps in docs/open-items.md. -->
| | Part | Now |
|---|---|---|
| ✅ | Disc, models, textures, levels, animation | Read from the ISO or CSO |
| ✅ | Graphics | Vulkan and OpenGL, accurate or enhanced |
| ✅ | Movement, camera, collision | Close to the game's, odd on the steepest slopes |
| ✅ | Shooting | The weapon wheel, all grenades, medkits, scopes, launchers, charges, Claymores laid (not set off, O29) |
| ✅ | Enemies and teammate | See, hear, chase, shoot, reload and patrol; the teammate takes orders, throws when told and is helped up |
| ✅ | Missions | All 14 and dynamic ones run to their end, with cutscenes, air strikes and supply drops |
| ✅ | Menus and HUD | All of the campaign's menus, armory, team and results pages, and the HUD; some of the game's rules are guessed ([open items](docs/open-items.md)) |
| ✅ | Sound | Menus and missions: music, voices, ambience by place, steps and landings |
| ✅ | Controls | Keyboard, mouse or gamepad, changed with F2 or in the launcher, with an aim assist setting; played by hand, on a Steam Deck too |
| 🟡 | Mods | Your own files in place of the disc's ([how](docs/design/overrides.md)); mission scripts as text, compiled back ([language](docs/design/mission-dsl.md)); played in the real game from a patched ISO copy |
| 🟡 | Windows and macOS | Built and packaged on GitHub; Windows played by hand with mouse and keyboard, macOS never run |
| 🟡 | Fireteam Bravo 1 | Front end to its main menu; all 14 missions play with doors, camera, armour, routes, regions, guards that sleep and wake by team, and teammate orders; HUD with compass, waypoints and the tactical map (no objectives on it or pause menu yet) |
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

The first run builds it. Choose your disc image and settings in the window, then play. **F2** in a mission shows the controls and changes them, **F1** the objectives. **Escape** closes a page, and else asks before it quits.

Without the launcher (add `--help` for all options):

| | |
|---|---|
| `tools/menu.sh disc.iso --boot` | The game from its title screen |
| `tools/play.sh disc.iso MOUNTAIN_SP/ISLAND_M` | One mission |
| `tools/view.sh disc.iso MOUNTAIN_SP/ISLAND_M` | Look at a level or model |

<details><summary>Building for Windows and macOS</summary>

Never run there by hand ([O23](docs/open-items.md)), so expect to fix things. You need a recent GCC, CMake, Ninja, SDL3 3.2 or later, zlib, Vulkan headers and loader, `glslc`,
and libavcodec with pkg-config: from MSYS2 on Windows, from Homebrew with MoltenVK on macOS. `-DSOCOM_LIBAVCODEC=OFF` builds without music and speech.

```bash
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build/release --target socom_launcher
```

GitHub also makes a Linux AppImage (x86-64, Debian 13 or newer), a folder for Windows (x86-64) and an app for macOS (Apple silicon) on each push to main, among the files of each run for those
signed in. They bring what they need along. Those for Windows and macOS are signed by nobody, so the system warns.
Their libavcodec is FFmpeg 7.1.5 with two decoders, as `tools/codec.sh` builds it, under the LGPL.

On a Steam Deck, add the AppImage to Steam as a non-Steam game and start it from there, so the controls come as a gamepad ([O37](docs/open-items.md)).
`SOCOM_LOG_INPUT=1` writes every gamepad and input event to stderr, for when something does not respond.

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
