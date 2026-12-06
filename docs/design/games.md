# Several games

Status: design; steps 1 to 5 of section 8 are built (`src/game`, `assets::Game`, `formats::MeshReader`, `formats::LevelReader`, `formats::CommandWords`). The engine plays Fireteam Bravo 2 (FTB2), and Fireteam Bravo 1 (FTB1) as far as O39 and O44 allow;
the launcher refuses other discs by their ID (`launcher/form.cpp`). This says how Fireteam Bravo 1 (FTB1) and, later, the PS2 games come in without
`if (game == ...)` in every module, and how today's FTB2 code becomes the first version of each piece.

The idea in one line: **the disc's ID picks a profile; the profile hands each module the readers and rules that
module asks for; every reader turns its layout into the same plain types.** Nothing below `apps` knows which game it runs.

## 1. A profile for each game

`game::Profile` is an abstract class, with one subclass for each game: `Ftb2`, then `Ftb1`, later others.
A profile is made once, when a disc is opened, and does not change after that.

    // src/game/profile.h
    class Profile {
    public:
        virtual ~Profile() = default;
        [[nodiscard]] virtual Title title() const = 0;
        [[nodiscard]] virtual std::string_view name() const = 0;          // "Fireteam Bravo 2", for messages
        [[nodiscard]] virtual const assets::Game &assets() const = 0;     // its file layout and readers (section 2)
    };

    // The profile of a disc, by its ID; an unknown ID is an error that names it.
    [[nodiscard]] std::expected<std::unique_ptr<const Profile>, Error> profileFor(std::string_view discId);

What a profile owns:

| Part | What it is | FTB2 today |
|---|---|---|
| IDs | The disc IDs it accepts. Another region's disc joins a profile only after the checkers of `tools/re/` hold on it | `UCUS-98645` in `launcher/form.cpp` |
| Readers | One reader for each format, of the layout this game has (section 2) | the `formats::parse*` functions |
| File layout | Which files hold what: a mission's file, the common and global ones, the mission list | `Library::missionFiles` (`SP.ZDB`, `VCOMMON_`, `GLOBAL.ZDB`) |
| Rules | Numbers and behaviour that differ between games (section 4) | `sim/rules.h`, the grading of `sim/tally.*` |
| Front end | What comes before and after a mission: menus, briefing, results | `ui` movies (FSHl), `apps/campaign.*`, `apps/results.*` |
| Script words | The commands of its scripts by number, for the runner and the mission language | `formats/script.*`, `dsl` |

`profileFor` is a plain function over a fixed table. It does not register anything at start-up and keeps no
static instance: the program that opens the disc owns the profile, as it owns the `Library`.

The front end is not in the profile. `game` sits below `apps`, so a profile cannot name `apps::Frontend`.
`apps` holds the interface and picks the implementation itself, with `apps::frontendFor(const game::Profile &)`,
a switch over `title()`. Since step 6 the profile also hands over the game's
`sim::Rules` (`rules()`) and `sim::Grading` (`grading()`); Fireteam Bravo's rules are measured (docs/re/gameplay-player.md); its grading is an error that says it is not known yet.

## 2. Readers with a version

There is one interface for each format, and one implementation for each layout of it. The interface is about
what the format means. The implementation is about where the bytes are.

    // src/formats/mesh.h: what every layout gives
    class MeshReader {
    public:
        virtual ~MeshReader() = default;
        [[nodiscard]] virtual std::expected<Mesh, Error> read(std::span<const std::byte> object) const = 0;
        [[nodiscard]] virtual std::string_view layout() const = 0;  // "mesh-140", for errors and cache keys
    };

    // src/formats/mesh_140.cpp: docs/re/meshes.md, state blocks of 0x140 (FTB2)
    class Mesh140 final : public MeshReader { ... };
    // src/formats/mesh_180.cpp: state blocks of 0x180 (FTB1)
    class Mesh180 final : public MeshReader { ... };

    // src/formats/readers.h: what a profile hands over
    struct Readers {
        std::shared_ptr<const MeshReader> mesh;
        std::shared_ptr<const LevelReader> level;
        std::shared_ptr<const CommandWords> commands;
        std::shared_ptr<const MissionReader> mission;  // says which entry of a mission's file it takes
        std::shared_ptr<const CharactersReader> characters;
        std::shared_ptr<const NamedReader> named;  // and which of the named people are the team
        std::shared_ptr<const WeaponsReader> weapons;
        std::shared_ptr<const SoundListReader> sounds;  // ZSND: settings in a table (FTB2) or in each sound (FTB1)
    };

