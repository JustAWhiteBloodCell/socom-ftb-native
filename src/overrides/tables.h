#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <span>
#include <string>
#include <vector>

// Entries that many own, written as a directory of one file per key: texts (LOCZ) and starting values (VALV).
// docs/design/overrides.md, section 2, Entries inside entries.
namespace socom::overrides {

// Whether entries of this type are tables that a directory can add to.
[[nodiscard]] bool isTable(std::string_view type);

// The key of a file in such a directory: its name is eight hexadecimal digits, the hash, and .txt.
[[nodiscard]] std::expected<std::uint32_t, std::string> tableKey(std::string_view file);

// An entry with the keys put in: a text, or a value as `VALUE` or `VALUE tag T` (as the mission language writes it). Others stay;
// replaced ones keep their place, new ones follow. The entry and each value are hostile input.
[[nodiscard]] std::expected<std::vector<std::byte>, std::string> putKeys(std::string_view type, std::span<const std::byte> entry,
																		  const std::map<std::uint32_t, std::string> &keys);

}  // namespace socom::overrides
