#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <span>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// The PSP's numbers for texture formats.
enum class PixelFormat : std::uint8_t { Rgb565 = 0, Rgba5551 = 1, Rgba4444 = 2, Rgba8888 = 3, Index4 = 4, Index8 = 5, Dxt1 = 8, Dxt3 = 9, Dxt5 = 10 };
enum class PaletteFormat : std::uint8_t { Rgb565 = 0, Rgba5551 = 1, Rgba4444 = 2, Rgba8888 = 3 };

// docs/re/textures.md, Fireteam Bravo 2 layout. Offsets are from the start of the record.
struct Texture {
	std::uint32_t hash = 0;
	PixelFormat format = PixelFormat::Rgb565;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::size_t image = 0;
	std::size_t rowBytes = 0;  // including padding; of a row of pixels, also where they are stored in blocks
	std::size_t imageBytes = 0;  // of the image itself, the first level
	std::uint8_t levels = 0;     // further mipmap levels after it, each half as wide and high (docs/re/ftb1.md); FTB2 has none
	bool swizzled = false;
	std::uint8_t blend = 0;  // the game's number for the mode
	bool translucent = false;   // some of it can be seen through, by the game's own flag or its blend mode
	std::array<bool, 2> clamped{};  // u and v: clamp instead of repeat
	PaletteFormat paletteFormat = PaletteFormat::Rgb565;
	std::size_t palette = 0;
	std::size_t paletteBytes = 0;  // 0 if there is no palette
};

// Parses one record, which must be the whole span. Decodes no pixels.
[[nodiscard]] std::expected<Texture, Error> parseTexture(std::span<const std::byte> record);

}  // namespace socom::formats