Rules for readers:

- **Named by layout, not by game.** A class is named for what differs in its bytes (`Mesh140`, `Mesh180`). Games
  that share a layout share the class: the ZDB and ZAR readers already take both discs (D12), and they stay
  plain functions with no interface until some game differs. The spec in `docs/re/` has a table saying which
  games have which layout, with evidence.
- **The profile chooses, the bytes do not.** A reader is never picked by looking for a marker in the data, as D13
  already says for meshes. A reader that meets bytes that are not its layout returns an error that names the
  layout ("not the mesh-180 layout"), as `parseMesh` does today.
- **An interface only where games differ.** A format that is the same on every disc we know is a plain function
  until a second layout shows up. FTB1's survey says which ones differ now (section 5).
- **The pieces inside are shared.** Two layouts that differ in one block share the rest: helpers that read the
  common part (the box at 0C, the list at 80 of meshes) are plain functions in the format's own `.cpp`, used by both
  classes. Inheritance between layouts (`Mesh180 : Mesh140`) is not used: a change to one must not change the other.
- **Readers have no state.** `read` is `const` and keeps nothing, so one instance is enough and two threads may use
  it. `Readers` shares them (`shared_ptr` to const), so a library that is handed them does not depend on how long
  the profile lives.
- **Hostile input as always.** Each layout has its own tests with synthetic fixtures, truncated and corrupt ones
  included (rule 5), and its own checker, or checker mode, in `tools/re/` (`check_meshes.py ftb1`).

## 3. One set of types out of every reader

`formats::Mesh`, `Level`, `Mission`, `Characters`, `Program` and the others are already plain structs with no
pointers into the disc. They become the shared model: every layout reader fills the same struct, and `convert`,
`assets`, `sim`, `render`, `audio` and `ui` see only these. They never see a layout or a game.

- A game with something that another lacks gets an `std::optional` field or a new struct. It never gets a field
  that says which game the data is from. If FTB1's missions have no bonus objectives, the field is left empty.
  If the PS2 games have something new, it gets a struct of its own.
- What one game does not have at all is an error from its reader that names what is missing. It is not an empty
  struct that pretends.
- Today's types were made from FTB2 and may hold FTB2 details (offsets, `firstGroup`). Those that are not about
  meaning move into the FTB2 reader when a second layout needs the type, one type at a time.

## 4. Rules behind the profile

Where games behave differently, the code that asks for the behaviour defines the interface, and the profile
supplies an implementation. Lower modules never include `game/`.

| Kind of difference | How | Example |
|---|---|---|
| Numbers | A plain struct of values, made by the profile | `sim/rules.h` becomes `sim::Rules` with FTB2's numbers as one value; FTB1 has another |
| Behaviour inside the simulation | An interface defined in `sim`, implemented in `game` | the grade of a mission (`sim::Grading`), how objectives become done |
| Behaviour around missions | An interface defined in `apps`, one implementation per game, chosen by `apps::frontendFor` from the profile's title | `apps::Frontend`: FTB2's is the FSHl movies through `ui::Session`; FTB1's menus are scenes of meshes run by scripts, so its own class |
| Script commands | A table from numbers to shared commands, and operand layouts, by version, in `script` and `dsl` | below |

**Script commands, the clearest example.** FTB1's commands have 160 of their 161 names in FTB2's table, but numbered
otherwise ([missions-ftb1.md](../re/missions-ftb1.md), `b8efaf0` on `claude/gameplay-re-8abf03`, confirmed in memory):
0 to 53 are the same, FTB1's 54 to 69 are FTB2's 5C to 71, its 6A to A0 are FTB2's 73 to A9, and a few are only in
one game. And FTB1's WAIT_UNTIL has one word before its conditions where FTB2's has two (how often it looks, then 0).
So:

