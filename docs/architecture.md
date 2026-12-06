# Architecture

Status: `disc` works. `vfs` reads ISO9660. `formats` opens the ZDB and ZAR
containers, ASST and ISLE parts, Fireteam Bravo 2 meshes, texture records
and the pixels of every texture format. `cache` stores
converted assets, and `convert` makes textures (cached) and lit, posed models (not). `assets` loads a level or model with its
textures, and places a level's objects. `render` draws textured triangles with the PSP's blend modes offscreen and `platform` shows them in a
window. `socom_assets_view` shows a disc's models. `ui` plays menus, and `socom_menu` shows them. The rest is design.

    disc (ISO, CSO) -> vfs -> formats -> convert + cache -> assets
                                                               |
    platform (SDL3) -> input map -> simulation (state) -> render (Vulkan or OpenGL), audio

| Module | Job | May depend on |
|---|---|---|
| `disc` | Random-access sectors from an ISO or CSO | nothing |
| `vfs` | ISO9660 and game archives as one file tree | `disc` |
| `overrides` | Files of the player's in place of the disc's ([design](design/overrides.md)) | `vfs`, `cache` (its hash), `user`, `formats` (ZDBs and what reads their entries), `dsl` (the missions of MINl) |
| `dsl` | The language of missions: its words, forms, names and messages ([design](design/mission-dsl.md)) | `formats` (hashes of names) |
| `formats` | Parse game formats into plain structs | `vfs` |
| `user` | Where a system keeps caches and what players made | nothing |
| `launcher` | The choices before playing: settings, image, what is run | `vfs`, `game` (which game a disc is, alone) |
| `cache` | Keys, storage, invalidation | `user` |
| `convert` | Turn parsed data into engine assets | `formats`, `cache` |
| `script` | Run the scripts of the disc: flow, variables, waits | `formats` |
| `ui` | Lay out texts, play movies and draw them, as triangles | `formats` |
| `hud` | What is over the picture of a mission: its movies, compass and reticle | `ui`, `formats` |
| `assets` | Load models and find their textures on the disc | `convert`, `formats`, `cache` |
| `film` | Decode a film's picture by time | `formats` |
| `audio` | Play sound banks and streams: run the banks' programs, decode, mix, and hand it to SDL3's device | `formats` |
| `sim` | Fixed-step game state, save and load | `formats` |
| `render` | Vulkan 1.3 or OpenGL 3.3; Accurate and Enhanced settings | asset types, read-only `sim` state |
| `platform` | SDL3 window, controllers, pacing | everything above |
| `game` | What differs between games: a profile for each, chosen by the disc's ID ([design](design/games.md)). Which game a disc is (`game::identify`) needs nothing else | `disc` (its errors), `assets` (what it hands the library) |
| `apps` | Programs: the launcher (`socom_launcher`), its menus (`socom_menu`, which plays the front end `apps::frontendFor` picks by the profile), the game (`socom_play`), the viewer and the tools that check a disc. Nothing may depend on them | everything above |

## Decisions

- **D1** SDL3, and Vulkan or OpenGL, only. Window, controllers and audio output go through SDL3.
- **D2** Accurate targets PSP-like output (480x272, matching filtering and depth behaviour), close but
  not bit-exact. Enhanced adds resolution, antialiasing and filtering. Both use one renderer.
- **D3** ISO and CSO of one disc share cache entries: keys hash the logical file, not the container.
- **D4** The cache is disposable and lives in the user cache directory, never beside the disc image. What players made is not in it but
  in the data directory of the system (`user`; on Linux `$XDG_DATA_HOME/socom-me`, by default `~/.local/share/socom-me`): the campaign and the launcher's settings. `quick.save` is still in the cache ([open-items.md](open-items.md)).
- **D5** Native engine, not an emulator: no PSP CPU code runs in it.
- **D6** Our save states are our own format. PPSSPP states belong to the harness only.
- **D7** Build and test in the Flatpak SDK, through `tools/check.py`: it has zlib, SDL3 and Vulkan headers.
- **D8** C++23, for `std::expected`. Errors are returned, not thrown.
- **D9** `disc` reads ISO and CSO version 1. A CSO header size of 0 is accepted because common encoders write it.
- **D10** `vfs` reads and checks the whole ISO9660 tree at open. Paths ignore ASCII case. Multi-extent,
  interleaved and extended-attribute files are refused: neither Fireteam Bravo disc has any.
- **D11** `formats` opens containers through a random-access source and loads one entry at a time. ZDB data is
  CRC-checked on every load. ZAR has no checksum, so its users must validate what they read.
- **D12** The container parsers accept both discs. They do not enforce alignment or packing, which differ
  between them and which nothing needs. Unknown versions and nested ZAR entries are refused.
