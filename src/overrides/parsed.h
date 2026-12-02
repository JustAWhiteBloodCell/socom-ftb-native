#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>

// Whether the engine's readers take an entry of a ZDB that a set has. docs/design/overrides.md, section 5.
namespace socom::overrides {

// Whether the engine reads entries of this type of four characters.
[[nodiscard]] bool parsable(std::string_view type);

// What the readers of its type find wrong with an entry, if anything. Nothing for a type that no reader takes.
[[nodiscard]] std::expected<void, std::string> parse(std::string_view type, std::span<const std::byte> data);

}  // namespace socom::overrides