- The runner, the `Machine` and the story speak `formats::Op`, named as the game names them (VALVE,
  WAIT_UNTIL ...). Its values are FTB2's numbers, which serve as the numbers all games share; a parsed
  `formats::Command` carries that shared number.
- A `formats::CommandWords` table per game, among its readers, maps the disc's numbers onto the shared ones, as
  ranges. FTB2's maps every number to itself; FTB1's is the mapping above. A number in none of its ranges is a
  command of that game alone (`kOwn` with it), never equal to a shared one, and is unknown to the runner, counted
  as now (D44). The table lives in `formats`, as the parser needs it.
- What differs in a command's operands (WAIT_UNTIL's words before its conditions) is in the same table, read by
  `parseProgram`. The parsed `formats::Program` is the same type for both: FTB1's WAIT_UNTIL
  simply has no interval, and the runner takes the default that RE finds for it.
- A command that only one game has stays in the enum. The other game's table just never maps to it.

The simulation gets its rules when it is made, as it gets its `Story` and `Arsenal` now. Rules are not state, as
`rules.h` is not now (D34). A save already carries the disc's ID (`sim::Origin`) and is refused for another disc,
so a state can never be loaded under the rules of another game.

`sim::Rules` starts with the player's movement and camera numbers: speeds, turns, stance changes, speeding up,
wading, pitch limits, and the crouched camera's height. FTB2's are made by `rules::all()` from `rules.h`'s constants.
The rest of `rules.h` (eye heights, AI, combat, weapons, grenades) moves into `Rules` group by group, when RE finds
that a game differs. `rules::fits` checks that a game's speeds cannot step through a body. The profile gives them
with `rules()`, an error for a game whose numbers are not measured yet, and its grading with `grading()`.

## 5. Where FTB1 comes in first

From UI's survey, [docs/re/ftb1.md](../re/ftb1.md) (commit `ce9d739`).
In order:

1. **Meshes: `Mesh180`.** All 1,290 meshes are refused as "not the known layout". The words up to 7F are FTB2's.
   After them come state blocks of 0x180 instead of 0x140, each with its draw at +128 and vertex format at +12C,
   and the vertices after all blocks (likely, from static reads). First a checker (`check_meshes.py ftb1`) that
   holds for every object, then a look in PPSSPP, then the reader. Without it nothing of FTB1 shows.
2. **Levels: a level reader for FTB1.** Every ISLE has FTB2's world part (confirmed), but word 154 is not 64 in
   any of the 61, so today's reader refuses them all ("region count"). Their meshes are all on nodes (8,213 on nodes;
   FTB2 also has 3,815 listed and 611 placed). This is probably a small `LevelReader` subclass sharing most of the
   FTB2 code through helpers. Whether word 154 means the same in FTB1 is for the RE to say first.
3. **Menus: their own front end.** FTB1 has no FSHl. Its menus are scenes, each with an ISLE, a ZANM and a UI__
   entry that places widgets at nodes (`8b35f60` on `claude/ui-re-733429`). So there is no shared menu reader:
   `Ftb1Frontend` draws those scenes with the level and mesh readers and runs their scripts with the runner. Until
   it does, FTB1's front end is a plain list of missions that says, by name, that its menus are not read yet (no
   imitation of them).
4. **Missions: no MSNd.** FTB1's objectives are a ZRDR tree, `objective_list.rdr`, whose objectives name the
   variables that say they are done. No tasks were found, so the scripts set those variables (missions-ftb1.md).
   FTB1's `MissionReader` fills the same `formats::Mission` objectives from it, with no tasks. Its variable names
   are hashed as written, not lower-cased as FTB2's are: that belongs to the reader, not to a shared helper.
   `Library::mission` reads the entry the profile's reader names (`MissionMsnd`: MSNd; `MissionObjectives`: the
   ZRDR `objective_list.rdr`), so it has no `if` for the game.
