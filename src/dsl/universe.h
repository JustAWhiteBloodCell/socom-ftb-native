#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dsl/scripts.h"

// A UNIV entry's lights, ambient color and fog as source, laid over the entry of the base, whose other words nobody knows.
// docs/re/lighting.md and fog.md; docs/design/mission-dsl.md, section 1 (Place).
namespace socom::dsl {

// light N toward (X, Y, Z) color (R, G, B) for three lights, ambient (R, G, B), and fog from START to END color (R, G, B) far FAR.
[[nodiscard]] std::expected<std::string, std::string> decompileUniverse(std::span<const std::byte> entry, const std::string &game, const std::string &base, const Pin &pin);

// The base's entry with what the source says put in. Nothing moves.
[[nodiscard]] std::optional<std::vector<std::byte>> compileUniverse(const Mission &mission, std::span<const std::byte> base, Messages &messages);

}  // namespace socom::dsl
