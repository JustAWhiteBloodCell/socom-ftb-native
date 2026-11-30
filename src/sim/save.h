#pragma once

#include <expected>
#include <string>

#include "sim/simulation.h"

namespace socom::sim {

// A saved state says which game and level it is of. Any change to what is saved needs a new version.
inline constexpr std::uint32_t kSaveVersion = 18;

struct Origin {
	std::string disc;   // its ID
	std::string level;  // its file
	bool operator==(const Origin &) const = default;
};

[[nodiscard]] std::vector<std::byte> save(const State &state, const Origin &origin);

// The state, if it is of this version and origin, whole and sensible. Otherwise why not.
[[nodiscard]] std::expected<State, std::string> load(std::span<const std::byte> bytes, const Origin &origin);

}  // namespace socom::sim
