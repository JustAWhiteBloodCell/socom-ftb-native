#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace socom::formats {

// The hash that the game's files have in a name's place: its CRC-32.
[[nodiscard]] std::uint32_t nameHash(std::string_view name);

// Names by their hash.
using Names = std::map<std::uint32_t, std::string>;

// Reads one name a line. Leaves out lines that no name can be: empty, longer than 64, or not of plain visible characters.
[[nodiscard]] Names parseNames(std::string_view text);

}  // namespace socom::formats
