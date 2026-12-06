# Overrides: files that are taken in place of the disc's

Status: **approved by the user on 2026-11-29 with all recommendations (O-1 to O-6)**. Built: steps 1 to 5 of section 9 and of 6 the tables of texts (LOCZ), starting values (VALV) and the list of missions (MINl), as `src/overrides` and `disc_overrides`, which lists a folder. `socom_play` and `socom_menu` take whole files and single entries of ZDBs (section 2, `src/overrides/archive.*`), with `_archive.txt` to remove some, and so does the viewer, `socom_assets_view` (one-off: MOROCCO_MARKET's level file in a set in place of CHILE_NEIGHBORHOOD's, the viewer on CHILE_NEIGHBORHOOD's path drew the market). Entries are read at the start as section 5 says (`src/overrides/parsed.*`); other files, such as sounds and films, only when they are used. A replaced entry of 3.5 MB of a level, the same bytes as the disc's, gave the same picture as the disc (one-off); one removed was listed and the level still started. The campaign that the menus keep does not know about overrides. F1 shows the sets, not single files. On Windows the folder is `%LOCALAPPDATA%\socom-me\data\overrides` and on macOS `~/Library/Application Support/socom-me/overrides`; neither has been tried by hand, and the tests pass on both (O23). Entries of ZARs are replaced and added as section 2 says (`ComposedZar` in `src/overrides/archive.*`): by name, `NAME#2` for the second of a name, never removed; each entry keeps its place, and those after one that grows past its room move on by whole 2048 bytes, so every entry keeps the alignment it had; new ones follow by name, each at a multiple of 2048, their names after the strings, and the data moves on by whole 800s if the table needs the room; room that data does not fill is AF. `disc_overrides IMAGE --parse-disc` makes all 9 ZARs of FTB2 again with nothing replaced and finds them the same, byte for byte. In the game, one-off: VAGSTORE.ZAR with 645_001.AT3 renamed and a set adding a 645_001.AT3 with 645_002's data, in an ISO copy (the archive moved to its end), streamed that data in the menus; renamed without it, nothing. In the engine, confirmed by `tools/check_sound_overrides.py`: `disc_sounds IMAGE --stream NAME` plays a stream as the engine does, with the player's overrides, without a device. 645_001.AT3 replaced by 645_002's bytes sounds as 645_002 does, sample for sample, and on a copy with 645_001.AT3 renamed it is silent until a set adds it. Other entries inside entries are refused by name. The mission language ([mission-dsl.md](mission-dsl.md)) builds on it. "ISO" below is how "the *so" in the
request was read: the disc image, ISO or CSO.

In one sentence: a file at the right path in a folder on your machine is taken instead of the disc's, and a *directory* with the name of an archive
replaces single entries of that archive.

Evidence: **counts** marked (C) are from the existing `disc_containers` run on both discs on 2026-11-29 and counted with `sort` and `awk`; no script is kept,
so they are one-off and at most `likely`. What the engine's readers need is read from `src/`. The rest is in the specs that are linked.

## 1. The folder

    $XDG_DATA_HOME/socom-me/overrides/      (by default ~/.local/share/socom-me/overrides/)
      UCUS-98645/                           the disc's ID, as UMD_DATA.BIN has it
        my-first-try/                       a set: any name you like
          PSP_GAME/USRDIR/RUN/MOUNTAIN_SP/SP.ZDB/mission.rdr.ZRDR     one entry of an archive
          PSP_GAME/USRDIR/RUN/STATES.ZDB                              a whole file
        _hd-textures/                       begins with _: switched off

- **Where**: the data directory. Not the cache, which anybody may delete (D4), not beside the disc image, not in the repository. `--overrides DIR` names another.
- **Path**: the same as on the disc, from its root. ASCII case does not matter, as in `vfs` (D10). Two names in one set that differ only in case are an error.
- **Sets**: one level of named folders, so that two mods, or yours and a compiled mission, do not overwrite each other. Order is by name, byte by byte; the later wins.
  No settings file. With just one set it is the simple folder that was asked for.
- Other names that begin with `_` or a dot are no overrides: notes, and what the compiler keeps for itself.
- A file on the disc can be replaced, and a new one added. Removing a whole file of the disc is not offered: nothing needs it yet.
- The same folder serves ISO and CSO, as the path is that of the logical file (D3).

Added files are seen by searches of the whole disc. D24 looks for a texture "then the disc in path order", and the universe, texts and animations are "the first on the
disc", so a new archive early in path order can change things elsewhere. That is allowed, and the list in section 7 marks it.

## 2. Directories in place of archives

If the disc has a **file** `SP.ZDB` and a set has a **directory** `SP.ZDB`, each file in it is an entry. Entries that are not there stay the disc's.

| Order of sets | Result |
|---|---|
| a file `SP.ZDB`, later a directory `SP.ZDB` | the directory's entries on top of that file |
| a directory, later a file | the file alone; the directory is listed as *shadowed* |
| two directories | both, entry by entry, the later wins |

### ZDB

An entry is named `NAME.TYPE`: the last five characters are a dot and the four of the type.

| Question | What the discs have | So |
|---|---|---|
| Duplicate names | In 234 cases one file uses one name for two types or more (C). Name **and** type together never repeat in a file, not even ignoring case: 1,816 entries on FTB2, 1,940 on FTB1 (C) | Type is part of the file name. An archive that repeats both is refused for overriding, by name |
| Types | 32 with data, and DEP_; some end in `_`, one begins with a dot (C) | Always four characters, so the split is never in doubt. `name..SIZ` is right |
| Characters | One entry's name has `/` on each disc (C); 40 DEP_ names have `\` (C) | Any byte outside letters, digits, `_`, `-` and `.` is written `%2F`. Also a first dot or a first `_`. No other spelling is taken |
| Length | 64 bytes, zero padded ([zdb.md](../re/zdb.md), confirmed); longest 27 (C). The engine refuses a name of 64 without a zero | 1 to 63 bytes after decoding. At most 189 as a file name |
| DEP_ | No data; meaning of the name `likely`, of its size (2 or FFFFFFFF) unknown ([zdb.md](../re/zdb.md)). The engine reads only the name and does nothing with it | An empty file `NAME.DEP_`. One with bytes is an error. Size word: the disc's entry's, or FFFFFFFF if it is new (guess) |
| Word 44 | One value per type on FTB2, meaning a guess | The disc's entry's; for a new one, that of the first entry of the type on the disc, else 0 |
| CRC | CRC-32 of the data, checked on every load (confirmed, D11) | Worked out when the folder is read. You never write one. It also catches a file that changed afterwards |
| Order | Readers take the **first** entry of a type (`assets/interface`, most of `assets/library`), or all in order. On FTB2 a type repeats in a file only for ZRDR, in 2 files (C). In the viewer an entry also has a number | A replaced entry keeps its place. New ones follow at the end, by name. So adding never changes what "the first" is |
| Names that matter | The CRC-32 of an ISLE entry's name is the hash of one of its parts (confirmed) | A replaced entry keeps the disc's spelling. A new ISLE must be named to fit; that is the author's to see to |
| Removing | | A text file `_archive.txt` in the directory with lines `remove NAME.TYPE`. Nothing is removed by an empty file, which can be meant |

As built, where the table leaves a choice: names in `_archive.txt` are spelled as file names are; a set that has an entry and removes it, or removes what the archive does not have, is refused;
new entries are in the order of their names without case; the data is aligned to 64 where all of the archive's is, else to 16 ([zdb.md](../re/zdb.md)); the header's other words stay the archive's.

### ZAR

| Question | What the discs have | So |
|---|---|---|
| Duplicate names | 14 names repeat on FTB2, in two archives, one of them 86 times, **all with different data**; 2 on FTB1 (C) | `NAME`, then `NAME#2`, `NAME#3` by order. `#` in a name is written `%23` |
| Characters, length | Letters, digits, `_` and dots; 17 characters at most on FTB2, 27 on FTB1 (C) | As for ZDB. No type |
| CRC | None (D11) | Content is checked by its size and time while the program runs (section 5) |
| Children | Only the root has any; deeper nesting is a guess and refused (D12) | No directories below. One is an error |
| Order | The game finds a stream by its name, not its place (confirmed, [zar.md](../re/zar.md)); which of a name that is there twice it takes is not known | Replacing and adding. Removing is refused: what asks for a sound that is gone was not looked at |

All ZARs are sounds and the engine has no sound yet, so ZAR comes last (step 6).

### Entries inside entries

An entry is replaced whole. What is inside one (parts of an ASST, a texture, a mission inside MINl) has no file name in the first version, with one exception planned:
**tables**. The texts (LOCZ, [ui-text.md](../re/ui-text.md)), the list of missions (MINl, [ui-missions.md](../re/ui-missions.md)) and the starting variables (VALV) are one entry
each for many owners, so two missions that each add a text would otherwise overwrite each other. A directory `NAME.LOCZ/` then holds one file per key:

    STATES.ZDB/NAME.LOCZ/9A3B11C0.txt       the text whose key has this CRC-32
    LIBMISSI.ZDB/NAME.MINl/5C01D2E4.MSNd    one mission's record

Single textures (by hash) would fit the same way and are not planned here.

As built: a key's file is named by its hash in eight hexadecimal digits and `.txt`. For LOCZ it holds the text (at most 64 KiB, no zero byte); a replaced text keeps its
place among the texts, new ones follow, and the table is written anew by hash at the next 16 bytes after them, with the five words of the head that say where
(`src/overrides/tables.*`). For VALV it holds `VALUE` or `VALUE tag T`, as the mission language writes them; every record of that variable takes it, as one is listed
twice in 12 cases, and a new one follows. With no keys both are written back the same: the one LOCZ and all 32 VALV of FTB2 (`disc_overrides IMAGE --parse-disc`).
The keys go into the entry as the base has it, or as a set has it in place of that, and two sets add to one table key by key.
For MINl a key's file is `HASH.MSNd`, a whole MSNd entry that takes the place of the mission of the record of that name (the hash at its 00), with its places moved to where it
goes ([ui-missions.md](../re/ui-missions.md): the list's missions are whole MSNd entries after their intel). A name the list has not, or one without a mission, is refused, and so is
a mission whose card does not have that name, as the engine's reader wants it. The list and its 27 missions are written back the same (`src/dsl/minl.*`).

## 3. Where it hooks in

**Recommended: the overlay gives out whole archives.** It is a file tree like the disc's. Asked for `SP.ZDB` that has a directory over it, it gives a file that *is* a valid
ZDB: header and table made anew, data taken by range from the disc or from the folder. Every reader above sees just a ZDB, so nothing can forget to ask.

    disc -> vfs tree -> overrides (overlay) -> formats (Zdb, Zar) -> assets -> menus, missions, viewer

| Part | Change | Capability |
|---|---|---|
| `vfs` | An interface of three calls that `IsoTree` already has: `entries`, `find`, `read` | disc-files |
| `formats/source.h` | `FileSource` takes that interface | disc-files |
| `src/overrides` (new) | Reads the folder, makes the overlay. May depend on `vfs` and `formats` | overrides |
| `assets/library`, `assets/interface` | Take the interface instead of `IsoTree` | shared, menus |
| `socom_play`, `socom_menu`, the viewer | Open the disc through one function. `socom_menu` runs missions itself and **must pass its override options on** (`MissionOptions::files`). Built | shared, menus |
| `apps/hud_view` | Takes the tree that its caller's library has. Built | hud |
| `tools/view.sh` | Lets the sandbox read the folder | tooling |
| Checkers (`disc_*`, `tools/re`, the harness, `tools/screenshots.py`) | **None: they never see overrides**, as their evidence is about the disc | |

Alternative, rejected: ask for overrides in `Zdb::load`. Less code, but ZDBs are opened in about ten places and each would need the overlay; and it makes no file that could be written out for PPSSPP.

Never overridden, always from the image: `UMD_DATA.BIN` (the disc ID, hence the folder itself). Executables are not read by the engine, so a file over one is listed as *unused*.

## 4. Cache, saved states, determinism

- **Cache: no change.** A key holds the SHA-256 of the record itself (D20), so an overridden texture has its own entry and the disc's stays. Rule to keep: no converter may
  ever key by path.
- **Fingerprint**: SHA-256 over the sorted list of all active overrides, each as (path in lower case, entry name, type, occurrence) and the SHA-256 of its content, or "removed".
  No overrides: 32 zero bytes. The names of sets and their dates do not count, only what is in effect.
- **Saved states**: `Origin` gets the fingerprint beside disc ID and level, and the state a list of the overrides by name for the message. Another fingerprint is refused:
  "saved with my-first-try; now without". This is needed, not caution: a state holds **numbers** of scripts and blocks, and `fits` looks at their shape only, so a changed
  script of the same shape would half-match today. `kSaveVersion` goes up.
- In the first version *every* override counts, textures too. Narrowing needs proof, type by type, that nothing of it reaches the simulation, and a list that is wrong once corrupts states quietly.
- **Determinism**: everything is read and hashed before the first step, sorted by path. Nothing looks at the folder's order or dates to decide anything.
  Any future replay or network game compares fingerprints first.

## 5. Hostile input

Files in the folder are as untrusted as the disc (rule 5), and a set may come from a stranger.

| Danger | Answer |
|---|---|
| Path traversal | Names are only ever found by walking down the folder, never by joining a string from a file or the disc. Decoded names with `/`, `\`, control characters, `.` or `..` are only compared with archive entries |
| Links | Opened without following, each step of the way. A symbolic link, device or pipe anywhere in a set is an error |
| Size and number | Per set at most 20,000 files, 16 levels, 64 MiB an entry (the disc's largest is 5 MiB (C)), 256 MiB a file (it is hashed whole), 4 GiB in all. A composed archive must fit its 32-bit offsets |
| Change while running | A ZDB entry: its CRC then fails. Other files: size and time are compared at each read. Both are errors that name the file and say "restart" |
| Malformed content | When the folder is read, each replaced entry whose type the engine has a parser for is parsed once. This matters: several readers skip an unreadable entry silently (ACTN, UNIV, BONE in `assets/library`), which is right for a disc and wrong for an override. As built: every reader of the type, of 20 types (for ASST and ISLE only the wrapper of parts); all entries of a whole ZDB, CRCs too. An entry that fails where the one it replaces failed too is taken: `disc_overrides IMAGE --parse-disc` finds two such on FTB2, AIMm entries of 120 bytes in two UI archives, of a form that the regions' reader does not take and nothing reads (one-off). Others are listed as unchecked |

**On an error: the whole set is refused, loudly, and the others stay.** Never file by file, as half a mission is worse than none, and never a silent fall back to the disc's
entry. The program says which file and why at the start, in the overlay (F1) and, with `--strict-overrides`, ends. What shows only later, when a mission is loaded, ends the loading and names the file.

## 6. Keeping the repository clean

Overrides are often made from disc data. So: the folder is outside the repository by default; tools of ours that write disc data refuse a target inside any git work tree
unless it is below `.harness/`; `tools/check.py` already refuses other file types and binaries. Tests build their containers themselves.

## 7. Seeing and switching

At the start of every program, in the F1 overlay, and with a listing tool:

    overrides for UCUS-98645 (fingerprint 3fa0 91c2), 2 sets
      10-my-mission   PSP_GAME/USRDIR/RUN/MOUNTAIN_SP/SP.ZDB  NAME.ZANM    replaced
      10-my-mission   PSP_GAME/USRDIR/RUN/MOUNTAIN_SP/SP.ZDB  NAME.BANK    replaced   unchecked: no parser
      20-texts        PSP_GAME/USRDIR/RUN/STATES.ZDB                       replaced
      20-texts        PSP_GAME/USRDIR/RUN/EXTRA.ZDB                        added      seen by searches of the whole disc
      refused: 30-broken: .../SP.ZDB/NAME.MSNd: section 4 ends outside the entry
      off: _hd-textures

Off: rename a set to begin with `_`, or start with `--no-overrides`, which is also what the harness comparisons use. Changes need a restart (reloading while playing would change the simulation's ground).

The engine also needs the way there: a tool that copies an entry from your disc into a set, so that there is something to edit. It shares the listing tool.

## 8. Also in PPSSPP?

| | Cost | Gain |
|---|---|---|
| A. Engine only | None beyond the above | All that was asked |
| B. Write a changed copy of your ISO, same places | A tool of perhaps 400 lines: composed archives padded into the room the old ones have; refuses what does not fit. A copy of the whole image each time | Compiled missions can be tried in the real game, which is the only strong proof that a compiled file is right |
| C. The same, with files that grow | B, and moving files. The game opens ZDBs by disc sector, not by name ([zdb.md](../re/zdb.md), confirmed at boot); where it has the sector from is unknown, so this may mean changing more | Larger missions in PPSSPP |
| D. Through PPSSPP itself | No cost if a feature of it fits, but that was not looked into, and the game's opening by sector speaks against replacing by path (guess) | |

**Recommended: A now, B when the language writes its first changed mission**, as a harness tool. The design costs nothing for it: the overlay's archives are complete files. Copies stay below `.harness/`.

**Built: B.** `disc_overrides IMAGE [OPTIONS] --compose DIR` writes each file of the disc that the overrides change, whole as the overlay serves it, and one line for each: its place and size on the disc, its size now, and its path. A file the disc does not have, a removed file, or a refused set fails it. `tools/harness/overrides_iso.py IMAGE OUT [OPTIONS]` writes a copy of the ISO with those files at the disc's places, each filled up with zeros to the size the disc has for it. A larger file goes after the end of the image (C, below). ISO only. OUT must be outside a git work tree or below `.harness/`.

R4, confirmed: `tools/harness/watch_overrides_iso.py IMAGE` decompiles the first mission's insertion script and compiles it twice: as it is, and with the player's start moved 20 to the side. It makes an ISO copy of each, then starts the game on the disc and on both copies, from ui-campaign.ppst through the menus to the mission. The unchanged copy begins the player where the disc does, (-279.2, -23.92, 0.5); the moved one begins them at -259.2. The unchanged compiled ZDB is the disc's size (239,552 bytes) but laid out differently in 229,057 bytes, and the game played it. Open question 1 (padding) is still open: both ZDBs were exactly the disc's size, so no zeros were added.

A note for runs: lobby-at4.ppst already holds the disc's insertion ZDB in memory, so a copy changes nothing from that state. A lobby walked to from the campaign map does not hold it, so the run starts there (one-off).

**C, built.** A composed file larger than the disc's goes after the end of the image, padded to a sector. Its directory record's sector and size, and the volume's size in sectors, are changed to say so; the disc's bytes stay where they were. R4, confirmed: `watch_overrides_iso.py` now also compiles the moved start with a new script added that nothing starts. That makes Z1A_INS.ZDB 240,000 bytes against the disc's 239,552, so the copy has it at the end. The game began the player at -259.2, a value only that file has. Answer to open question 3 (where sectors come from): no table on the disc holds Z1A_INS's sector and size besides its directory record. The game and PPSSPP have the sectors from the directory at boot, and a state saved after boot keeps them: from ui-campaign.ppst, a moved file is still read at its old place. So the tool boots with no saved game, as watch_gameplay_state.py make does, for all four runs (disc, same, moved, grown).

**Grown missions in the game** (cold boots of copies, one-off). The first mission's MSNd grown as `tools/check_mission_play.py` grows it (a task, an objective that needs it, a group, and an area of that group alone) moved SP.ZDB to the copy's end and played: 63, 60, 60, 64, 60, 64 and 61 characters after the start, where the disc had 60, 60, 60, 60, 58 and 59, so the new area likely brings people in, at random as areas pick. The player's start moved into a new script that nothing calls, or that the script which had it calls by its symbol, did not place the player in the game (nor in the engine): a call reaches only a script in the caller's table of links ([story.md](../re/story.md)), which the language does not yet add to. With the language giving the caller its link (mission-dsl's c55a4fc), the start was still not moved: the player began at -354.1, -21.2, -134.4, as with no link; the entry's lists and code had moved by an odd number of bytes. With them kept at the disc's alignment (5f07270), the copy with the call stops PPSSPP in three boots of three, while the mission loads after it is chosen, and the same build with the new script uncalled plays, the player 20 to the side: the call is likely reached now, and what it starts does not run as written. With the caller's one link put back in the disc's place and turned to the new script by hand, the copy stopped too, the grown table and padding left where they were; gameplay-re's copies whose lists are packed as the disc's, without such room, played the new script (gameplay-re, one-off), so room between a script's lists that the game does not count seemed the cause. With the lists packed (f5b10cd) the copy still stopped the game, also with PPSSPP drawing nothing and with the caller's links both turned to the new script, so that it no longer starts the disc's: what else stops it was not known then. Then one link alone (the count at 1) stopped it as well; gameplay-re's own entry of that design, booted the same way, began the player 40 to the side, so the copy and the boot are not the cause. Beside it and the disc's, f5b10cd's entry differs in a script that the source does not change: its lists end 4 bytes sooner, the last list 8 bytes where the disc has 12, so that its code begins on 16 bytes of the entry; the entry that runs keeps the disc's bytes and its code off 16. Likely the cause (one-off, a comparison, no run of a fix yet). With the lists kept byte for byte (e899ef8) the copy played, but the player began at -354.1, -21.2, -134.4: not placed. The same entry with the caller's links made one, its first turned to the new script, the second's bytes left where they were, began the player at -259.2, 20 to the side (one boot each, likely): the game ran the new script. So a table of links grown past the disc's count is not read for the new link; whether only the count or only the first link matters, these runs do not tell.

## 9. Steps, after approval

Each ends with tests on made-up data and the gate.

1. `vfs` interface, `FileSource` and `assets` on it; no change in behaviour. *disc-files, then shared files and menus: coordinate with the sessions that hold menus and combat.*
2. Folder reader: sets, names, limits, links, errors. No disc needed. *overrides*
3. Whole files: overlay, listing, `--overrides`, `--no-overrides`. *overrides; shared apps*
4. Fingerprint in saved states. *shared `sim/save.*`: one field and a version, with the engine session*
5. ZDB directories, and parsing at the start. *overrides; needs 1 to 3*
6. Tables as directories: LOCZ, MINl, VALV. *overrides; before texts in the language.* ZAR after the sound session has found how sounds are named. Built: the tables, and ZAR entries replaced and added (not removed).
7. Optional: ISO copy for PPSSPP. *tooling* Built: B, and R4 on the first mission (section 8). *overrides-iso*

Open questions that need code or the game, so not answered here: (1) whether the game accepts a ZDB that ends in padding; (2) whether sounds are named by number (no: by name, [zar.md](../re/zar.md)); (3) where sectors come from;
(4) what DEP_ size and word 44 are.

## 10. Decisions for you

| | Question | Recommendation |
|---|---|---|
| O-1 | "the *so" = the disc image (ISO)? | Yes |
| O-2 | On a bad file: refuse the set, skip the file, or fall back? | Refuse the set, loudly |
| O-3 | Named sets, or one flat folder? | Sets: the compiler needs one of its own, and one set is the flat folder |
| O-4 | Do all overrides count for saved states? | Yes at first |
| O-5 | PPSSPP? | Engine only now, ISO copy (B) later |
| O-6 | `NAME.TYPE` as file names, with `%` for odd characters? | Yes |

Risks: step 1 touches files that three sessions use; replacing textures invalidates saved states (O-4); sets made from disc data can be shared by their authors, which only the list in section 7 and a sentence in the README can discourage.
