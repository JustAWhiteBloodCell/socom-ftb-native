# Reverse engineering workflow

1. Start from a save state in `.harness/` and use only the exact calls in [harness.md](../harness.md), so the run repeats.
2. Observe through the harness: memory, breakpoints, inputs, screenshots.
3. Write the finding here, in our own words, one file per subject.
4. Implement from that file, then compare engine and harness on the same inputs.

Record in each finding: disc ID, the state's PPSSPP revision, steps, what was seen, and confidence.
Do not paste disassembly, decompiler output, game text or asset bytes. Addresses and field layouts are fine.

A claim about a file format can also be `confirmed` by a checker in `tools/re/` that tests it on every such
file of a disc. Say that it is static.

Findings: [actions.md](actions.md), [animations.md](animations.md), [animsets.md](animsets.md), [characters.md](characters.md), [people.md](people.md), [story.md](story.md), [contact.md](contact.md), [disc-ftb2.md](disc-ftb2.md), [ftb1.md](ftb1.md),
[effects.md](effects.md), [films.md](films.md), [fog.md](fog.md), [gameplay-ai.md](gameplay-ai.md), [gameplay-state.md](gameplay-state.md), [gameplay-player.md](gameplay-player.md),
[gameplay-camera.md](gameplay-camera.md), [gameplay-collision.md](gameplay-collision.md), [gameplay-missions.md](gameplay-missions.md), [gameplay-script.md](gameplay-script.md),
[gameplay-zrdr.md](gameplay-zrdr.md), [levels.md](levels.md), [lighting.md](lighting.md), [meshes.md](meshes.md),
[order.md](order.md), [parts.md](parts.md), [scenes.md](scenes.md), [scrolls.md](scrolls.md), [skeletons.md](skeletons.md), [sound-banks.md](sound-banks.md), [sound-list.md](sound-list.md), [speeding-up.md](speeding-up.md),
[textures.md](textures.md), [unused.md](unused.md) (what is there and not used), [ui-drawing.md](ui-drawing.md), [ui-hud.md](ui-hud.md), [ui-menus.md](ui-menus.md), [ui-missions.md](ui-missions.md),
[ui-movies.md](ui-movies.md), [ui-scripts.md](ui-scripts.md), [ui-text.md](ui-text.md), [weapons.md](weapons.md), [zar.md](zar.md), [zdb.md](zdb.md).
