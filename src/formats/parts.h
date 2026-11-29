#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// docs/re/parts.md
struct ObjectRange {
	std::size_t offset = 0;  // from the start of the entry
	std::size_t size = 0;    // up to the next object, or to the end of the region
};

struct Part {
	std::uint32_t hash = 0;
	std::uint32_t kind = 0;               // word 04, meaning unknown
	std::vector<ObjectRange> textures;    // the third object table
	std::vector<ObjectRange> meshes;      // the first
	std::vector<ObjectRange> secondary;   // the second, contents unknown
};

// Parses an ASST or ISLE entry. Every returned range is inside the entry and at least 4 bytes long.
[[nodiscard]] std::expected<std::vector<Part>, Error> parseParts(std::span<const std::byte> entry);

}  // namespace socom::formats
