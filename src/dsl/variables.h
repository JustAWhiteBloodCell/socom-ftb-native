#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dsl/scripts.h"

// Starting values of variables (VALV) as source, and back. A record is 8 bytes: the hash of the variable, and a value in the low
// 24 bits under a tag (docs/re/gameplay-script.md, Variables). docs/design/mission-dsl.md, section 2.
namespace socom::dsl {

// The tag that most records have, which the source leaves out.
inline constexpr std::uint8_t kUsualTag = 0x09;

// variable NAME = VALUE [tag T], in the entry's order; a variable that comes again is `variable NAME again = VALUE`.
[[nodiscard]] std::string decompileVariables(std::span<const std::byte> entry, const std::string &game, const std::string &base, const Pin &pin,
											 const std::map<std::uint32_t, std::string> &known = {});

// The entry that a source says, or nothing when what is wrong has gone to messages.
[[nodiscard]] std::optional<std::vector<std::byte>> compileVariables(const Mission &mission, Messages &messages);

}  // namespace socom::dsl
