#pragma once

#include <cstdint>
#include <expected>
#include <set>
#include <span>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// docs/re/actions.md: the hashes of the level nodes that an ACTN entry makes a mission start without. The mission
// may show some of them itself.
[[nodiscard]] std::expected<std::set<std::uint32_t>, Error> parseHiddenAtStart(std::span<const std::byte> entry);

}  // namespace socom::formats
