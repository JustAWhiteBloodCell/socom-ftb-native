#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dsl/scripts.h"

// An AIMm entry (a mission's maps: their regions, places, routes and lines) as parts that can be written anew, and as source.
// The layout is docs/re/gameplay-ai.md and ui-hud.md, with what docs/design/mission-dsl.md, section 3, adds.
namespace socom::dsl {

// A vector of words; for routes and lines, items of words that each hold a vector of points.
struct AimmVector {
	std::vector<std::uint32_t> words;  // with the vectors of items as zeros
	std::vector<std::vector<std::uint32_t>> inner;  // those of the items, if they have any
	bool operator==(const AimmVector &) const = default;
};

struct AimmMap {
	std::vector<std::uint32_t> words;  // its record, with its vectors as zeros
	std::map<std::uint32_t, AimmVector> vectors;
	bool operator==(const AimmMap &) const = default;
};

struct Aimm {
	std::vector<std::uint32_t> head;  // 18 words, with what is worked out as zeros
	std::map<std::uint32_t, AimmVector> headVectors;
	std::optional<std::uint32_t> treeAt;  // where the tree is, which stays there
	std::vector<std::byte> tree;
	AimmVector list;                      // the vector of the list of maps
	std::vector<AimmMap> maps;
	bool operator==(const Aimm &) const = default;
};

[[nodiscard]] std::expected<Aimm, std::string> readAimm(std::span<const std::byte> entry);
// Fails if the tree would have to move.
[[nodiscard]] std::expected<std::vector<std::byte>, std::string> writeAimm(const Aimm &aimm);

// The names of the regions of its maps (docs/re/gameplay-ai.md: 12 letters at 10 of a region's record), by their numbers: those that
// are names no other region has.
[[nodiscard]] std::map<std::uint32_t, std::string> regionNames(const Aimm &aimm);

[[nodiscard]] std::string decompileAimm(const Aimm &aimm, const std::string &game, const std::string &base, const Pin &pin);
[[nodiscard]] std::optional<Aimm> compileAimm(const Mission &mission, Messages &messages);

}  // namespace socom::dsl
