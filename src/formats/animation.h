#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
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
	float distance = 0;        // how far one turn of it carries a character; 0: it stays in place
	float fade = 0;            // how long changing to it takes, in seconds
	bool repeats = false;
	bool ofBlend = false;      // only played as part of one; its number is that of the first one
	std::vector<Track> tracks;
};

// What is played in place of a clip by speed.
struct Blend {
	struct Part {
		std::size_t clip = 0;  // its place
		float lowest = 0, highest = 0;  // speeds, units a second
	};
	std::uint32_t hash = 0;
	std::uint32_t number = 0;
	std::vector<Part> parts;  // one to three, by speed; each overlaps or touches the next
};

struct Animations {
	std::vector<Clip> clips;
	std::vector<Blend> blends;
};

// The place of the clip a number plays: the last with it, as the game's file bound last wins (animsets.md, "Clip numbers").
// A clip that is only part of a blend does not count.
[[nodiscard]] std::optional<std::size_t> clipOf(const Animations &animations, std::uint32_t number);

// The files of clips a single player mission binds, in the game's order of slots: the general one, then the single player one.
// Never the multiplayer or the vehicle one (animsets.md, "Clip numbers"). Paths as the disc has them.
[[nodiscard]] std::vector<std::string> boundClipFiles(std::span<const std::string> files);

// Parses a BONE entry. Leaves out its empty clips that have no blend.
[[nodiscard]] std::expected<Animations, Error> parseAnimations(std::span<const std::byte> entry);

}  // namespace socom::formats