- **D13** The mesh parser accepts only what `docs/re/meshes.md` describes. Indexed or morphed vertices, other
  position formats and the Fireteam Bravo 1 layout are refused by name. Class markers are never matched.
- **D14** Texture records are found by the third object table, never by their marker. A record must be used up
  exactly by its image and palette: a check that only asks whether data fits can pass a wrong layout.
- **D15** `render` needs Vulkan 1.3 or OpenGL 3.3 (D40) and knows no window. It draws into its own image, at the PSP's 480x272 times
  a scale, and `platform` blits that, letterboxed. Accurate is scale 1, one sample and nearest upscaling;
  Enhanced is scale 3, four samples and smooth upscaling.
- **D16** Colors are UNORM from end to end, as the PSP neither stores nor blends with gamma.
- **D17** Pixel tests use the software driver, so they run without a GPU. Their scenes are made in the test.
- **D18** A texture's pixel order is taken from its record, as the game does, never guessed from its format. Forms
  that neither the disc nor `compare_pixels.py` covers are refused.
- **D19** A cache entry is one file: a SHA-256 of the rest, the full key, and the data. It is written beside its
  place and renamed into it. Whatever does not check out is a miss and is rebuilt. Losing the cache, or not
  being able to write it, costs time only.
- **D20** The source hash of a converted asset is the SHA-256 of the record it was made from, so equal records
  share an entry wherever they are. Parsing and decoding are part of a converter: a fix in `formats` that
  changes its output needs a new converter version too.
- **D21** `prune` deletes only regular files with the store's own header, and only for the converters it is given.
- **D22** Draw state follows the PSP in meaning, not in commands: `render` knows five blend modes, hiding clockwise
  triangles, depth writes and dropping pixels by one of the two alpha tests the game's levels have. Texture filtering is linear in the disc viewer.
- **D23** Level meshes are vertex color times texture. Of everything else, weighted lists and lists without vertex
  colors are lit per vertex, as the PSP does, by the UNIV entry of the model's directory or else the first on the
  disc. Brightness is always full. Weighted meshes are shown as
  stored unless a clip is played.
- **D24** A texture hash is looked up in the entry, then its file, then the disc in path order, because one hash
  can name different images. Which one the game takes is unknown beyond the first.
- **D25** Enhanced uses 32-bit depth if the device has it. Accurate uses 16, as the PSP does.
- **D26** A level is drawn as its file lays it out: listed meshes where they are, placements by their matrix and
  color, node meshes with their parents' matrices. Nodes hidden in the file, or at the start of
  a mission, are counted and not drawn. The regions and their spheres are not used to
  cull yet. A region may not reach into the next one, so hostile files cannot make many share their bytes.
- **D27** Skinning and lighting are done on the CPU each time a model is posed, but for a mission's people (D55). The clock of the viewer is real time;
  the simulation will pose by its own steps. The root of a clip stays in place.
  A character is turned with its bones but moved after them, as bone weights do not add up to 1.
- **D28** Fog is worked out for each vertex, as the PSP does, in both modes. A level is drawn in the game's order,
  translucent batches of listed meshes sorted for each picture.
- **D29** A moving texture is a shift the renderer adds, so vertices stay as they are. The scroll table is read only if it
  looks as on Fireteam Bravo 2; otherwise a part has none.
- **D30** The licence is GPL-3.0-or-later. Version 2 alone would not do: the Vulkan loader is linked and Apache-2.0, which
  only version 3 allows. New dependencies must be compatible with it. No PPSSPP code is used all the same:
  the engine is written from our own specs.
- **D31** An animation set is plain data: it says what may be played and by what weight. Whoever picks brings the roll, so
  the simulation can take it from its own seeded state.
- **D32** A pose is made from a mix of clips and a place in their turn. Whoever plays keeps that place and adds
  `turnsPerSecond` times its step, so the simulation can save it, and a change of speed does not make the pose jump.
- **D33** `convert::Motion` is all that an animated character's next step depends on, the pose it fades from included, as plain
  data. It steps by a time that its caller gives. A change of mind in the middle of a fade fades from what is shown.
- **D34** `sim` steps 60 times a second, always by the same time; the game has no fixed step. What does not change (`Ground`, the
  numbers in `rules.h`) is not state. Every field of the state is listed once in `save.cpp`, for saving and loading alike.
- **D35** Something stands as the game's sphere of radius 6 does, found from above with no step of search. Walls are kept away from
  by two more above it, as the game does. Faces have one side. Numbers the game does not tell are marked `ours` in `rules.h`.
- **D36** Faces either hold (up to 50 degrees) or are walls, so a step is: out of walls sideways, then onto what holds. A step that
  would end in a wall or throw someone out backwards is not made. Between 40 and 50 degrees what holds is slid down.
- **D37** The game's loop is in `apps`: it reads input once for every step, steps as often as the speed asks for, and only then looks at
  the state to pose, light and draw. The character's motions are not in the state, so loading one fades into whatever it plays.
