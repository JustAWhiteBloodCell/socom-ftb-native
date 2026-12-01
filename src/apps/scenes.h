#pragma once

#include "overlay.h"
#include "character.h"
#include "chase.h"
#include "sim/story.h"

namespace socom::apps {

// What a scene shows, docs/re/scenes.md. It reads the state and changes nothing in it.
// Where its camera is, if it has one now.
[[nodiscard]] std::optional<Chase> sceneCamera(const sim::Story &story, const sim::State &state);
// How someone of it stands now, by the name of the script that moves them. Nothing if that does not now.
[[nodiscard]] std::optional<Character::Posed> scenePose(const assets::Asset &asset, const sim::Story &story, const sim::State &state, std::uint32_t name);
// The same of the player.
inline constexpr std::uint32_t kScenePlayer = 0x98197A65;

// How what a scene brings along is now, if it is there.
[[nodiscard]] std::optional<Character::Posed> scenePose(const assets::Library::Prop &prop, const sim::Story &story, const sim::State &state);

// A colour (alpha, red, green, blue) over all of the picture, so much of it.
[[nodiscard]] Flat tint(std::uint32_t color, float share);

}  // namespace socom::apps
