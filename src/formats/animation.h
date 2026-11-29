#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// docs/re/animations.md
struct Track {
	std::uint32_t bone = 0;                        // hash of a node
	std::vector<std::array<float, 3>> positions;   // one, or one for each frame
	std::vector<std::array<float, 4>> rotations;   // x, y, z, w; the same
};

struct Clip {
	std::uint32_t hash = 0;    // of its name
	std::uint32_t number = 0;  // what animation sets call it by
	std::size_t frames = 0;
	float seconds = 0;
	std::vector<Track> tracks;
};

// Parses a BONE entry. Leaves out its empty clips.
[[nodiscard]] std::expected<std::vector<Clip>, Error> parseAnimations(std::span<const std::byte> entry);

}  // namespace socom::formats
