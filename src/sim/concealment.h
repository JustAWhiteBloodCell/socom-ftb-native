#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string_view>

#include "formats/ai_grid.h"
#include "sim/simulation.h"

namespace socom::sim {

// What makes up how well someone is hidden that does not change in a mission. Not part of a state. docs/re/ui-hud.md
struct Hiding {
	// Where the light part comes from: the AI's map, the same with roofed cells darkest, or one darkness for the whole level.
	enum class Light : std::uint8_t { Map, Roofed, Whole };
	Light light = Light::Map;
	float level = 0;                       // the level's part, of its MISN entry
	float player = 0;                      // the player's own, of the first character
	std::map<std::uint32_t, float> types;  // others' own, by the names of their characters
};

// The factor of light where feet are: none where the AI's map has no cell, but for a level that is dark as a whole.
[[nodiscard]] std::optional<float> lightAt(const formats::AiGrid &grid, const Vector &feet, Hiding::Light light = Hiding::Light::Map);
// How a level's light is told, by the directory of its mission, as measured in the game: others as the AI's map (ours). docs/re/ui-hud.md
[[nodiscard]] Hiding::Light lightOfLevel(std::string_view directory);
// The factor of what is underfoot: 0 where there is no cell.
[[nodiscard]] float groundAt(const formats::AiGrid &grid, const Vector &feet);

// What concealment goes to, 0 to 1, of the parts' factors.
struct Parts {
	float own = 0, light = 0, ground = 0, speed = 0;
	Stance stance = Stance::Standing;
	float level = 0;
	std::uint32_t difficulty = 0;  // the variable ai_difficulty
};
[[nodiscard]] float concealmentOf(const Parts &parts);

// Moves everyone's on by some time: down to what it goes to at once, up by a quarter a second.
void hide(const Hiding &hiding, const formats::AiGrid &grid, State &state, float seconds);

}  // namespace socom::sim
