#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

// A ZANM entry as parts that can be written anew: what the mission language reads scripts from and writes them to.
// The layout is docs/re/gameplay-script.md; what is not known is kept as it is.
namespace socom::dsl {

struct ZanmError {
	std::string what;
};

// A command: its number, the flags of its length word, its words before any conditions, and the conditions, which are commands too.
struct Command {
	std::uint16_t number = 0;
	std::uint8_t flags = 0;
	std::vector<std::uint32_t> words;
	std::optional<std::vector<Command>> conditions;
	bool operator==(const Command &) const = default;
};

struct Block {
	std::array<std::uint32_t, 7> head{};  // its header; word 0 the symbol of its name, 4 how it starts, C its length (worked out)
	std::vector<Command> commands;
	bool operator==(const Block &) const = default;
};

struct Script {
	std::vector<std::byte> record;       // 70 or 88 bytes; the places in it are worked out
	std::vector<std::uint16_t> symbols;  // numbers in the entry's list
	std::vector<std::byte> lists;        // between its symbols and its code, kept
	std::map<std::uint32_t, std::uint32_t> places;  // fields of the record that point into those: from the start of its symbols
	std::optional<std::uint32_t> inner;  // of a record of 88: where 34 points, from the record
	bool coded = true;                   // two have no code
	std::vector<Block> blocks;
	std::vector<std::byte> after;        // after its code, up to the next
	bool operator==(const Script &) const = default;
};

struct Zanm {
	std::vector<std::byte> header;  // up to the symbols, or to where they would be
	bool listed = true;             // has a list of symbols
	std::vector<std::uint32_t> symbols;
	std::vector<std::byte> middle;  // between the symbols and the list of scripts; the places of its tracks from its own start
	std::array<std::uint32_t, 2> middlePlaces{};  // words 28 and 2C, from the end of the symbols
	std::vector<std::byte> gap;     // between the list of scripts and the first
	std::optional<std::uint32_t> firstAfterHeader;  // without scripts, word 48 from the end of the header
	std::vector<Script> scripts;
	std::optional<std::vector<std::byte>> tail;  // of the longer form
	bool operator==(const Zanm &) const = default;
};

// Reads an entry, or says what does not fit.
[[nodiscard]] std::expected<Zanm, ZanmError> readZanm(std::span<const std::byte> entry);

// Writes it anew, with every place, length, count, IF depth and WHILE jump worked out.
[[nodiscard]] std::vector<std::byte> writeZanm(const Zanm &zanm);

// Command numbers that hold conditions, and where they begin, in bytes from the command.
[[nodiscard]] std::optional<std::size_t> conditionsAt(std::uint16_t number);

}  // namespace socom::dsl
