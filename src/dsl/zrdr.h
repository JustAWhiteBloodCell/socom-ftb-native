#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dsl/scripts.h"

// A ZRDR entry (settings and definitions as a tree) as parts that can be written anew, and as source. The layout is
// docs/re/gameplay-zrdr.md; the order the writer keeps is what tools/re/check_dsl_zrdr.py finds on the disc.
namespace socom::dsl {

struct ZrdrNode {
	enum class Kind : std::uint8_t { Integer = 1, Float = 2, String = 3, List = 4 };
	std::uint16_t type = 4;    // the kind in the low bits, with its flags
	std::uint32_t value = 0;   // of an integer or a float
	std::uint32_t string = 0;  // of a string: its place in the table
	std::vector<ZrdrNode> children;
	bool operator==(const ZrdrNode &) const = default;

	[[nodiscard]] Kind kind() const { return static_cast<Kind>(type & 0x7F); }
};

struct Zrdr {
	std::vector<std::uint32_t> head;  // words 2 to 15, with 4 and 5 (the place of the strings) as zeros
	std::vector<std::string> strings;  // in their order
	ZrdrNode top;
	bool operator==(const Zrdr &) const = default;
};

[[nodiscard]] std::expected<Zrdr, std::string> readZrdr(std::span<const std::byte> entry);
[[nodiscard]] std::vector<std::byte> writeZrdr(const Zrdr &zrdr);

// The tree as source: a line for each node, a text in quotes, a whole number, a number with a point, or { } for a list; strings
// that no node names are `comment "..."` where they come in the order of the strings, which is that of their first use.
[[nodiscard]] std::string decompileZrdr(const Zrdr &zrdr, const std::string &game, const std::string &base, const Pin &pin);
[[nodiscard]] std::optional<Zrdr> compileZrdr(const Mission &mission, Messages &messages);

}  // namespace socom::dsl