5. **Scripts: the command table** above, and WAIT_UNTIL's layout.
6. **The rest as found.** CHAR and WEAP differ (the checkers fail at word 194 and at offsets outside the entry).
   ACTN's layout differs (0 of 61). ANMS, BONE, AIMi/AIMm, collision and the containers hold as they are. Each
   format that differs gets its second reader when its RE is done. Until then, FTB1's profile returns an error
   that names that format. CHAR and MSNv have theirs (`Characters3c0`, `NamedMsnv1a0`): FTB1 keeps all its
   characters in one CHAR of GLOBAL.ZDB (`Layout::globalCast`), and a mission's MSNv names the types of its
   player and teammate, so the library puts those types first (`Cast::Named`), where FTB2's are first already.

`game::Ftb1` exists with what is known: `Mesh180`, its command table (from 54 on numbered otherwise, 4E its own,
WAIT_UNTIL of one word), and `LevelNodes`, which reads a world's tree of nodes alone (`parseLevelNodes`, sharing the
walk of nodes with `parseLevel`). Its missions are
`PNNN.ZDB` (a pattern, `P###.ZDB`, where `#` is any digit) beside `VCOMMON_PNNN.ZDB`, with `GLOBAL.ZDB` as FTB2's; the
five others beside each (`PNNN_HE` and so on) are other kinds of game, and it has no dynamic missions. Its release in
`kReleases` plays, so the launcher, `socom_play` and `mission_run` take it (`game::identify`); what only looks at
a disc (`disc_models`, the viewer) opens any known disc through `game::lookAt` (`game::known`). Its AIMm maps have no
routes, so `assets::Game::regions` says so (`formats::RegionsLayout`). Its ACTN records are 116 bytes, and the
parser tells them from FTB2's by an entry's size, so its missions have their doors and things to use (O44). On the disc: 373 entries with parts
read, 11,073 meshes, and the levels' 8,732 shown and 2,043 hidden node objects, as many as the survey's nodes with
a mesh; its ACTN entries are read, and none of their records hides a node at the start.

Claims follow the format, not the game: an FTB1 mesh reader is `models` work, FTB1 levels are `levels` work.
`ftb1` holds the survey and its checkers, and `games` holds the profiles and this design.

## 6. The PS2 games: room, not code

What likely stays: the ZDB/ZAR family of containers and many entry types (to be checked, as for FTB1). The shared
types, the simulation, the cache and `vfs::Tree` stay as they are.

What is new, none of it built:

- **A second harness.** PCSX2 in place of PPSSPP, behind the same kind of socket (`tools/harness/`), so that
  watchers can be written against either. Rule 3 applies to it as to PPSSPP.
- **Discs.** PS2 discs are DVDs. ISO9660 may need UDF or bigger images, and the IDs look like `SCUS-97xxx`. `disc`
  and `vfs` take that as new readers of their own, and the rest does not change.
- **Output.** The PS2's GS is not the PSP's GE: another resolution, other blending and dithering. Accurate (D2)
  becomes "as this game's machine draws", a setting the profile supplies to `render`. `render` still knows no game.
- **Rules.** Many more modes, online play, and so on. These come as more interfaces of section 4 when they are needed.

Nothing is written for PS2 now. The test for this design is only that adding a game means adding a profile,
readers and rule implementations, and changing no `if` in existing modules.

## 7. Fit with the rules of CLAUDE.md

- **One-way dependencies.** `game` sits just below `apps`. It may depend on `formats`, `assets`, `sim`, `script`
  and `ui`, for the interfaces it implements. Nothing but `apps` depends on `game`, but for the launcher, which asks only which game a disc is (`game::identify`, which needs nothing else), so that it stays without the engine's readers (D51). Interfaces live with the module
  that calls them: `formats::MeshReader` in `formats`, `sim::Grading` in `sim`. So `sim` never learns that games exist.
- **No globals.** `profileFor` returns a new object. Readers are members of the profile, and the table of IDs is a
  `constexpr` array. No registry fills itself at start-up.
