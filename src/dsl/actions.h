#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dsl/scripts.h"

// An ACTN entry (what can be used, and which nodes start hidden) as words that can be written anew, and as source. The layout is
// docs/re/actions.md: a head of 14 bytes, a list of the places of the records, and records of 100 bytes in order to the end.
namespace socom::dsl {

struct Actions {
	std::uint32_t head = 0;  // the word at 10, unknown
	std::vector<std::vector<std::uint32_t>> records;  // 25 words each
	bool operator==(const Actions &) const = default;
};

[[nodiscard]] std::expected<Actions, std::string> readActions(std::span<const std::byte> entry);
[[nodiscard]] std::vector<std::byte> writeActions(const Actions &actions);

// head [WORD], then action [25 words] for each record.
[[nodiscard]] std::string decompileActions(const Actions &actions, const std::string &game, const std::string &base, const Pin &pin);
[[nodiscard]] std::optional<Actions> compileActions(const Mission &mission, Messages &messages);

}  // namespace socom::dsl
