#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dsl/scripts.h"

// A CHAR entry (who is in a mission: what they wear and carry) as parts that can be written anew, and as source. The layout is
// docs/re/characters.md, All of an entry, as tools/re/check_dsl_char.py confirms it.
namespace socom::dsl {

struct CharVector {
	std::vector<std::uint32_t> words;
	std::uint32_t room = 0;  // bytes of room beyond its end
	bool operator==(const CharVector &) const = default;
};

struct Character {
	std::vector<std::uint32_t> words;  // 4D4 bytes, with what is worked out as zeros
	std::map<std::uint32_t, CharVector> vectors;  // at 2C4, 2D8, 2EC, 300, 314, 32C, 340
	std::vector<std::vector<std::uint32_t>> items;  // the records of 14 bytes of the table at 4B8, their own place as zero
	std::uint32_t itemsRoom = 0;
	bool operator==(const Character &) const = default;
};

struct Characters {
	std::vector<std::uint32_t> head;  // 28 words, with what is worked out as zeros
	std::vector<Character> characters;
	std::vector<std::vector<std::uint32_t>> gear;     // 9 words each, their own place as zero
	std::vector<std::vector<std::uint32_t>> records;  // of the table at 4C, 4 words each
	std::vector<std::uint32_t> mounts;  // the mounts and the block after them
	std::vector<std::byte> tail;
	bool operator==(const Characters &) const = default;
};

[[nodiscard]] std::expected<Characters, std::string> readCharacters(std::span<const std::byte> entry);
[[nodiscard]] std::vector<std::byte> writeCharacters(const Characters &characters);

// The weapons of a character (300) are `carries [names]`; its other vectors `at 0x2D8 [words]`, with `room +N` where it has room beyond.
[[nodiscard]] std::string decompileCharacters(const Characters &characters, const std::string &game, const std::string &base, const Pin &pin,
											  const std::map<std::uint32_t, std::string> &known = {});
[[nodiscard]] std::optional<Characters> compileCharacters(const Mission &mission, Messages &messages);

// The hashes that characters carry: what the names tool looks for.
[[nodiscard]] std::vector<std::uint32_t> carriedOf(const Characters &characters);

}  // namespace socom::dsl