- **D38** A material can be flat: its positions are clip coordinates and the scene's transform is left out. `socom_play` draws
  its overlay that way, in the same picture as the rest, so it also works without a window. The overlay reads the
  simulation and is no part of it; its letters are its own, not the game's.
- **D39** Menus and HUD are drawn from the disc's movies by a player of our own: they are no SWF files, and what their code keeps is
  simulation state. `ui` makes plain triangles and knows no renderer. A
  `SessionState` is plain data that the simulation keeps and saves: the movies that are open, each with its `PlayerState` and the lines of a text that are scrolled to, and the popup's variables.
  `Session` does what movies ask of each other; the rest goes to an `Outside`, which the simulation has to be. Until it is, `MenuProgram` of
  `socom_menu` runs the menus' scripts, keeps variables and counts what it cannot do, and tells it. The campaign is `campaign.save` in the data directory (D4), with version, disc
  and checksum: one that is refused is left as it is, and that run is not kept. `--new` begins a new one.
  Code has limits on its steps, stack, texts and clips, and what goes beyond is counted. The parser refuses a thing that holds itself or a later one, and drawing
  stops at a depth and a number, so a hostile movie ends.
- **D40** Two backends behind one `Renderer`: Vulkan, and OpenGL 3.3 for machines whose graphics card has no Vulkan, as virtual ones. Scenes,
  settings and checks are the same, and the pixel tests run on both. Which one: Vulkan on a graphics card, else OpenGL on one, else
  Vulkan without one; `SOCOM_RENDERER` (`auto`, `vulkan`, `opengl`) says otherwise. OpenGL's functions are found at run time. What has
  not changed since the frame before is not sent again, as through a virtual machine that is slow. Without a window the context is EGL's.
- **D41** A character is an asset of pieces: the first has the skeleton, and what is worn or held is moved with its nodes, as `Carried` says.
  Where the weapon is comes from the animation and is part of the pose. Clothes of another climate are other textures, put in when it is loaded.
- **D42** Who is in a mission is chosen once, from a seed, when it starts (`sim::populate`), and is part of the state from then on. The choice is ours; what can be
  chosen is the disc's. Drawing poses one character of each type and puts its model wherever one of them stands in sight.
- **D43** Scripts run in `script::Runner`, one for menus and missions alike. Its `State` is plain data: variables, what runs and where, waits, the random
  seed. Flow, VALVE, WAIT and calls are the runner's; every other command goes to a `Machine` that the owner of the scripts has, which does it, counts it, or has it
  asked again in the next step. `formats::parseProgram` refuses scripts that do not nest; a block that runs too long in a step, or too many of them, are stopped and counted.
- **D44** A mission's scripts and objectives run in the simulation (`sim::step` with a `Story`), which is the `Machine` of its scripts. What is on the disc is no part of the state;
  what `script::State` has, and through its variables how far the objectives are, is. A state that is loaded must fit the story. A command that is not known does nothing and is counted.
- **D45** The HUD only looks at the simulation. `hud::Hud` gets facts and gives draws; it tells movies what is new, by the game's own numbers, and keeps what they set. What is not
  known is not shown, rather than made up. `HudView` takes the facts from a state and draws them with the models of the disc's scene.
- **D46** `vfs::Tree` is what files are read through: a disc, or `overrides::Overlay` on one. Overrides are read and hashed once, at the start, never through links; a bad set
  is refused whole, and a file that changed afterwards is an error. Programs that check a disc never see overrides.
  Those that play it open it with `overrides::open`. The fingerprint of what is in effect is part of a saved state's origin, so a state is refused under other overrides.
- **D47** Shooting is a step of its own after the one that moves the player (`sim::step` with an `Arsenal`). Weapons' numbers and whole bodies are the disc's and no part of the state; points left, the cone, waits,
  the seed of the scatter and the shots of the last step are. Shots are rays that begin beside the player on the reticle's line, so that nothing depends on poses, which the simulation does not have.
- **D48** Actions by hand are a step of their own (`sim::act`), before the story's, which only asks what is `handled`. What is offered is worked out from the state each time (`sim::offered`), so that a HUD can tell it too. Where things are comes from the
  level's nodes (`Story::places`), by the hashes in the tasks.
- **D49** A failed mission is in the state as why (`Failure`) and how long until it is over (`lost`), set at the cause, so the time between a cause and what is told of it needs no other field. `sim::failed` and `sim::lost` tell the rest.
  Of two causes the one that ends it sooner counts. `socom_play` ends with 11. The menus and `socom_play` run a mission by the same function (`apps::runMission`), which the menus give their window: there is one device, and what each draws with is made and gone in turn. A mission that cannot be loaded is told and the menus go on.
