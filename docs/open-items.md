# Open items

- **O2** The game has no fixed tick: one update per frame, with the frame's time up to 0.125 s
  ([re/gameplay-player.md](re/gameplay-player.md)). The engine's own step is undecided. The frame rate on a real PSP is unknown.
  The ZDB and ZAR containers have specs, and ASST and ISLE
  entries have a wrapper and object tables. FTB2 meshes decode down to
  vertices, textures and draw state, and levels to placed objects. FTB1 draw lists, bones, second-table objects and other types are unknown.
- **O3** clang-format and clang-tidy are not installed; only the compiler and `tools/check.py` enforce style.
- **O4** Cross-platform float determinism is undecided (one platform first).
- **O5** Exact repeats hold within one renderer, software or Vulkan: to 5.5 s from an early menu and from four states in missions, on one machine. Earlier, on another
  machine, runs in a mission parted after 1 to 5.5 s by a few CPU ticks ([re/gameplay-state.md](re/gameplay-state.md)), cause unknown, so compare there with a tolerance, not by RAM hashes.
  Between the two renderers a mission parts in the first frame, why is not known ([harness.md](harness.md)). Network, and Vulkan on other cards, are untested. About half of the
  `watch_*` and all `compare_*` scripts have not been run since Vulkan became the default; those that read pictures ask for software.
- **O6** Live evidence covers ZDB loads at boot on FTB2 only. FTB1, level loads and the ZAR directory read are
  still to be watched. Meshes: addresses at the first menu, and draws in one recorded frame (one-off).
- **O7** A boot is not exactly repeatable from the entry point: samples taken at the same emulated times differ
  between runs. Exact runs need a saved state (see harness.md).
- **O8** No mipmaps: they would be faster and calmer, but change the pictures.
  Lighting and skinning are done on the CPU. Accurate does not reproduce the PSP's filtering, dithering or depth behaviour yet.
- **O9** The Vulkan validation layers are not in the SDK, so nothing has been run under them.
- **O10** Vulkan has only run on the software driver: the machine here is a virtual one that passes on OpenGL (virgl) but
  not Vulkan. OpenGL has run on one card (AMD, through virgl) and on the software driver. In a window OpenGL shows no more pictures than the
  display's rate by its own clock, as virgl did not wait for the display; tearing was not looked at. GTK
  window decorations abort there too; run with `LIBDECOR_PLUGIN_DIR=/nonexistent`.
- **O11** The cache has no size limit and no check that a converter's version was bumped. FTB2 textures take
  181 MB. A warm run is only a little faster than a cold one, as reading the disc and hashing dominate.
- **O12** Pixel decoding was compared with PPSSPP only, never with a real PSP. DXT1 color rounding is the doubtful part.
  Mipmapped texture records (3 on FTB1) are refused.
- **O13** On a shared folder (virtiofs here) checking or opening a file while it is replaced can fail with ESTALE (in
  80,000 tries: 4 checks, 4,768 opens, never more than twice in a row). The cache tries both again, ten times at most.
- **O14** Accepted risk: the store test's `threads` case may still fail now and then on a shared folder. Before the
  last change for O13 it failed 1 run in 300; since then, 0 in 100, which is too few to tell. The failures counted
  so far were entries missed while being replaced, never wrong data, so a player loses time only. The test also
  uses scratch folders with fixed names under the current directory, so two copies run there at once break each
  other. If the gate fails on it, rerun it alone; a failure that is not a missed entry is a new bug.
- **O15** What a mission starts without is known from its files (actions.md), but not what it then shows or hides by
  itself. The viewer takes all ACTN entries of a level's directory together, also where each belongs to another kind
  of multiplayer game. The rule was seen in one mission; the test profile could start no other.
- **O16** Animations: events, when the game changes to another one, and what it turns by itself are unknown. How it changes was watched on
  the player only; the engine's own steps were not compared with the game frame by frame. What an
  action plays is read ([re/animsets.md](re/animsets.md)), but not when the game starts one, how it picks by weight,
  and which of two files with a number it takes. Blends by speed are read and mixed, but the turns of blends that stay in
  place were not watched, so swimming goes round in a thirtieth of a second. 227 of 367 clips, 181 of 317 actions
  and 22 of 39 styles have no name.
