#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <span>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// Where a mission's script puts someone.
struct Placing {
	std::array<float, 3> position{};
	float heading = 0;  // from +z to +x
};

// Looks through a ZANM entry (docs/re/gameplay-script.md) for where it puts the one with a name: the first script that has both a
// position and a rotation for them. docs/re/characters.md
[[nodiscard]] std::expected<std::optional<Placing>, Error> findPlacing(std::span<const std::byte> entry, std::uint32_t name,
                                                                       const std::function<bool(std::uint32_t, std::size_t)> &counts = {});

}  // namespace socom::formats
