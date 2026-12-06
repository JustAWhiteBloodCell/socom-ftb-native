#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dsl/scripts.h"

// An MSNd entry (a mission's objectives, tasks, areas, groups, line-ups and kinds) as parts that can be written anew, and as
// source. The layout is docs/re/gameplay-missions.md with what docs/design/mission-dsl.md, section 3, adds.
namespace socom::dsl {

struct MsndVector {
	std::vector<std::uint32_t> words;                          // of one that holds words
	std::optional<std::vector<std::vector<std::uint32_t>>> inner;  // of one that holds vectors: theirs
	bool operator==(const MsndVector &) const = default;
};

struct MsndRecord {
	std::vector<std::uint32_t> words;  // with its vectors as zeros, which are worked out
	std::map<std::uint32_t, MsndVector> vectors;  // by their place in it
	bool operator==(const MsndRecord &) const = default;
};

struct Msnd {
	std::array<std::uint32_t, 7> head{};
	std::uint32_t afterTable = 0;
	std::array<std::vector<MsndRecord>, 7> sections;
	bool operator==(const Msnd &) const = default;
};

// base: where the entry begins in what its places count from, as in the list of missions (MINl), which holds whole ones.
[[nodiscard]] std::expected<Msnd, std::string> readMsnd(std::span<const std::byte> entry, std::uint32_t base = 0);
[[nodiscard]] std::vector<std::byte> writeMsnd(const Msnd &msnd, std::uint32_t base = 0);

// Every word of it as source: objectives { objective { words [...] needs [[...]] } }, section 0 { record { words [...] at 0x30 [...] } },
// and back. Known fields of objectives, tasks, areas and groups are lines by name, with _ in their place among the words, and known
// vectors have a name; hashes are names where known holds them.
// regions: the names of the regions of the maps beside it (regionNames), which a task's regions say as texts, "yard", where they have one.
[[nodiscard]] std::string decompileMsnd(const Msnd &msnd, const std::string &game, const std::string &base, const Pin &pin, const std::map<std::uint32_t, std::string> &known = {},
										const std::map<std::uint32_t, std::string> &regions = {});
[[nodiscard]] std::optional<Msnd> compileMsnd(const Mission &mission, Messages &messages, const std::map<std::uint32_t, std::string> &regions = {});

// The hashes of its named fields that are names: what the names tool looks for.
[[nodiscard]] std::vector<std::uint32_t> hashesOf(const Msnd &msnd);

}  // namespace socom::dsl
