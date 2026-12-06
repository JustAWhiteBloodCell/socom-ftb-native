# Texture records and state blocks

Evidence, on FTB2 without exceptions:

- `tools/re/check_textures.py`: every record (22,313) and state block (51,515) of the disc. Static.
- `tools/harness/watch_textures.py`: the 291 blocks in RAM at the first menu.
- `tools/harness/watch_texture_setup.py`: the game's own routine that turns a record into commands, run on every
  distinct record header of the disc (121).
- `tools/harness/compare_pixels.py`: our decoder against PPSSPP's graphics unit.

FTB1: `disc_textures` parses all 7,296 records with the same layout, 3 of them with mipmaps (byte 1A, [ftb1.md](ftb1.md)). FTB1
state blocks have not been looked at, and nothing about FTB1 was checked live. Little-endian.

## Record

Records are listed by a part's third object table ([parts.md](parts.md)). They are packed: each ends exactly
where the next begins, and the last where the first object table starts (confirmed, FTB2).

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Class marker, the same in every record | likely |
| 08 | Hash, the name that state blocks use | confirmed |
| 0C | 30, the start of the image | confirmed |
| 10 | Pixel format, the PSP's number: 0, 1, 2, 3, 4, 5 or 8 | confirmed |
| 14 | Width (low half) and height (high half), powers of two | confirmed |
| 18 | Low half: width of a stored row in pixels, the width but at least 16 bytes | confirmed |
| 1A | Byte: further mipmap levels, each half the size of the one before, rows padded to 16 bytes, after the image and before the palette. Zero on FTB2; 2 on 3 of FTB1's records | zero confirmed; the levels static on FTB1's 3 (their palettes are where those sizes put them) |
| 1B | Byte, unknown | unknown |
| 1C | Start of the palette, or 0 for a format without one | confirmed |
| 20 | Palette format, the PSP's number, if there is a palette | confirmed |
| 24 | Byte: size of the palette in units of 32 bytes | confirmed |
| 25 | Byte, unknown; 1, 2, 4 or 8, by the format | unknown |
| 26 | Byte: pixel order. 1 is swizzled, 0 is plain rows | confirmed |
| 27 | Byte: blend mode, see below | confirmed |
| 28, 29 | Bytes: 1 to clamp u and v, 0 to repeat | confirmed |
| 2A | Bit 4: dither. Bit 2: translucent ([order.md](order.md)). The other bits are unknown | confirmed |
| 2C | Zero | unknown |

The game loads the byte at 26 into the swizzle command as it is, in the routine that fills a state block and, as
read from its code in RAM, at 58 of the 59 places that set a texture mode to draw directly. The other is not
about these records (likely). No other rule is needed, and none was found that depends on the format.

On FTB2 the order is swizzled in every record of formats 0 to 4 and plain in all 176 of format 8. In format 5 one
record of 6,539 is plain, so the format does not decide it.

The image of a paletted record is at 30. Rows are padded to 16 bytes, and the palette follows directly. It has
16 colors for format 4 and 256 for format 5. No record is less than 8 rows high.

Blend modes, as the commands the routine gives (confirmed):

| Byte 27 | Blending | Source and destination | Fixed colors |
|---|---|---|---|
| 0 | on | both fixed | white, white |
| 2 | on | source alpha, one minus source alpha | not used |
| 4 | on | source alpha, fixed | white for the destination |
| 5 | on | source alpha, fixed, subtracted from the destination | white for the destination |
| 6 | off | | |

1 and 3 are not on the disc.

The libraries of the interface ([ui-movies.md](ui-movies.md)) have records of the same layout outside these entries: 225, of formats 1, 3, 5,
8 and, in 24, **9 and 10** (the PSP's DXT3 and DXT5 numbers). The counts and rules above do not cover them. Rows of the three 8 by 8 ones in blocks are not padded: word 18 is 8.

## State block, 140 bytes

| Offset | Meaning | Confidence |
|---|---|---|
| 00-6B | Graphics commands that end with a return (0B) | confirmed |
| 74 | Hash of the texture | confirmed |
| EC | Number of draws in the block's list | confirmed |
| F4 | High half: number of vertices | confirmed |
| F8 | Size of the vertices in bytes | confirmed |

The texture address, width, size and palette address commands are zero on disc. The game fills them in from
the record its hash names (confirmed). All 1,715 hashes in blocks name a record somewhere on the disc, not
always in the same file. 80-DF looks like a box, and the other words are unknown.

## Decoding

`src/formats/pixels.cpp` decodes every format on the disc, in both orders. `compare_pixels.py` has PPSSPP's
software renderer draw textures of random bytes and compares every byte: 84 cases (formats 0 to 5 in both orders,
each palette format, and formats 8, 9 and 10 in plain order, at three sizes and small) and all are equal.

- Formats 0, 1 and 2 are the 565, 5551 and 4444 of the palettes. Format 3 is 8888.
- Format 8 is DXT1: rows of 8-byte blocks of 4x4 pixels. A block has sixteen 2-bit choices first, lowest bits left
  and top, then two colors with red in the high five bits. Colors are shifted up but not widened, and mixes are
  rounded down. Choice 3 is transparent black if the first color is not the larger number.
- Formats 9 and 10 have blocks of 16 bytes: the colors as in format 8, with its rule for a first color that is not larger, then alpha. Format 9: sixteen 4-bit
  alphas, shifted up but not widened. Format 10: sixteen 3-bit choices, then the two alphas; mixes rounded down, in sevenths if the first is
  larger, else in fifths with 0 and 255 as the last two. Equal in all 8 cases of the two that were compared, where alpha is always the block's own.
- A swizzled image in blocks is refused: none exists on the disc, and it was not compared.

This is equality with PPSSPP, not with a real PSP. The rounding of DXT1 colors is where the two could differ.
