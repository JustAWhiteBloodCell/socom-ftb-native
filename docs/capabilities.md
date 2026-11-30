# Capabilities

Several sessions work on this project at once, each in its own worktree. One capability has one session at a time:
whoever takes it, with `tools/claim.py`, before researching, planning or writing anything in it.

    tools/claim.py board                           who holds what
    tools/claim.py take NAME "what you will do"    refused if another holds it, or the goal is about what another holds
    tools/claim.py release NAME                    once the work is on main, or with --abandon
    tools/claim.py guard                           whether your changes are in what you hold

- **Refused?** Do not build it under another name. Ask the holder for what you need, and do something else.
- **Nothing fits?** Add a row first, on main if you can, so that others see it. A file belongs to one capability.
- A holder is a branch. Claims are in the shared git directory, so every worktree sees them at once; they are not committed.
- The gate and, in Claude Code, a hook after each command run `guard`. Only with more than one worktree: a lone clone
  needs no claims. Files that a merge brings in do not count.
- `tools/claim.py break NAME "the user's words"` ends another's claim. Only the user decides that. It is logged.

Words: a goal is about a capability if it has all the words of one of its entries, each as the start of a word.
Paths: `*` matches anything. Files under `shared` need no claim: change few lines, and expect to merge.

| Capability | Words | Paths |
|---|---|---|
| shared | | README.md CLAUDE.md CMakeLists.txt docs/architecture.md docs/open-items.md docs/capabilities.md docs/harness.md docs/re/README.md docs/re/disc-ftb2.md docs/screenshots/* src/apps/disc_* src/apps/drawable.h src/apps/socom_play.cpp src/assets/library.* src/sim/simulation.* src/sim/save.* src/sim/rules.h tests/sim_test.cpp tests/play_test.cpp |
| disc-files | iso, cso, disc image, archive, container | src/disc/* src/vfs/* src/formats/zdb.* src/formats/zar.* src/formats/source.h src/formats/bytes.h docs/re/zdb.md docs/re/zar.md tests/disc_test.cpp tests/iso9660_test.cpp tests/containers_test.cpp tools/harness/watch_zdb.py tools/re/check_zdb.py tools/re/check_zar.py tools/re/extract.sh |
| cache | cache | src/cache/* tests/cache_key_test.cpp tests/store_test.cpp |
| models | mesh, texture, pixel, vertex | src/formats/mesh.* src/formats/parts.* src/formats/texture.* src/formats/pixels.* src/convert/model.* src/convert/texture.* src/apps/texture_decode.cpp src/apps/vertex_decode.cpp docs/re/meshes.md docs/re/parts.md docs/re/textures.md tests/mesh_test.cpp tests/model_test.cpp tests/texture_test.cpp tests/pixels_test.cpp tools/harness/compare_pixels.py tools/harness/compare_vertices.py tools/harness/watch_meshes.py tools/harness/watch_textures.py tools/harness/watch_texture_setup.py tools/re/check_meshes.py tools/re/check_parts.py tools/re/check_textures.py |
| levels | fog, sky, lighting, scroll, drawing order, placed object | src/formats/level.* src/formats/node.h src/formats/universe.* src/convert/lighting.* src/apps/light_vertices.cpp docs/re/levels.md docs/re/fog.md docs/re/lighting.md docs/re/order.md docs/re/scrolls.md tests/level_test.cpp tools/harness/compare_lighting.py tools/harness/watch_levels.py tools/harness/watch_fog.py tools/harness/watch_lighting.py tools/harness/watch_order.py tools/harness/watch_scrolls.py tools/re/check_levels.py tools/re/check_lighting.py tools/re/check_scrolls.py |
| animation | animation, clip, skeleton, skinning, bone | src/formats/actions.* src/formats/animation.* src/formats/animset.* src/formats/names.* src/formats/skeleton.* src/convert/motion.* src/convert/pose.* src/apps/character.* docs/re/actions.md docs/re/animations.md docs/re/animsets.md docs/re/skeletons.md tests/animation_test.cpp tools/harness/watch_actions.py tools/harness/watch_animation.py tools/harness/watch_animsets.py tools/harness/watch_changes.py tools/re/check_actions.py tools/re/check_animations.py tools/re/check_animsets.py tools/re/check_skeletons.py tools/re/name_clips.py |
| movement | walk, collision, slope, wall, movement, camera | src/sim/ground.* src/formats/collision.* src/apps/chase.* src/apps/sim_run.cpp docs/re/contact.md docs/re/speeding-up.md docs/re/gameplay-camera.md docs/re/gameplay-collision.md docs/re/gameplay-player.md tests/collision_test.cpp tools/harness/compare_walks.py tools/harness/contact_arena.py tools/harness/watch_contact.py tools/harness/watch_diagonals.py tools/harness/watch_speeding_up.py tools/harness/watch_walk.py tools/harness/watch_gameplay_camera.py tools/harness/watch_gameplay_collision.py tools/harness/watch_gameplay_player.py tools/re/check_gameplay_collision.py |
| people | teammate, enem, hostage, outfit, where characters stand | src/sim/people.* src/apps/crowd.* src/formats/characters.* src/formats/mission.* docs/re/characters.md docs/re/people.md tests/character_test.cpp tests/mission_test.cpp tools/harness/watch_outfit.py tools/harness/watch_people.py tools/re/check_characters.py tools/re/check_people.py |
| ai | ai, behaviour of enem, patrol, order teammate | src/sim/ai* src/formats/ai_grid.* docs/re/gameplay-ai.md tests/ai_test.cpp tools/harness/watch_gameplay_ai.py tools/harness/watch_gameplay_orders.py tools/harness/watch_gameplay_sight.py tools/harness/watch_gameplay_enemies.py tools/harness/watch_gameplay_alerts.py tools/harness/watch_gameplay_paths.py tools/harness/watch_gameplay_telling.py tools/re/check_ai_grid.py |
| combat | weapon, shoot, combat, damage, grenade, ammunition | src/sim/weapon* src/sim/combat* src/formats/weapon* docs/re/*weapon* docs/re/*combat* tests/weapon_test.cpp tests/combat_test.cpp tools/harness/watch_*weapon* tools/harness/watch_*combat* tools/re/check_weapons.py |
| effects | particle, muzzle, tracer, effects of shots | src/formats/effects.* src/apps/effects.* docs/re/effects.md tests/effects_test.cpp tools/harness/watch_effects.py tools/re/check_effects.py |
| script-runner | run script, script runner, interpreter, script program, story | src/script/* src/formats/script.* src/formats/program.* src/sim/story.* docs/re/ui-scripts.md docs/re/story.md tests/script_test.cpp tests/story_test.cpp tools/harness/compare_story.py tools/harness/watch_story_calls.py tools/re/check_ui_scripts.py tools/re/check_story.py |
| script-commands | script command, measure command, condition, opcode | docs/re/gameplay-script.md docs/re/gameplay-zrdr.md tools/harness/watch_gameplay_calls.py tools/harness/watch_gameplay_operands.py tools/harness/watch_gameplay_script.py tools/harness/watch_gameplay_zrdr.py tools/re/check_gameplay_script.py tools/re/check_gameplay_zrdr.py |
| missions | play mission, mission objective, mission gate, intel, demolition | docs/re/gameplay-missions.md docs/re/gameplay-state.md tools/harness/watch_gameplay_common.py tools/harness/watch_gameplay_gates.py tools/harness/watch_gameplay_intel.py tools/harness/watch_gameplay_mission* tools/harness/watch_gameplay_ranges.py tools/harness/watch_gameplay_state.py tools/re/check_gameplay_missions.py src/sim/action* tests/action_test.cpp |
| menus | menu, movie, lobby | src/ui/* src/formats/movie.* src/formats/texts.* src/assets/interface.* src/apps/campaign.* src/apps/menu.* src/apps/screen.* src/apps/socom_menu.cpp src/apps/socom_ui_* docs/re/ui-drawing.md docs/re/ui-menus.md docs/re/ui-movies.md docs/re/ui-text.md tests/campaign_test.cpp tests/menu_test.cpp tests/movie_* tests/player_test.cpp tests/session_test.cpp tools/harness/compare_ui* tools/harness/watch_ui_common.py tools/harness/watch_ui_draw.py tools/harness/watch_ui_menus.py tools/re/check_ui_movies.py tools/re/check_ui_text.py src/formats/mission_list.* docs/re/ui-missions.md tests/mission_list_test.cpp tools/re/check_ui_missions.py |
| launcher | launcher | src/launcher/* src/user/* src/apps/socom_launcher.cpp tests/launcher_test.cpp tools/launch.sh |
| hud | hud, reticle, compass, tactical map | src/hud/* docs/re/ui-hud.md tests/hud_test.cpp tools/harness/watch_ui_hud.py src/formats/hud_scene.* src/apps/hud_view.* tests/hud_scene_test.cpp tools/harness/compare_hud.py tools/re/check_ui_hud.py src/formats/map_lines.* tests/map_lines_test.cpp src/apps/hud_input.* |
| overlay | overlay | src/apps/overlay.* |
| renderer | vulkan, opengl, renderer, shader | src/render/* src/platform/window* src/platform/presenter.h src/platform/letterbox.cpp src/apps/cube.h src/apps/socom_shots.cpp src/apps/socom_view.cpp src/apps/socom_assets_view.cpp tests/render_test.cpp tools/compare_renderers.py |
| controls | gamepad, keyboard, controls | src/platform/controls.* |
| sound | sound, audio, music, voice | src/audio/* src/formats/sound* docs/re/sound* tests/sound_test.cpp tools/harness/watch_sound* tools/re/check_sound* |
| multiplayer | multiplayer, network | src/net/* docs/re/net* |
| overrides | override | src/overrides/* docs/design/overrides.md tests/override* tools/re/check_override* |
| mission-dsl | dsl, decompil, mission language | src/dsl/* docs/design/mission-dsl.md tests/dsl* tools/re/check_dsl* |
| ftb1 | ftb1, fireteam bravo 1 | docs/re/ftb1* tools/re/check_ftb1* |
| tooling | gate, harness, hook, claim | tools/check.py tools/claim.py tools/test_claim.py tools/screenshots.py tools/menu.sh tools/play.sh tools/view.sh tools/harness/psp.py tools/harness/wsclient.py tools/harness/test_* tools/harness/smoke.py tools/harness/bootstrap.sh tools/harness/pin.env tools/harness/patches/* .githooks/* .claude/settings.json .gitignore .clang-format |
