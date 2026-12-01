#pragma once

#include <cstdint>
#include <expected>
#include <set>
#include <span>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// docs/re/actions.md: the hashes of the level nodes that an ACTN entry makes a mission start without. The mission
// may show some of them itself.
[[nodiscard]] std::expected<std::set<std::uint32_t>, Error> parseHiddenAtStart(std::span<const std::byte> entry);

// Something of the level that can be used, docs/re/gameplay-missions.md.
struct Usable {
	std::uint32_t node = 0, variable = 0;  // by the hashes of their names
	std::uint32_t how = 0;                 // a number; which are known is there
	float radius = 0, height = -1;         // how near one has to be, along the ground and up; -1: as may be
	std::uint32_t script = 0;  // that using it starts
	bool satchel = false;      // whether that takes one
	std::uint32_t text = 0;    // that tells what is done, by its hash, or 0
	std::uint32_t seen = 0;    // the node that one sees of it, most often the same, or 0
	std::uint32_t sides = 0xFFFFFFFF;  // who can use it: those with one of these bits in the side they are on
	bool operator==(const Usable &) const = default;
};
// Those of an ACTN entry that have a node and a variable.
[[nodiscard]] std::expected<std::vector<Usable>, Error> parseUsables(std::span<const std::byte> entry);

}  // namespace socom::formats
