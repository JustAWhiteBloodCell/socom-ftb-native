#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dsl/msnd.h"

// The list of missions (MINl) as parts that can be written anew: a head, records of 38 bytes, and for those of a mission its
// intel and a whole MSNd whose places count from the start of the list. docs/re/ui-missions.md.
namespace socom::dsl {

struct MinlRecord {
	std::vector<std::uint32_t> words;       // 14, with where its intel and mission are, and how many, as zeros
	std::vector<std::uint32_t> intel;       // 4 words an item
	std::optional<Msnd> mission;
	bool operator==(const MinlRecord &) const = default;
};

struct Minl {
	std::vector<std::uint32_t> head;  // 8 words, with its vector as zeros
	std::vector<MinlRecord> records;
	bool operator==(const Minl &) const = default;
};

[[nodiscard]] std::expected<Minl, std::string> readMinl(std::span<const std::byte> entry);
[[nodiscard]] std::vector<std::byte> writeMinl(const Minl &minl);

// The hash that names a record: its word 0, the CRC-32 of a mission's name on the map for 14.
[[nodiscard]] inline std::uint32_t nameOf(const MinlRecord &record) { return record.words.empty() ? 0 : record.words[0]; }

}  // namespace socom::dsl
