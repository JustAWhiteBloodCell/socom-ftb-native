#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// Where a mission's script puts someone.
struct Placing {
	std::array<float, 3> position{};
	float heading = 0;  // from +z to +x
};

// Looks through a ZANM entry (docs/re/gameplay-script.md) for where it puts the one with a name: the first script that has both a
// position and a rotation for them. docs/re/characters.md
[[nodiscard]] std::expected<std::optional<Placing>, Error> findPlacing(std::span<const std::byte> entry, std::uint32_t name);

// Numbers of commands. docs/re/gameplay-script.md
namespace command {
inline constexpr std::uint32_t kIf = 0x04, kElseIf = 0x05, kElse = 0x06, kEndIf = 0x07, kRandom = 0x0C, kLoop = 0x10, kWait = 0x11, kWaitUntil = 0x12, kWhile = 0x2C, kEndWhile = 0x2D,
							   kExpression = 0x30, kBreak = 0x31, kCallScript = 0x32, kStopScript = 0x33, kInvalidate = 0x36, kCallBlock = 0x37, kVariable = 0x63, kDebug = 0x7E, kInState = 0x87, kParameter = 0x8E,
							   kInRegion = 0x92;
// Its number and its length in words, from its first word.
constexpr std::uint32_t number(std::uint32_t word) { return word & 0xFFFF; }
constexpr std::size_t length(std::uint32_t word) { return word >> 20; }
// Where the conditions begin that are inside of it, or 0 if it has none.
constexpr std::size_t conditions(std::uint32_t number) { return number == kIf || number == kElseIf || number == kWhile ? 2 : number == kWaitUntil ? 3 : 0; }
}  // namespace command

// A script of a ZANM entry. Commands follow each other in a block's words, and so do conditions in a command's; all of them are
// whole, and what is opened in a block is closed in it.
struct Script {
	struct Block {
		std::uint32_t symbol = 0;  // its name, a place in symbols
		bool called = false;       // waits for a call, rather than starting with its script
		std::vector<std::uint32_t> words;
	};
	std::uint32_t name = 0;
	bool automatic = false;  // starts with the mission, rather than when it is called
	std::vector<std::uint32_t> symbols;
	std::vector<Block> blocks;
};

[[nodiscard]] std::expected<std::vector<Script>, Error> parseScripts(std::span<const std::byte> entry);

// Parses a VALV entry: names of variables and the values they start with.
[[nodiscard]] std::expected<std::vector<std::pair<std::uint32_t, std::uint32_t>>, Error> parseVariables(std::span<const std::byte> entry);

}  // namespace socom::formats
