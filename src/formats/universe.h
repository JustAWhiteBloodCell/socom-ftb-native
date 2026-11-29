#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

struct Fog {
	std::array<float, 3> color{};  // 0 to 1
	float start = 0;               // distances from the camera, along its view
	float end = 1;
};

struct Light {
	std::array<float, 3> direction{};  // toward the light, as stored: not of length 1
	std::array<float, 3> color{};      // 0 to 1
};

// docs/re/lighting.md: how a level lights its characters.
struct Universe {
	std::array<Light, 2> lights;  // the stored third one was never seen in use
	std::array<float, 3> ambient{};
	std::optional<Fog> fog;  // a menu's entry can be without
};

// Parses a UNIV entry.
[[nodiscard]] std::expected<Universe, Error> parseUniverse(std::span<const std::byte> entry);

}  // namespace socom::formats
