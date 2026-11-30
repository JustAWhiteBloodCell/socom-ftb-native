#pragma once

#include <optional>
#include <string_view>

#include "formats/node.h"
#include "formats/parts.h"

namespace socom::formats {

// A node of an object of the second table, docs/re/ui-hud.md. Names are the CRC-32 of a text.
struct SceneNode {
	std::uint32_t name = 0;
	std::size_t parent = 0;   // an earlier one; the first is its own
	node::Matrix place{};     // in the object
	bool shown = false;       // as the disc has it
	std::vector<std::size_t> meshes;  // numbers of the entry's meshes
};

// The nodes of the object with a name, parents first. None if there is no such object. parts must be the result of parsing entry.
[[nodiscard]] std::expected<std::vector<SceneNode>, Error> parseScene(std::span<const std::byte> entry, const std::vector<Part> &parts, std::uint32_t name);

// The node at a path of names, which begins with one of the first one's children. None if there is no such.
[[nodiscard]] const SceneNode *findNode(const std::vector<SceneNode> &scene, std::span<const std::uint32_t> path);

// Who is called what on the screen, from an MSNv entry.
struct Callsign {
	std::uint32_t type = 0;  // of a character, by its name
	std::uint32_t text = 0;  // of the disc's table
};
[[nodiscard]] std::expected<std::vector<Callsign>, Error> parseCallsigns(std::span<const std::byte> entry);

}  // namespace socom::formats