- **O17** Walking in the engine: what is kept while falling, other speeds than full and half while turning, turning while walking back,
  and how far up or down the ground may be in one step (6.5) are ours. Ceilings, other characters and moving things are not collided with.
  In wedges the game jams and slips by turns and the engine goes on; on faces of 50 to 60 degrees the game's player hangs and climbs a
  little, the engine's stops; over low edges the game's is lifted ([re/contact.md](re/contact.md)). `tools/harness/compare_walks.py` shows
  walks into such places and claims nothing about them. Backing aside depends on the length of a
  frame in the game; the engine's is 1/60 s ([re/speeding-up.md](re/speeding-up.md)). Water deeper than 14 slows no more, which is ours.
  All nodes of a level collide except those it starts without. Numbers of the game's data files are in `rules.h`, not read from the disc.
- **O18** `socom_play`: one level and its player, as the mission starts them; levels for several players have none, so `--character` gives one. One
  mission's start is not found ([re/characters.md](re/characters.md)), so it begins somewhere on the ground, as levels for several players do. Equipment that is chosen before a mission is not.
  The other people ([re/people.md](re/people.md)) only stand, all with the same clip as the player: they do nothing, nothing collides with them, and where nothing is
  below a cell they float. Of each set of single people one is there, and which run of the game has which people is not known; `--people` is a seed. What a character
  holds changes only with the animation: no other weapon is taken, and the second always hangs at the thigh. The satchel is hidden by its
  name, as it was seen; the rule is not known. Which way a character leans or looks, the camera's pull-in at walls, its
  height while a stance changes and crouched running are ours. One saved state, which a new one replaces. Keys cannot be changed yet.
  `Controls`, and `Library::discId` and `collision`, have no tests of their own: they were run by hand and on the disc.
- **O20** Missions ([re/story.md](re/story.md)): people are restrained, charges planted, things picked up and photos taken by hand, and people are killed by scripts and the player's weapons. Not yet: what the teammate is ordered to do (kind 7), airstrikes,
  satchels (the simulation has the teammate plant one, the menu and saved states too, but nothing offers it yet: `sim::tell` with `Plant` and `HudView::Seen::plants` wait for `src/sim/action.*`), messages with numbers in them, striking down someone armed before restraining them, or rescuing in other ways. Ours are how long planting and picking up take, how near the reticle has to be to a charge, how far photos go (120) and how near the middle, and which things to find are in a run:
  one of each set with a title, where the second mission has three of six sets. What is taken, or not in the run, is not drawn (nodes of things to find that are a choice), and what is in the run is; charges change the level only where a script does it. Objects that scripts look at, or whose own script tells others, are used, of sorts 0 and 2 of ACTN; ladders and the rest of sort 2 are not, and the crosshair is not asked for. `disc_story IMAGE hands` does 136 of 139 tasks by the buttons from places around them; two photos of one mission and a stash of another it does not. Looking through the binoculars is the usual camera. Who is restrained lies in a clip that is chosen by its name; how they get there is not animated, nor is restraining, planting or picking up. Enemies notice, turn and shoot ([re/gameplay-ai.md](re/gameplay-ai.md) says what of that is ours) but do not take cover, change from one map of ways to another, throw or reload, who runs does not raise their weapon and has no way round others, the teammate takes only six orders and throws nothing, and shots have no light, sound or animation. Conditions INVIEW and most of INSTATE are never true, parameters other than health and sleep are not there, and most orders (GOTO, MESSAGE, sound, HUD, objects) do nothing.
  All 14 missions end in `disc_story play`, but only four in the way the game goes ([re/story.md](re/story.md)), and none was played by hand to its end. Single people for tasks are on the side of enemies, as one armed one nearly is, and only what they hold tells whether they are fought; friends of groups fight, those with names do not, as their sides have it in the game (cleangirl of the second mission was not looked at, [re/gameplay-ai.md](re/gameplay-ai.md)). What is used starts its script. Scripts show and hide nodes of the level and turn doors, but move nothing else (commands 15 to 1D), nor what is in the files of scenes. Doors are opened and shut by the player only, and the ways of others do not know of them. People surrender only by scripts, not by what is done to them, and are then shown in a clip that is chosen by its name, with their weapon. Variables of the campaign begin as in a new one. How many items a run has is not known. A mission fails by the player's death, the teammate's, and a primary objective's ([re/gameplay-missions.md](re/gameplay-missions.md)); scripts cannot end it, the teammate cannot be helped up, nothing is told on the screen but the darkness, whose times are by eye, and one that is won cannot be lost any more. The dead player lies in the prone pose at once. WAIT_UNTIL looks in every step, not every few.
