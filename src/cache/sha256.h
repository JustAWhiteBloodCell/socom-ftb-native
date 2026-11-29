#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace socom::cache {

using Digest = std::array<std::uint8_t, 32>;

// FIPS 180-4.
[[nodiscard]] Digest sha256(std::span<const std::byte> data);
[[nodiscard]] std::string toHex(const Digest &digest);

}  // namespace socom::cache
