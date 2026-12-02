#pragma once

#include <array>
#include <set>

#include "formats/parts.h"

namespace socom::formats {

// docs/re/gameplay-collision.md: what a level is made of for things that move in it.
struct CollisionPolygon {
	std::vector<std::array<float, 3>> corners;  // 3 to 8, in the world
	std::uint32_t material = 0;
	std::uint32_t below = 0;  // which of the nodes that were asked for it is of, or is below, by its hash; 0 is none
	std::uint8_t ambience = 0;  // the record of the ambient palette that plays over it, or 0. docs/re/sound-list.md
};

// Reads the polygons of a level's nodes, those of nodes that stand for another one included. None if no part has a
// world. parts must be the result of parsing entry. Nodes with a hash in hide, and what is below them, are left out, but for those in apart.
[[nodiscard]] std::expected<std::vector<CollisionPolygon>, Error> parseCollision(std::span<const std::byte> entry, const std::vector<Part> &parts,
																				 const std::set<std::uint32_t> &hide = {}, const std::set<std::uint32_t> &apart = {});

}  // namespace socom::formats
