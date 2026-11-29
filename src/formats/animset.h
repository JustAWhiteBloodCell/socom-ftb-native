#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <span>
#include <utility>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// What an action plays. docs/re/animsets.md
struct AnimationSet {
	struct Choice {
		std::uint32_t clip = 0;  // its number
		float weight = 0;
	};
	struct Style {
		std::uint32_t number = 0;
		std::vector<Choice> choices;  // at least one
	};
	struct Record {
		std::uint32_t clip = 0;     // its number
		std::vector<Style> styles;  // may be none
	};

	std::vector<std::uint32_t> kinds;               // hashes
	std::map<std::uint32_t, std::uint32_t> actions;  // numbers by hash
	std::map<std::uint32_t, std::uint32_t> styles;   // numbers by hash
	std::vector<Record> records;
	std::map<std::pair<std::uint32_t, std::uint32_t>, std::size_t> uses;  // places in records by kind and number of an action

	// What a kind (its place in kinds) plays for an action (its hash), or null.
	[[nodiscard]] const Record *find(std::uint32_t kind, std::uint32_t action) const;
	// What a record plays in a style (its hash). In one that it does not have, its first style: that is style 0 in the
	// game's own file. Without styles, its clip alone.
	[[nodiscard]] std::vector<Choice> choices(const Record &record, std::uint32_t style) const;
};

// The clip for a roll from 0 to 1, by weight. choices is not empty.
[[nodiscard]] std::uint32_t pick(std::span<const AnimationSet::Choice> choices, float roll);

// Parses an ANMS entry.
[[nodiscard]] std::expected<AnimationSet, Error> parseAnimationSet(std::span<const std::byte> entry);

}  // namespace socom::formats
