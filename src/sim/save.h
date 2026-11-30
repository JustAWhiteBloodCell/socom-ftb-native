#pragma once

#include <expected>
#include <string>

#include "sim/simulation.h"

namespace socom::sim {

// A saved state says which game and level it is of. Any change to what is saved needs a new version.
inline constexpr std::uint32_t kSaveVersion = 22;

struct Origin {
	std::string disc;   // its ID
	std::string level;  // its file
	// SHA-256 of what is in place of the disc's files. Zeros for nothing.
	std::array<std::uint8_t, 32> overrides{};
	// What to call that in a message. Nothing for the disc alone. What counts is the other.
	std::string sets{};
};

[[nodiscard]] std::vector<std::byte> save(const State &state, const Origin &origin);

// The state, if it is of this version and origin, whole and sensible. Otherwise why not.
[[nodiscard]] std::expected<State, std::string> load(std::span<const std::byte> bytes, const Origin &origin);

}  // namespace socom::sim
