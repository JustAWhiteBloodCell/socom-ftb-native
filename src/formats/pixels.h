#pragma once

#include <array>
#include <vector>

#include "formats/texture.h"

namespace socom::formats {

using Color = std::array<std::uint8_t, 4>;  // RGBA

// The color stored at an offset, which must leave room for it. Vertices and palettes use the same four formats.
[[nodiscard]] Color unpackColor(std::span<const std::byte> bytes, std::size_t at, PaletteFormat format);

// Decodes a record's image to RGBA, 4 bytes a pixel, rows from the top with no padding. texture must be the
// result of parsing record.
[[nodiscard]] std::expected<std::vector<std::uint8_t>, Error> decodePixels(const Texture &texture,
																		   std::span<const std::byte> record);

}  // namespace socom::formats
