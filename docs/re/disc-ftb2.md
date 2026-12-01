# FTB2 disc survey

UCUS98645 1.00, 485 files. From the extension and first bytes of each file. Extract a disc for the checkers
with `tools/re/extract.sh IMAGE NAME`.

| Kind | Files | Bytes | Format | Confidence |
|---|---|---|---|---|
| zdb | 393 | 350,373,760 | [Container](zdb.md), one directory per level for most | confirmed |
| zar | 9 | 334,247,168 | [Archive](zar.md) of sounds and sound banks | container confirmed |
| pmf | 17 | 146,958,336 | Standard PSP movie (by its magic) | likely |
| bnk | 41 | 25,228,152 | [Sound bank](sound-banks.md) for Sony's SCREAM library, which the game's log names | confirmed |
| at3 | 2 | 181,576 | Standard ATRAC3 in RIFF | likely |
| raw | 7 | 3,932,160 | Unknown | unknown |
| dat | 1 | 8,303,888 | Standard PSP PBP package (by its magic) | likely |
| bin, prx, png, sfo, cer | 15 | | Standard system files | likely |

The two ZDB and ZAR containers are 76% of the disc's file bytes.

Entries of the ZDBs that the interface uses: `FSHl` (5) are its movies ([ui-movies.md](ui-movies.md)), `LOCZ` (1) the table of texts
([ui-text.md](ui-text.md)). `FONT` (1), `MINl`, `MSNl` and `CCCD` were not looked at.