- **D50** Enemies are a step of their own (`sim::think`) after the player's weapon and actions: the shots in the state are then the player's, which they hear, and theirs are added. What one makes of things is in `Person::mind`;
  what they shoot with is the arsenal's, by type. Whether a shot hits is a chance and not a ray, since poses and the player's shape in a stance are not in the simulation; walls count, as without a free line none is fired.
- **D51** The launcher (which has the page of keys too, through `socom_bindings`, without the engine's graphics) is a program of its own that runs `socom_menu`. It draws with SDL's 2D renderer and its built-in letters and asks
  for files with SDL's dialogs, so it needs nothing that the engine does not, is the same on Linux, Windows and macOS, and starts and can tell what is wrong where
  the engine's graphics do not. Beginning a new campaign is chosen each time and never kept.
- **D52** OpenGL can be left out (`SOCOM_OPENGL`, off on macOS), and without EGL it draws only in a window. On Windows names of files are UTF-8, by the programs' manifest.
- **D53** There are two schemes of controls for missions, modern and legacy, and one for the menus, in one table of actions and what they are bound to (`platform::Layout`). It is what the input is read
  from, what the page of F2 shows and changes (`platform::ControlsPage`), and what `controls.conf` in the data directory keeps. One key or button is for one thing at a time, so a new binding is taken from what is used
  together with it. F2, Escape, the right stick's press, the sticks and the mouse's motion stay, and the page's own keys are fixed, so that nobody is locked out. What is held is known by events (`platform::Controls`):
  what went down and up since the last step is held in the next one, and what was pressed on a page has to go up before it counts for the player. Speeds are applied before the input, which is what repeats. The simulation knows no scheme: `sim::Input` has the PSP's stick and buttons, a mark that the stick goes both ways, and how far to look in the
  step, in whole hundredths of a degree, so that it repeats exactly. A state needs no new field: with two sticks the pitch is the player's, as when looking around on a PSP. A state saved so
  and loaded with the legacy scheme is looking around, until its button is pressed. Looking opens the cone of fire as much as turning as fast with a PSP's stick would; that is ours.
- **D53** Effects of shots are the disc's scripts, run by the program that draws (`apps::Effects`) from the shots and blasts in the state, with a randomness of its own: they change nothing in the simulation and are not saved. A shot says who fired it, as the state has no other way to tell.
- **D54** Triangles that do not change are a `Geometry` that stays on the card; a scene's own are sent for each picture. `apps::Scenery` keeps the level so, draws only the batches whose box can be seen, joins
  neighbours that are drawn alike, and sends what has turned as it is now. What is opaque is drawn without blending or dropping pixels, as that is the same and faster. None of it changes a pixel. With Vulkan two pictures can
  be under way; a window waits for the one before the last, after showing, so that what is read for the next is fresh. `--bench` and `--phases` of `socom_play` measure (`render::Phases`); without them no clock is read.
- **D55** A mission's people, what they carry and what is thrown are posed and lit by the card: their vertices stay there unposed (`assets::unposed`), and each picture sends the matrices and the light's terms as rows (`render::Row`,
  `BodyVertex`). Both backends do it, OpenGL through a texture of a buffer. It is the PSP's formula with its dropped fractions (`convert::lightTerms`), but a card rounds floats otherwise than the CPU:
  a test allows 1 of 255, and of 92 pictures of all missions, 56 had a pixel that was off, at most 349 of 1175040, nearly all by 1; at most six values of a picture, at edges, were off by more than 8, and the worst by 33. The viewer's models and those of the HUD are still done on the CPU.
- **D56** Sound is not simulation: `audio::Player` runs the disc's sound programs, has its own chance, and nothing reads it back. It mixes at 44,100 Hz in floats with
  the SPU's envelopes, from the loop of the program, which keeps the device about 67 ms ahead, so there is no thread of ours. No device is no error: the program is quiet.
- **D58** What a mission's scripts ask to be heard is handed out beside the state (`sim::Sounded`, an output of `sim::step`), so there is nothing of it in a save and the state is the same with or without
  who listens. Shots, steps and reloads are heard from the state (`apps::MissionSounds`).
- **D59** Films are PSMF: `formats` takes picture and sound apart in memory, `film` decodes the picture (H.264, libavcodec, one thread, so that it comes out the same) and its time is the count of pictures
  at 30000/1001 a second. Their sound is a stream as others.
- **D57** Music and speech are ATRAC3plus and decoded by libavcodec, behind `audio::StreamDecoder`. `SOCOM_LIBAVCODEC=OFF` builds without: a stream is
  then an error that names the option, and everything else is heard. The AppImage brings one built of Debian's sources with the decoders of these and of films alone (both of FFmpeg itself, so LGPL), as Debian's own needs dozens of libraries. `tools/codec.sh` builds the same for Windows and macOS, whose own are GPL builds: our license allows those, but not their size.
