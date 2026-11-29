#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace socom::formats {

// Names by the hash the game's files have in their place: the CRC-32 of the name.
using Names = std::map<std::uint32_t, std::string>;

// Reads one name a line. Leaves out lines that no name can be: empty, longer than 64, or not of plain visible characters.
[[nodiscard]] Names parseNames(std::string_view text);

}  // namespace socom::formats
