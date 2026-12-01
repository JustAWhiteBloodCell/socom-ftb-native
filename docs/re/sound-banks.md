# Sound banks (BNK)

FTB2. Static: `tools/re/check_sound_banks.py`, all 41 banks, no exceptions. Live: `tools/harness/watch_sound.py`. Little-endian.
The game's log and its own messages name the library: SCREAM, of Sony. The same 41 files are in `BNKSTORE.ZAR` ([zar.md](zar.md)).
FTB1's 52 banks have this layout too, but five break a claim.

Names of fields and of grain kinds are those that are publicly known for SCREAM on other consoles; what they do here is evidence only where a row says so.

## File

Six words: version 3, 2 parts, then offset and size of the **block** and of the **samples** (confirmed static).

Block, offsets from its start:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | `SBlk`, then version 3 | confirmed static |
| 08 | Flags: 4, and 100 if there are names | confirmed static |
| 0C | Up to four letters of its name, backwards | likely |
| 16, 18, 1A | Number of sounds, grains, samples (16 bits each) | first two confirmed static, samples likely |
| 1C, 20 | Offset of the sounds (40) and grains | confirmed static |
| 28, 2C | Size of the samples | confirmed static |
| 34, 38 | Offset of the parts, and of the names or 0 | confirmed static |

**Sound**, 12 bytes: volume (20 to 127), group, pan 16 bits (0 in all), number of grains (8 bits), limit, flags (16 bits), byte offset of
its first grain. Grains of sounds follow each other without gaps (confirmed static). Limit and flags: unknown.

**Grain**, 8 bytes: a word with the kind in its top 8 bits and a value in the rest, then the time to wait before it, in ticks.

**Tone**, 24 bytes, in the parts where a grain of kind 1 or 9 says:

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Priority | likely |
| 01 | Volume | confirmed |
| 02, 03 | Center note, fine in 128ths, signed; the note is negative in all | confirmed |
| 04 | Pan, 16 bits, signed, degrees | confirmed |
| 08, 09 | Semitones that a bend goes down and up | confirmed |
| 0A, 0C | Envelope: the SPU's two words for attack, decay, sustain and release | confirmed as below |
| 0E | Flags | unknown |
| 10, 14 | Offset and size of its samples | confirmed static; live size confirmed |

**Names**, at 38: a name of the block, words, and from 98 on entries of 20 bytes: 16 for a name, its sound's index; empty ones have no name.
Every sound of the 35 banks that have names has one (confirmed static). Names start with `.`, `!`, `~` or `_`, which belongs to them.

**Samples** are the PlayStation's 4-bit ADPCM: lines of 16 bytes with filter and shift, flags, and 28 samples. Filters are below 5, shifts below 13.
Flags: 1 ends a sample, after which a line with 7 may follow. Or 6, 2s and 3: a loop, from the line with 6 to the one with 3. A line of flag 4 at the start,
or 2 before a 6, changes nothing (confirmed static that there are no other patterns, 3,797 samples).

## How it is played (confirmed live, `watch_sound.py`, unless said)

Measured on the click of the menu's cross button, with the bank changed in RAM and what the game then asks of the sound library read.

- **Ticks**: 258.4 a second, three in 512 samples at 44,100 Hz. From 240 to 960 ticks, 2.786 s.
- **Volume**: every volume v counts as v²/127, rounded down. Full is 4096 on the PSP's scale times the product of the sound's and the tone's, with the pan's
  factor: sound 100 and tone 110 is 78 and 95 of 127, 1330 on each side. At most 2 off in 10 cases.
- **Pan**, degrees, sound's plus tone's: right is sin(45° + a/2), left the cosine, for -90 to 90; behind it is mirrored. 90 is right only, 0 and 180 the same.
- **Pitch**: 1000 is 44,100 Hz. A tone's is 4463.2 times 2^((60 - n) / 12), n the negative center note made positive less its fine part over 128. Within 0.12% in
  11 cases. So the samples' rate is as if a note were 48,000 Hz. A whole tone's rate is 22,050 at -74 and 66.
- **Bend** b: up by b/127 and down by b/128 of the tone's range. It is for the tones after it and those that sound already (likely).
- **Volumes and pans below zero**: -1 to -4 take the sound's own register 0 to 3, pan as 360 r/127, rounded down. -5 is random (seen, its range not).
- **Envelope**: the game turns the two words into rates of the PSP. Sustain level is (word 1's low 4 bits + 1)/16. Their meaning is the SPU's: attack 7 bits, decay
  4, sustain 4; in the second the sustain's direction and 7 bits, release 5 with bit 5 exponential (likely: modes and rates for 28 values were read once, the
  modes fit, and the decay's rates are within 3% for the three worked out).

| Kind | Value | What it does | Confidence |
|---|---|---|---|
| 1, 9 | Offset | Plays a tone | confirmed, 9 likely (3 on both discs) |
| 4 | Offset of 16 bytes | Oscillator, below | confirmed |
| 5, 6 | Offset of 32 bytes | Plays, stops another sound: volume, two words, its index or -1 and a name, which another bank may have. How its volume counts is not known | likely |
| 20 | | Nothing but its wait | confirmed |
| 21, 22 | | Start and end of a loop without end. The wait of the end is in the loop | confirmed |
| 24 | | Stops the sound | confirmed |
| 25 | n, m | Of the n groups of m grains that follow, one by chance, then on behind them | confirmed |
| 26 | n | Waits up to n ticks, by chance | likely |
| 27 | n | Bends by chance, at most n either way | likely |
| 28, 29 | n | Sets the bend; adds to it (8 bits) | confirmed |
| 30, 31 | r, v or r, low, high | Sets a register; by chance from low to high | 30 confirmed, 31 likely |
| 32, 33 | r | Adds one, takes one | confirmed in one case each |
| 40 | v, r | Adds v to a register | one-off |
| 44 | r, s | Copies register r to s | one-off |
| 34 | r, how, v | Skips the next grain unless r is below (0), equal to (1), above (2) v; 3 never skips | confirmed |
| 35, 36, 37 | n | Marker n; goes on at marker n; at one of a range | confirmed, 37 one case |
| 38 | | Waits for its tones to end | confirmed |
| 39 | n, m | As 25, but one after the other | confirmed |
| 41 | | Releases its tones | confirmed |
| 23, 43 | | Others | unknown |

**Oscillator**: which of the sound's (0 to 3 likely), target, 0, shape; a word of 400 in those seen; depth (16 bits at 6); start (at 0A, likely in 2048ths of a turn); what it goes on by each tick (at 0C),
of a turn of 2^27. Measured live, `watch_sound.py oscillator`:

| Target | Depth d does | Confidence |
|---|---|---|
| 1 | Volume, between as it is and less, 1 - d/1024 of it at the end | likely, one series |
| 2 | Pan, 180 d/1024 degrees to either side | confirmed |
| 3 | Pitch, 48 d/1024 semitones to either side | confirmed for one depth |
| 4 | Bend, 127 d/1024 to either side | confirmed for two |

Shapes: 1 a cosine (begins at its most), 3 a triangle and 4 a saw (begin in the middle), confirmed where they begin; 2 did nothing. A turn took 977 ms where 2^27 over the step is 256 ticks, 990 ms.

Registers below zero, -1 to -4, are shared by all sounds (guess). Tones of one sound sound together; a grain does not wait for a tone before it (confirmed).

Not looked into: limits and flags of sounds, priorities, reverberation, other targets and shapes of oscillators.
