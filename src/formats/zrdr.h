#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

// A ZRDR entry, settings and definitions as a tree (docs/re/gameplay-zrdr.md), read as it is. dsl writes it anew and as source.
namespace socom::formats {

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

// What is wrong is said in words, for the caller to put in its own error.
[[nodiscard]] std::expected<Zrdr, std::string> readZrdr(std::span<const std::byte> entry);

}  // namespace socom::formats
