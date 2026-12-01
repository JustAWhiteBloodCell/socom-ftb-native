#pragma once

#include <expected>
#include <optional>
#include <span>
#include <string>

#include "sim/simulation.h"

namespace socom::sim {

// A saved state says which game and level it is of. Any change to what is saved needs a new version.
inline constexpr std::uint32_t kSaveVersion = 48;

struct Origin {
	std::string disc;   // its ID
	std::string level;  // of levelOf
	// SHA-256 of what is in place of the disc's files. Zeros for nothing.
	std::array<std::uint8_t, 32> overrides{};
	// What to call that in a message. Nothing for the disc alone. What counts is the other.
	std::string sets{};
};

// What a state is of: a level's file, what the mission is made up by if it is, and what the player takes if that is not the mission's.
// A state has the rounds of weapons and not which weapons they are, so it is only for the same ones.
[[nodiscard]] std::string levelOf(const std::string &file, std::optional<std::uint64_t> madeUpBy, std::span<const std::uint32_t> items);

[[nodiscard]] std::vector<std::byte> save(const State &state, const Origin &origin);

// The state, if it is of this version and origin, whole and sensible. Otherwise why not.
[[nodiscard]] std::expected<State, std::string> load(std::span<const std::byte> bytes, const Origin &origin);

}  // namespace socom::sim