- **O19** Interface ([re/ui-movies.md](re/ui-movies.md)): `socom_menu` plays the menus, and `socom_play` shows the HUD, which only looks: what its movies set of scripts' variables stays its own. It has no concealment, actions, teammate's state or team menu; its map does not go to things that are to be destroyed, and its pages close without their movies' ends ([re/ui-hud.md](re/ui-hud.md)). The menus' scripts run. Behind them are no sounds, films,
  profiles, memory card, keyboard or network, nor the missions that are made up as they come, which the map offers where one was won (starting one goes back to the lobby): calls for those are counted and told, and menus that wait for them stay. The way into the campaign and its map work, with films left out; the
  map does not show the command equity of a mission, whose rule is unknown ([re/ui-missions.md](re/ui-missions.md)), nor anything of one that is played again, and of the mission's lobby the armory only looks, without the soldier, air strikes and supply drops are empty, and influence is always that of a new profile. A mission is played by another program, which the menus run with a window of its own; a won one opens the next, but what it earned is empty, a lost one is as one that was left, the same mission cannot be played again, and of a profile only missions, kept variables (by a likely tag) and five options stay when `socom_menu` ends. Five of 3,863 frames of the walks
  differ from PPSSPP and are not understood ([re/ui-menus.md](re/ui-menus.md)). Holding a button does not repeat.
  A picture in a text is taken from its first frame. Pictures that
  code puts in (a mission's, characters) are missing, and 16-bit colors with dithering too. The game advances
  its movies one frame on each of its own frames, whatever the movie's rate, so what the engine's rate should be depends on the PSP's frame
  rate (O2). Code of the movies sets the variables of mission scripts and starts scripts, so what it keeps is simulation state. Unknown
  parts are at the end of each ui spec.
- **O21** Shooting ([re/weapons.md](re/weapons.md)): of the wheel there are no grenades that do not go off with fragments; the binoculars look and zoom (`Input::zoomIn`, `zoomOut`, which no button is bound to yet), without airstrikes and supply drops, and photos are still judged from behind the player, by `src/sim/action.*`; it is drawn without its pictures, and a grenade in the hands is not, nor the arc of where it would go. With the second weapon in the hands standing and walking look the same. Reloading, throwing and changing weapons are animated standing still and, of the upper body, while one goes upright or crouches, but not while one crawls; a throw to the side has no clip of its own. How fast a grenade turns that flies is ours. Scopes are not used. Where a
  shot starts, the shapes that are hit (of who crouches or lies too), who counts as an enemy, and whom target lock takes are ours; it turns the player but not the camera's pitch. A long press
  for a second reload, as measured, is not modelled. Bullets are stopped by all that is collided with except water and materials 2 to 7, and so is what people see, which was not measured; glass and fences may let them through too. There are no sounds and no marks, and what the scripts of effects have besides particles is not shown ([re/effects.md](re/effects.md)); the flash of a shot was not compared with the game. Enemies who sleep cannot be hit; since what
  wakes others is not known, those within 600 can be. The dead who lay stay so, and all keep their weapons. That who is hit neither goes nor shoots for that long is ours. Nobody shoots at the player. `State::shots` is for those who will hear them. The damage of 35 points
  and the resting cone's 1.1 were measured with one rifle.
- **O22** `socom_play` keeps `quick.save` in the cache directory, which may be cleared (D4). It belongs in the data directory, as the campaign is.
- **O23** Windows and macOS have never been run, and are built only on GitHub (`.github/workflows/systems.yml`), where no picture is drawn: there is no compiler for them here. Written for them and unseen are the directories, the manifest and
  EGL left out (Windows, meant for MSYS2's GCC), and Vulkan through MoltenVK (macOS). On Linux it builds without OpenGL, and `gl.cpp` compiles without EGL.
  `src/overrides` reads folders in POSIX ways only: on Windows the disc is played alone, and `--overrides` is refused. On Windows the menus and missions open a console. `tools/package.py` and `tools/codec.sh` package for both (a folder with DLLs; an app with dylibs and MoltenVK, signed ad hoc), and were only run on made-up files: no run on GitHub has made either, so whether FFmpeg builds there, every license is found, every library of the system is on the list, and the programs start from the package is open. A run shows those; it cannot show a picture of the game, that the Vulkan loader finds MoltenVK in the app, or what Windows and macOS say to a download signed by nobody. The macOS app needs the macOS that made it or a newer one. All builds and links on both (macOS: GCC on Apple silicon), and all tests but `render` and `scenery`, which draw and are not run there, pass on both (124e7ca; 2a59102 and 01daf30 failed in `scenery` only, before it was left out). The AppImage is made on GitHub, where its launcher opens and draws once without a window; no one has run it on a desktop. Of the launcher
  in a real window, Play, the programs it runs and coming back were tried on Linux; the file dialog, dropping files, gamepad and full screen were not. Letters other than ASCII are shown as `?`.
- **O24** With GCC older than 16, `maybe-uninitialized` and `free-nonheap-object` are warnings and no errors (`CMakeLists.txt`): GCC 14 gives them for `src/sim/ai_way.cpp`,
  `src/cache/store.cpp` and `src/ui/code.cpp`. The first was read and is false; the other two point into the standard library and were not traced. Goes once the Linux build (Debian 13) has a newer GCC.
- **O25** Controls (D53): **nobody has tried the mouse, the right stick and the triggers by hand**; that is the user's to do. Tested is what SDL gives without a desktop: events that are pushed, a
  virtual gamepad, and a window of the dummy driver whose mouse is taken. `socom_play` was not run with any of them. Sticks and the mouse's motion cannot be changed or swapped, the wheel is no key, and only the first gamepad steers. The usual
  speeds, half with binoculars, the quarter second of zoom for a click of the wheel and how far a flick goes in the team menu are ours. Target lock turns the player as on a PSP whatever the mouse does. On the pages of
  the HUD the mouse has no pointer: the wheel goes up and down, left chooses, right closes, the map is dragged, a flick chooses a side of the team menu. A binding that is put up and down twice between two steps counts once.
- **O26** `socom_menu`: F2 tells its keys, which cannot be changed (missions' can). The mouse has no pointer there, as the menus have none: the wheel goes up and down, left is cross and right circle. Tested as events; nobody has
  used it by hand. The game's own pause menu has no entry for the controls.
- **O27** Optimizations (`renderer`). `socom_play --bench` on one machine (Iris Pro 580, Vulkan, 300 pictures while turning at the start of three missions), ms a picture, Enhanced: 16.1, 18.9 and 12.7 before, 6.3, 4.7 and 5.1 now,
  of which the program itself takes 0.6 to 1.0 (before, 4.4 to 10.2). What is left is the card's, likely many layers of what is translucent or has holes, at four samples. Options, of which most change pictures: mipmaps, opaque batches from near to far
  (equal depths then fall out otherwise, as the PSP's 16 bits often have them), depths first. Not measured: fights, other cards, the software drivers. The viewer (`socom_assets_view`) still sends its whole model for each picture.
- **O28** Sound ([re/sound-banks.md](re/sound-banks.md), [re/sound-list.md](re/sound-list.md)): films have none. In missions not: what people say of themselves but for their deaths and the player's pain, jumps,
  ambience that is not begun by a script, and where a script's own object is not known its sound is heard as if it were the player's. The player leaves out oscillators of other targets and shapes
  (76 sounds met one), kinds 23 and 43, limits, priorities and reverberation, and counts those it meets; of the list, timed sounds and those of three choices. Streams come from nowhere. Ours are how a child's
  volume counts, that the effects' and speech's options count as the music's does, that scenes have the effects', the range of chance, linear filtering between samples, the envelope's
  rates, which follow the public description of the SPU, a fade of a second, loops of streams in whole frames, that streams go on after a mission where they were, which settings are music, that a bullet in a body is `.BUL_INTO_BODY`, when a pin is pulled, a throw and a charge are heard, how far apart
  steps are and that others' are heard to 250, and that of an impact's script only what begins at once is heard. What scripts began and goes on is beside the saved state (`quick.sounds`) and begun again from its start after loading. Pages of the HUD do not quiet the mission. Streams are read where they are heard, in the program's loop. Nothing was compared with PPSSPP's output by ear or sample. FTB1's banks were not
  tried, and its list is refused. Films are decoded (`disc_films`) and shown nowhere yet; their colors are a guess ([re/films.md](re/films.md)). The minimal libavcodec of the AppImage, Windows and macOS is
  asked for H.264, and is built on GitHub only: no run has made it yet.
