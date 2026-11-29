# Lighting

FTB2 only. Evidence: `tools/re/check_lighting.py` on all 29 UNIV entries; live, `tools/harness/watch_lighting.py` on
three frames of one mission; `tools/harness/compare_lighting.py` against PPSSPP's graphics unit. Little-endian.

## UNIV entry

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | 0 and 40, the start of the lights | confirmed |
| 40, 50, 60 | Directions that three lights shine in: three floats, not of length 1, and a zero | first two confirmed |
| 70, 80, 90 | Their colors, 0 to 1 | first two confirmed |
| A0 | Ambient color | confirmed |
| 180 | Offset of an object with the fog ([fog.md](fog.md)) | confirmed |
| the rest | Unknown | unknown |

The third light was never on. Its color is out of range in one entry (a menu's). In each level's directory one
file has one (one-off).

## How the game lights

Live, all of 3,819 lit draws: two lights are on, directional and diffuse only. The hardware's light 0 is the entry's
second, light 1 its first. Colors and ambient are the entry's. Light directions are set in the space of the character
they light, and in 4,768 of 4,768 weighted draws turn into the entry's, negated, in the world (confirmed). Rigid
pieces of a character keep the character's directions while their own matrix turns their normals (likely).
The material's ambient color is white, vertex colors are not used, and the diffuse color is gray (confirmed).

That gray is a byte at 95 of the character's scene node divided by 127, at most 1, times the color at 78 of the mesh,
which is white in every mesh of the disc. Read from the code in RAM, and the values agree for one character (42 gives 54
hex) (likely). In RAM 255, 42, 1 and 0 were seen; level nodes have FF on disc. The game sets it as it runs, probably from what a
character stands on (guess).

Draws without light or vertex colors use the state block's color: 215 of 215 (confirmed). The block's color commands
come after its return, so a lit draw never runs them.

Which draws are lit does not follow from bit 20 of the state block's word 118, though nearly all character and weapon
parts have it and nearly all level parts do not: the bit was set in 429 of 1,632 lit draws. In these frames lit were
weighted lists and lists without vertex colors of characters, weapons and the like, and 12 draws with vertex colors.
Level meshes were not (likely).

## The sum

Per vertex: ambient times material, plus for each light its color times the diffuse color times the cosine between
normal and direction, if positive. `compare_lighting.py` has PPSSPP light 256 random normals in 8 random settings: ours is never off
by more than 2 of 255. Colors are multiplied as (2a+1)(2b+1)/1024 with each term cut down (confirmed within that).
PPSSPP is not a PSP.
