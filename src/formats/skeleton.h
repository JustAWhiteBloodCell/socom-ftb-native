#pragma once

#include <array>
#include <optional>

#include "formats/parts.h"

namespace socom::formats {

struct SkeletonNode {
	std::uint32_t hash = 0;
	std::size_t parent = 0;             // index of a node before it; 0 for the first
	std::array<float, 16> rest{};       // relative to the parent, rows of four, position last
};

// docs/re/skeletons.md: the first node carries the mesh, the second is the root, and the others are the bones, so that
// bone i of a mesh is node i + 2.
struct Skeleton {
	std::vector<SkeletonNode> nodes;
};

// The skeleton of a mesh, given by its offset. Nothing if no second-table object has it as a child's mesh. parts must be
// the result of parsing entry.
[[nodiscard]] std::expected<std::optional<Skeleton>, Error> findSkeleton(std::span<const std::byte> entry, const std::vector<Part> &parts,
																		  std::size_t mesh);

}  // namespace socom::formats
