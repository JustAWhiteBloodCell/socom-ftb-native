# socom-me

An open-source engine, written from scratch in C++, that aims to run the SOCOM games of the PSP from your own
disc image. *SOCOM: U.S. Navy SEALs Fireteam Bravo 2* comes first.

It is not an emulator: no PSP code runs in it. It comes without the games, and downloads nothing. You need an
ISO or CSO image of a disc you own.

## Current state

**No game yet, but you can walk about.** It reads the disc, shows what is on it, and lets you walk through a level as a character. Last updated 2026-11-30.

| A mission's start, *enhanced* | The same, *accurate* (480x272) |
|---|---|
| ![A level drawn at a higher resolution with antialiasing](docs/screenshots/mission-enhanced.png) | ![The same view at the PSP's resolution](docs/screenshots/mission-accurate.png) |

| The first mission's start, with the teammate | Guards shoot at the player |
|---|---|
| ![Two characters seen from behind in a level](docs/screenshots/walking.png) | ![Three guards, two of them firing](docs/screenshots/shooting.png) |

| A whole level from above, without fog | Guards in another mission |
|---|---|
| ![A level from above](docs/screenshots/level.png) | ![A character and two guards in a room](docs/screenshots/character.png) |

Pictures are the engine's own output, with content read from a disc at run time. They show the games' art, which belongs to
its owners and is not covered by the license below.

| Part, on Fireteam Bravo 2 (UCUS-98645) | State |
|---|---|
| ISO and CSO images, the game's archives | Works |
| Models, textures, levels with placed objects | Works |
| Lighting of characters, fog, sky, moving textures, drawing order | Works |
| Menus and HUD | Compiled Flash 4 movies ([spec](docs/re/ui-movies.md)). `socom_menu` plays the menus with keyboard or gamepad: movies open, close and ask by themselves, and 3,858 of 3,863 frames of seven walks are drawn as in PPSSPP. Their scripts run, so the campaign opens, and choosing a mission shows its briefing, intel and armory, deploying starts it in `socom_play`, and winning it opens the next ([spec](docs/re/ui-scripts.md)). The clicks and the music of the menus are heard, from the disc's sound banks and streams. No films, profiles or network behind them. In missions the HUD shows names, health, postures, compass, ammunition and reticle ([spec](docs/re/ui-hud.md)); so do the tactical map and the pause menu; concealment and actions are empty |
| Skinning and animation clips | Works, with walking and running mixed by speed and fades from one to another. Names known for 140 of 367 clips |
| Which clip an action plays | Read; the viewer plays actions by name. Walking picks its clips, nothing else decides on actions yet |
| Accurate and enhanced looks, cache of converted textures | Works |
| Vulkan and OpenGL | Both draw the same pictures, at most 0.005% of the pixels apart. The engine picks one that a graphics card runs; `SOCOM_RENDERER=vulkan` or `opengl` picks it by hand. The level stays on the card, which also poses and lights people; `socom_play --bench 300` says how long the parts of a picture take |
| Walking about: stick, speeds, stances, turning, camera, collision | Works in `socom_play`. 37 walks stay within 4 units of the game's in one mission, up to 343 units long, along walls, up ramps and steps too; in wedges and on faces of 50 to 60 degrees it differs ([spec](docs/re/contact.md)) |
| The player's outfit, gear and rifle, and where a mission starts | From the disc, for all 14 missions (the start for 13) ([spec](docs/re/characters.md)). Compared live in one |
| Launcher | A window to choose the disc image, look, graphics, full screen, where to start and a new campaign (`socom_launcher`). Written for Linux, Windows and macOS, and so far run on Linux only |
| Files of your own in place of the disc's | Whole files, from a folder, in `socom_play` and `socom_menu` ([how](docs/design/overrides.md)). Single entries of archives not yet. Not on Windows. Saved states belong to the files they were made with |
| Keyboard, mouse and gamepad, save and load of the state, speed of the game | Modern controls (two sticks, or keys and mouse) or the PSP's, chosen in the launcher; F2 shows them. Not tried by hand yet. Keys and the speed of the mouse are fixed, and there is one saved state |
| Missions | Scripts, variables and objectives run: after the same time 155 of 156 blocks of scripts are where the game's are, in four missions ([spec](docs/re/story.md)). A test program takes missions 1 to 3 and 5 to their ends as the game goes, and the other ten to theirs, by shortcuts. Doors open and shut, and scripts show and hide parts of the level. By hand enemies can be shot, people restrained, charges planted, things picked up and photos taken; 136 of 139 such tasks of the 14 missions can be done with the buttons from around them, as a test program tries. Not yet played through by hand. `F1` shows the objectives |
| Teammate, enemies and hostages | Stand where a mission has them, dressed and armed from the disc, in all 14 missions ([spec](docs/re/people.md)); compared live in four. Who is against the player notices by sight and sound, turns, tells others, runs after them and shoots back, and patrols its route ([spec](docs/re/gameplay-ai.md)); the teammate follows, takes the player's stance, shoots back, and takes six orders from the menu on circle (G), two of them about what the crosshair is on; friends in the village fight enemies; a mission is lost when the player or the teammate dies or a primary objective fails. Which of the possible ones are there is chosen by a seed |
| Shooting | The player's weapons from the wheel, grenades and medkits. The rifle: bursts and single shots, reloading, scatter, damage by part of the body, armour and distance, and target lock, with the weapons' numbers from the disc ([spec](docs/re/weapons.md)), measured live on one rifle. The dead lie down. Reloading and throwing are animated standing still. Flashes, smoke, explosions and what bullets do to walls are the disc's own particles, by weapon and material ([spec](docs/re/effects.md)); the flash was not compared with the game. No smoke, stun or gas grenades, and no sounds |
| Sound | In the menus: effects of the sound banks ([spec](docs/re/sound-banks.md)), music and speech ([spec](docs/re/sound-list.md)), as their scripts and movies ask. Nothing in missions yet. Streams need libavcodec, which can be left out (`-DSOCOM_LIBAVCODEC=OFF`) |
| What others do, multiplayer in the engine | Not started |
| Fireteam Bravo 1 | Images open; levels and models are refused |

Behaviour was compared with PPSSPP, in one mission, and never with a real PSP. Known gaps are in
[docs/open-items.md](docs/open-items.md).

## Try it

Linux, with [Flatpak](https://flatpak.org) and a driver for Vulkan 1.3 or OpenGL 3.3. Everything else comes from the Flatpak SDK; 26.08 is the one in
use here:

```bash
flatpak install flathub org.freedesktop.Sdk//26.08
```

Choose the image and settings in a window, and play:

```bash
tools/launch.sh
```

The first run builds it. Arrow keys and Enter, mouse or gamepad; a file can be dropped on it too. It keeps what was chosen, and comes back when the game ends.

Or run the programs one by one. List the files with models:

```bash
tools/view.sh /path/to/disc.iso
```

Show a level by any part of its path:

```bash
tools/view.sh /path/to/disc.iso MOUNTAIN_SP/ISLAND_M
```

Or a character, playing a clip, or an action with `--action forward --speed 45` in place of `--play` (Z and X change the speed):

```bash
tools/view.sh /path/to/disc.iso MOUNTAIN_SP/VCOMMON_SP --mesh 1 --play
```

Walk about, as the player of a mission and from where it starts:

```bash
tools/play.sh /path/to/disc.iso MOUNTAIN_SP/ISLAND_M
```

W A S D go, the mouse looks, its left button fires and its right one locks on a target; F2 shows all keys, and Escape quits. On a gamepad the left stick goes, the right one
looks, the triggers fire and lock, and pressing the right stick shows the buttons. `--controls legacy` is as on a PSP, with one stick that turns. The first run builds it.
The mouse and gamepads are written and tested without a hand, and have not been tried with one.

Play the menus, from the main lobby:

```bash
tools/menu.sh /path/to/disc.iso
```

Arrow keys; X or Enter is cross, Z or Backspace circle, A square, S triangle, Q and W the shoulder buttons, Space start, Tab select, R starts over, M changes the look,
Escape quits. `--boot` starts as the game does. What the menus asked for that the engine cannot do yet is told at the end. `--no-sound` keeps quiet.

In the viewer: the first run builds it. Drag to look, W A S D Q E to move, M to change between accurate and enhanced, T and G for the
next and previous animation. `tools/view.sh IMAGE --help` prints all keys and options. The window needs Wayland, and has
so far been run with OpenGL on one graphics card, in a virtual machine, and on the software drivers.

### Windows and macOS

Not tried yet ([open items](docs/open-items.md), O23), so expect to fix things. GitHub builds both on each push to main (`.github/workflows/systems.yml`), and an AppImage for Linux (x86-64, Debian 13 or newer) among the files of each run, for those who are signed in there. It needs a recent GCC, CMake, Ninja, SDL3 3.2 or later, zlib, Vulkan headers and loader, `glslc`, and
libavcodec with pkg-config, or `-DSOCOM_LIBAVCODEC=OFF` for a build without music and speech: on Windows those of MSYS2, on macOS those of Homebrew with MoltenVK. Then, in either:

```bash
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build/release --target socom_launcher
```

The program is `build/release/socom_launcher`.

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
| [docs/capabilities.md](docs/capabilities.md) | Who works on what, when several sessions do at once |
| [CLAUDE.md](CLAUDE.md) | Rules for code and for reverse engineering, for people and tools alike |

Draw the screenshots above again:

```bash
tools/screenshots.py /path/to/disc.iso
```

The rules that matter most: no game content in the repository, those screenshots aside; no disassembly or decompiler output, not even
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
| EGL and OpenGL headers | Apache-2.0, MIT |
| libglvnd (EGL) | MIT and others of its kind |
| shaderc's glslc, to build shaders | Apache-2.0 |
| PPSSPP, a separate program for checking | GPL-2.0-or-later |

The license covers this engine, not the art in the screenshots. It gives no rights to the games.

SOCOM is a trademark of its owner. This project is not affiliated with or endorsed by Sony Interactive Entertainment or
the games' developers.
