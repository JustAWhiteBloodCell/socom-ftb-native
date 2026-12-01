#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "formats/node.h"
#include "formats/parts.h"

namespace socom::formats {

// A model in parts that hang from each other, as scenes bring along. docs/re/scenes.md
struct Assembly {
	struct Node {
		std::uint32_t hash = 0;
		std::optional<std::size_t> above;  // which it hangs from; none for the first
		node::Matrix place{};              // on that
		bool shown = false;
		std::vector<std::size_t> meshes;   // offsets
	};
	std::vector<Node> nodes;  // each after what it hangs from; at least one
};

// The scene nodes of an ASST entry that hang together, one assembly for each that hangs from nothing. Nothing that has no mesh.
// parts must be the result of parsing entry.
[[nodiscard]] std::expected<std::vector<Assembly>, Error> parseAssemblies(std::span<const std::byte> entry, const std::vector<Part> &parts);

}  // namespace socom::formats