- **Errors, not exceptions.** Every reader and `profileFor` returns `std::expected`. An unknown disc ID, a format
  this game's profile cannot read yet, and bytes that are not the layout are all errors that name what is missing.
- **Save states.** They already carry the disc ID, and a state from another disc is refused (`sim::Origin` in `sim/save.h`).
  Nothing to add. A profile does not change what a state of FTB2 contains.
- **Determinism.** Calls through an interface are as deterministic as direct ones. No profile keeps state that the
  simulation reads, apart from fixed rules.
- **Cache keys.** A converter's output depends on the layout that read its source. When a converter starts using a
  versioned reader, its `ConverterId` name includes the layout (`model/mesh-180`), and each name has its own
  version. Two games with byte-equal records and the same layout share entries, which is right, since the output
  is the same. Textures, the only converter that is cached today, read the same records on both discs (7,293 of
  7,296 FTB1 records parse), so their key does not change.
- **Engine invariants for rendering.** Accurate and Enhanced still give the same simulation state, whatever the game.

## 8. From today's code to this, in small steps

Each step is one commit that passes `tools/check.py`, changes nothing that FTB2 shows or does, and is checked by
the existing `disc_*` counts and tests before and after.

1. **`game` with FTB2 alone.** Add `src/game/` with `Profile`, `Ftb2` and `profileFor`, plus a test: FTB2's ID gives
   FTB2, and an unknown one is an error that names it. `launcher/form.cpp` asks `profileFor` instead of comparing a
   string. This adds the module to `docs/architecture.md`.
2. **File layout.** `Library::missionFiles`'s names (`SP.ZDB`, `VCOMMON_`, `GLOBAL.ZDB`) move into `assets::Layout`.
   The library is given that when it is made. `Ftb2` supplies today's values.
3. **The first interface: meshes.** Add `MeshReader` and `Mesh140`, which calls today's `parseMesh` unchanged.
   `Library` takes a `formats::Readers` in its `assets::Game`. `convert` needs none: it takes parsed meshes, and
   reads vertices by their draw lists, which every layout fills alike. The tests of `parseMesh` stay, and a test
   shows that `Mesh140` gives the same result. The checkers of the disc (`disc_meshes`, `vertex_decode`) keep
   calling `parseMesh`, as they check FTB2's layout itself.
4. **Levels.** `formats::LevelReader` and `LevelRegions`, FTB2's layout, which is today's `parseLevel`. The
   interface assumes no regions: FTB1's levels have none, nor cells or placements, and are their tree of nodes
   alone (docs/re/levels.md), so its reader leaves those fields of `Level` empty, and the library then draws the
   nodes' meshes, as it already does with FTB2's objects. `findWorld`, which collision uses, is the same on both
   and stays a function. Then each format that FTB1 shows to differ, one per commit, in the same way. Formats that
   are the same on both discs stay plain functions.
5. **Script commands.** `formats::CommandWords` with FTB2's table (every number as it is, WAIT_UNTIL of two
   words) among the profile's readers, and the library parses scripts with it. The runner and the story already
   speak `Op`, so they do not change. The mission language writes FTB2's bytes and keeps its own numbers: it is
   paused (O36), and FTB1 for it is left to when it resumes. `readProgram` takes a game's table; `parseProgram`
   is FTB2's, for what reads only FTB2 (its menus, which are per game, and overrides).
6. **Rules.** `sim/rules.h` becomes `sim::Rules`, a value given to the simulation, with FTB2's numbers: first the
   player's movement and camera numbers, the other groups of `rules.h` as RE finds a game differs (section 4).
   Grading goes behind `sim::Grading`. Saves do not change, as rules are not state.
7. **Front end.** `apps::frontendFor(profile)` gives the `apps::Frontend` of the profile's title; the profile
   has no front end of its own. FTB2's is today's menus, wrapped.
8. **Then FTB1:** `Ftb1` with `Mesh180` (after its checker holds), its level reader, and errors that name every
   format not read yet. The launcher then accepts FTB1's ID. The README gets an FTB1 row.

Steps 1 and 2 are small and need no RE. Step 3 is the pattern for the rest, so it is the one to review closely.
