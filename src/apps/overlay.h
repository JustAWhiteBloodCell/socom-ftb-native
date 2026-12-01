#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "render/types.h"
#include "sim/simulation.h"
#include "sim/story.h"

namespace socom::apps {

// What the overlay tells. It only reads: nothing in the simulation depends on it.
struct Facts {
	std::string level, device;
	std::uint64_t tick = 0;
	sim::Player player;
	sim::Input input;
	std::array<float, 3> eye{};
	float speed = 1;                        // of the game
	std::optional<float> framesPerSecond;   // not known for a single picture
	render::Settings settings;
	render::Extent extent;                  // what the settings came to on the device
	std::uint32_t samples = 1;
	std::optional<render::Fog> fog;
	std::vector<sim::Standing> objectives;  // of the mission, in its order
	bool over = false;                      // it has ended well
};

[[nodiscard]] std::vector<std::string> describe(const Facts &facts);

// Triangles in clip coordinates, for a batch with Material::flat and Blend::Mix.
struct Flat {
	std::vector<render::Vertex> vertices;
	std::vector<std::uint32_t> indices;
};

// Lines of text on a dark panel at the top left, in pixels of the PSP's screen. Small letters are shown as capitals, and what
// there is no sign for as a box.
[[nodiscard]] Flat layOut(const std::vector<std::string> &lines);
// Which of them is there, if one is. A line goes as far as its letters.
[[nodiscard]] std::optional<std::size_t> lineAt(const std::vector<std::string> &lines, float x, float y);

// Black over everything. seconds: since it was told that the mission has failed. The end is all black.
[[nodiscard]] Flat darken(float seconds);

// The sign of a character, 7 rows of 5 bits, the highest bit on the left. Drawn for this overlay; it is not the game's font.
[[nodiscard]] std::array<std::uint8_t, 7> signOf(char character);

}  // namespace socom::apps
