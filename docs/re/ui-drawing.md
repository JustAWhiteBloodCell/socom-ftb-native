# Interface: drawing

FTB2, `tools/harness/watch_ui_draw.py`: one frame each of three menus and a mission, 671 draws, 24 of 24 claims with their controls. In PPSSPP.

| Finding | Confidence |
|---|---|
| The interface is drawn last, over the 3D frame, in one ordinary display list | one-off |
| Shapes: triangles, **straight from the loaded entry's vertices** (types 180 and 182), with the count stored there | confirmed, 293 of 293 |
| Texts: rectangles (type 182) that the game makes in memory, one for each glyph | confirmed, 126 runs |
| Projection: x / 4800 - 1, 1 - y / 2720. So one unit is 1/20 pixel with y down, and the stage is the screen. No other scaling, no safe frame | confirmed |
| The movie's matrix is the PSP's view matrix, z -50. It is the product of the matrices on the way from the stage to the shape | confirmed, 287 of 293; the other 6 are pictures in texts, which stand where the text has them |
| Color is the PSP's material color: the surface's (A, R, G, B) times the colors on the way. | confirmed, 284 of 287; the 3 others are black dimmers whose alpha code sets (likely) |
| Colors are multiplied in two cut steps: c (255 t >> 8) / 255, for a stored c and the product t of the keys on the way, 256 being 1. What becomes 0 in alpha is not drawn at all | confirmed: 560 draws within 1 in `compare_ui.py` |
| Blending: source alpha, one minus source alpha. No depth test was noticed, no light, fog or culling | blend, light, fog, culling confirmed |
| Texture: linear filter both ways, texture times color, alpha from both. Regions are only the u and v of vertices: there is no table of regions | confirmed |
| A surface's texture is the library's of that number, but a mission's picture takes the place of one (code gives its name to the game) | 132 of 133 confirmed, the reason likely |
| Order: depth by depth, a clip's inside when it is met. Control: not backwards | confirmed, 9 of 9 movies |
| Movies are drawn one after the other: the lobby's frame, then the screen, then a popup | confirmed for the pairs in `watch_ui_menus.py` |

There is no clipping to a box and no mask. Elements outside the stage (clips kept there as a store) are drawn too.

Where the script asks for less than all (95% to 98%), the share was set after the first run showed which did not fit. Looked at by hand,
those were the pictures in texts, the dimmers and the replaced picture; 3 of 126 baselines and 6 of 108 alignments were not looked into. The order is
tested without pictures in texts, which failed it at first.

## The engine against PPSSPP

`tools/harness/compare_ui.py`, 20 of 20 claims on four menus: the engine, given a moment (`socom_ui_shot`), draws all 560 draws in order, with the same vertices within 1.5
of 1/20 pixel, the same textures (but for one picture of a mission) and colors within 1. Taken from PPSSPP, so that drawing is tested alone: frames, alphas that
code sets, values of variables. The frames are found by which fit best, so that they fit says little; that all draws then fit says much.

The pictures are alike (0.995 and 0.997 of correlation where nothing else is on the screen) but PPSSPP's are darker: the game draws into
**16-bit colors (565) with dithering on** (one-off, read in two frames), and each blend is cut again.

| Finding | Confidence |
|---|---|
| In a picture of the game's armory (PPSSPP) every red and blue is a multiple of 8 with its top bits again below (0, 8, 16, 24, 33, 41 ... 247, 255) and every green one of 4 the same way (0, 4, 8 ... 251, 255): colors of 5, 6 and 5 bits shown in 8 | one-off, all of one picture |
| Flat panels there have a pattern of four by four pixels, whose brighter ones in the first row are the second and fourth: as the matrix -4 0 -3 1 / 2 -2 3 -1 / -3 1 -4 0 / 3 -1 2 -2, added before the cut, does | the pattern one-off; the matrix is the PSP's SDK's usual one and was not read from the game (the only one found in its memory was all 0), so likely |

**In the engine** Accurate does the same for what each draw puts out (`Settings::sixteenBit`, in both renderers' fragment shaders), so opaque draws look as the game's; blends are of 8 bits
and not cut again, so translucent ones differ by a step or so (ours). Enhanced keeps 8 bits.

## Not drawn by movies

| What | How | Confidence |
|---|---|---|
| Reticle, compass, teammates on it | Small models (type 1A2) of a loaded ASST entry through the mission's own projection, camera at the origin, z -298; see [ui-hud.md](ui-hud.md). Which entry: not searched | model matrices confirmed |
| Weapon pictures | The weapons' models, likely lit by `weapon_light` of `hud_options` | guess |
| The map's lines | Lines in screen coordinates, 8 bytes a vertex: color 4444, x, y, z as 16 bits | confirmed |
| Characters in the armory and team screens | 3D, into places that code names | guess, from the calls |
| Loading screens | The movie `EE4FA9BD`; `RAW` files were not looked at | movie one-off |

[meshes.md](meshes.md) guesses that unexplained vertex blocks of a frame are interface. In the mission's frame all type 180 and 182 draws
are (confirmed); type 1FF triangle fans and strips in it are not.

## Unknown

The exact depth state; whether the game skips a movie that is wholly covered; tint of a popup's background.
