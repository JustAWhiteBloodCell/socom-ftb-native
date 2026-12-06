#pragma once

#include <array>
#include <optional>

#include "formats/parts.h"

namespace socom::formats {

struct SkeletonNode {
	std::uint32_t hash = 0;
	std::size_t parent = 0;             // index of a node before it; 0 for the first
	std::array<float, 16> rest{};       // relative to the parent, rows of four, position last
	std::optional<std::uint8_t> bone;   // the number a mesh's bone bytes call it by, if it has one
};

// docs/re/skeletons.md: the first node carries the mesh, the second is the root, and the others are the bones. A mesh's
// bone byte names the node with that number: on the second disc always node byte + 2, on the first not always.
struct Skeleton {
	std::vector<SkeletonNode> nodes;
};

// The skeleton of a mesh, given by its offset. Nothing if no second-table object has it as a child's mesh. parts must be
// the result of parsing entry.
[[nodiscard]] std::expected<std::optional<Skeleton>, Error> findSkeleton(std::span<const std::byte> entry, const std::vector<Part> &parts,
																		  std::size_t mesh);

}  // namespace socom::formats
