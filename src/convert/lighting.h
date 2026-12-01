#pragma once

#include <array>
#include <cstdint>

#include "formats/universe.h"

namespace socom::convert {

// The parts of what the PSP's lighting adds up, in its numbers: the light without a direction, and each light's color, of which 1024th parts
// are added for as much as a normal faces it. Of every part the fraction is dropped.
struct LightTerms {
	std::array<int, 3> ambient{};
	struct Light {
		std::array<float, 3> direction{}, color{};
	};
	std::array<Light, 2> lights;
};
[[nodiscard]] LightTerms lightTerms(const formats::Universe &universe, const std::array<std::uint8_t, 4> &material, float brightness);

// What the PSP's lighting makes of a vertex: ambient light times the material, plus each light's color times the
// brightness for how much the normal faces it. The normal need not be of length 1. Red, green, blue.
[[nodiscard]] std::array<std::uint8_t, 3> light(const formats::Universe &universe, const std::array<float, 3> &normal,
												const std::array<std::uint8_t, 4> &material, float brightness);

}  // namespace socom::convert
