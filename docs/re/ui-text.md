# Interface: texts and fonts

FTB2. Static: `tools/re/check_ui_text.py`, the one LOCZ entry and the 12 fonts of the five libraries. Live: `tools/harness/watch_ui_draw.py`
(layout, 24 of 24 claims) and `watch_ui_menus.py check` (contents, 38 of 38). `compare_ui.py`: the engine lays out every text of four menus as
PPSSPP does, from this file ([ui-drawing.md](ui-drawing.md)).

## The table of texts

`STATES.ZDB`, type LOCZ, 3,956 texts. UTF-8 (confirmed, static). Words 20, 28, 2C and 34 of the head: bytes of texts, offset of the table, end of the entry,
bytes of the table. Texts start at 90, zero ended. The table is rows of 8 bytes, ascending: hash, offset of the text. The hash is the
**CRC-32 of a key name** (confirmed: all 596 key names found on the disc; none in lower case). The rest of the head looks like
addresses of the build.

- A movie has a list of such hashes; all but 51 of 3,676 are in the table. At load the game replaces the hash by the text's address (one-off).
- A text field or a pushed value names one by its place in that list, **counted from 1** (confirmed, static).
- ZRDR and other entries hold key names, or texts themselves (help texts). There is one language on the disc.

`FONT` in `AUX_SVO.ZDB` belongs to the online browser by its place and was not looked at.

## What a text can hold

| In the text | Shown | Confidence |
|---|---|---|
| UTF-8 characters the font has | One glyph each | confirmed |
| Other characters, control characters, `$` | Nothing, no room | confirmed |
| `{name}` | A small picture: the clip for which a key of the main timeline has that name. It takes the width of the clip's box, whose left end stands at the pen; its own place is half the text's size under the field's, whatever its box is (all seen are in texts of 240, so 120 units would fit too). 14 names on the disc | confirmed for X, circle and triangle, on a first line; an unknown name shows nothing, confirmed |
| `#N` | Line end, in texts that wrap and in others; 497 in the table | confirmed (`compare_ui_session.py`) |
| `#n`, CR LF | No line end; CR and LF show nothing | confirmed |
| `#` and other letters, `^`, `~`, `\|`, `@` | Themselves, in the one field tried | R confirmed, others one-off |

**Color codes: none found.** But each text is drawn in three runs: its own color, then FF9696, then FFFF64 (red, green, blue). The
last two had no glyphs in any frame. What sends a glyph there is unknown; control characters 1 to 1F, `$`, `#`, `^`, `~`, `|`, `@` with letters did not.

## Text field, 36 bytes (18 x 16 bits)

| Word | Meaning | Confidence |
|---|---|---|
| 0 | String: the variable it shows, or FFFF | form confirmed, meaning likely |
| 2, 3 | What it starts with: 0 and a text's number; or a string and 0; or FFFF and 0 for nothing | confirmed |
| 4 | Font: its number in the library's list | confirmed |
| 5 | Size in units: 160, 200, 240, 280 | confirmed |
| 6, 7 | Color, as in surfaces | likely |
| 8 | Most characters (0: no limit) | guess |
| 12 | Leading, -60, -40 or 40. Not used for lines (below) | value confirmed |
| 13 to 16 | Box: left, top, right, bottom, signed | left, right confirmed by layout |
| 17 | Low bits: 0 left, 1 right, 2 middle. 1800: wraps. 4000, 8800: unknown | alignment and 1800 confirmed |

## Font

List entry in the library, 16 bytes: hash, offset of the head, offset of meshes, 0. The hash was not resolved (one per size, the same in each library).
Head, 40 bytes: 0.005 as a float; FFFF; number of glyphs (164); 0; size (low half) and 4; 1 if scalable. Then, in order: 8 bytes a glyph
(number, 1, pointer), 8 bytes a glyph (FFFFFFFF, FFFF, 0), advances (16 bits), codes (16 bits, Unicode, ascending), each aligned to 4. Meshes as in
[ui-movies.md](ui-movies.md): one rectangle a glyph, two corners with u and v, from the baseline, x from the pen. **There is no kerning**: no bytes are left for it,
and glyphs in frames are one advance apart.

Sizes 200, 240 and 280 (10, 12, 14 pixels) are pictures at their size, one texture each, texel for pixel. The scalable one has size 0, drawn at 1024
units to the text's size, one pixel to 60 units (all confirmed). A library has only the sizes its texts need, so word 4 of a text means
another size in each.

## Layout (confirmed in frames unless said)

- The pen starts at the box's left, on a baseline one **size** under the top of the field's own place (y + size), not of the box.
- Text of a font with a size stands on whole pixels: the place is rounded to 20 units. The scalable one is not.
- The next glyph is advance x scale on, cut to a whole unit. Scale is 1, or size / 1024 for the scalable font.
- Lines are the size apart; the leading does not count.
- Room is right - 40 - left. Right aligned: ends there. Middle: half of what is left. Both rounded to pixels, but not for the scalable font. Spaces at a line's end count,
  but not the one a line was broken at: that counts in the **next** line's width, though it is drawn in neither (confirmed: a popup's two lines in the middle, 2 pixels
  and 1 off without, in `compare_ui_session.py`; right aligned ones were not seen).
- Wrapping is at words, when the word's end would go beyond **room - 100**. Lines that come from such a break have **the width of a space less**: the game seems to
  count the space it broke at. Confirmed: first lines of 2,140 units kept and of 2,180 broken with a room of 2,250, later ones of 2,080 and 2,120, and every text
  of the menus that were compared. Any limit from room - 109 to room - 91 fits. A word that is too long alone starts a second line even from the first (one-off).
  A field without 1800 neither wraps nor cuts: long text runs out of its box (one-off).

A change of the table's bytes shows only when a movie takes the text anew: fields keep their glyphs (one-off).

## Wrong turns

- The limit was first taken as room - 80, then as room - 60 with room for a space after the word. Both fit every text seen until the next
  one. What told was a sweep of made-up texts, and then that all that did not fit were later lines.
