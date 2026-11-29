#include "formats/pixels.h"

#include <array>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

// Swizzled images are stored in blocks of 16 bytes by 8 rows, block after block from left to right.
constexpr std::size_t kBlockBytes = 16;
constexpr std::size_t kBlockRows = 8;

// Widens an n-bit value so that the largest becomes 255.
std::uint8_t widen(std::uint32_t value, unsigned bits) {
	value &= (1u << bits) - 1;
	switch (bits) {
	case 1: return value != 0 ? 255 : 0;
	case 4: return static_cast<std::uint8_t>(value * 17);
	case 5: return static_cast<std::uint8_t>(value << 3 | value >> 2);
	default: return static_cast<std::uint8_t>(value << 2 | value >> 4);  // 6
	}
}

// The position of a byte of a row in the stored image.
std::size_t position(const Texture &t, std::size_t x, std::size_t y) {
	if (!t.swizzled) {
		return y * t.rowBytes + x;
	}
	const std::size_t block = y / kBlockRows * (t.rowBytes / kBlockBytes) + x / kBlockBytes;
	return block * kBlockBytes * kBlockRows + y % kBlockRows * kBlockBytes + x % kBlockBytes;
}

bool inBlocks(PixelFormat format) {
	return format == PixelFormat::Dxt1 || format == PixelFormat::Dxt3 || format == PixelFormat::Dxt5;
}

// The colors of a block of 4x4 pixels. The PSP stores the sixteen 2-bit
// choices before the two colors, which have red in the high bits, unlike its own 565.
Color blockColor(std::span<const std::byte> image, std::size_t at, std::size_t x, std::size_t y) {
	const std::uint32_t choice = std::to_integer<std::uint32_t>(image[at + y % 4]) >> (x % 4 * 2) & 3;
	const std::uint32_t both = le32(image, at + 4);
	const std::uint32_t first = both & 0xFFFF, second = both >> 16;
	// Not widened: the largest value stays below 255.
	const auto expand = [](std::uint32_t c) {
		return Color{static_cast<std::uint8_t>(c >> 11 << 3), static_cast<std::uint8_t>((c >> 5 & 63) << 2),
					 static_cast<std::uint8_t>((c & 31) << 3), 255};
	};
	const Color a = expand(first), b = expand(second);
	if (choice < 2) {
		return choice == 0 ? a : b;
	}
	// The rule of DXT1, which PPSSPP uses for the others' colors too.
	if (first <= second && choice == 3) {
		return {0, 0, 0, 0};
	}
	const unsigned parts = first > second ? 3 : 2;
	const unsigned ofB = choice - 1;  // with two parts, only choice 2 gets here
	Color mixed{0, 0, 0, 255};
	for (std::size_t i = 0; i < 3; ++i) {
		mixed[i] = static_cast<std::uint8_t>((a[i] * (parts - ofB) + b[i] * ofB) / parts);
	}
	return mixed;
}

// One pixel of an image in blocks, row after row of blocks. After the colors, DXT3 has 4 bits of alpha for each pixel, and
// DXT5 sixteen 3-bit choices and the two alphas they are between.
Color blockPixel(const Texture &t, std::span<const std::byte> image, std::size_t x, std::size_t y) {
	const std::size_t size = t.format == PixelFormat::Dxt1 ? 8 : 16;
	const std::size_t at = y / 4 * (t.rowBytes * 4) + x / 4 * size;
	Color color = blockColor(image, at, x, y);
	const std::size_t index = y % 4 * 4 + x % 4;
	const auto byteAt = [&](std::size_t i) { return std::to_integer<unsigned>(image[at + 8 + i]); };
	if (t.format == PixelFormat::Dxt3) {
		// Not widened to 255, like the colors.
		color[3] = static_cast<std::uint8_t>((byteAt(index / 2) >> (index % 2 * 4) & 15) << 4);
	} else if (t.format == PixelFormat::Dxt5) {
		const std::uint64_t choices = le32(image, at + 8) | std::uint64_t{byteAt(4)} << 32 | std::uint64_t{byteAt(5)} << 40;
		const auto choice = static_cast<unsigned>(choices >> (index * 3) & 7);
		const unsigned a = byteAt(6), b = byteAt(7);
		unsigned alpha = choice == 0 ? a : b;
		if (choice > 1) {
			alpha = a > b		 ? (a * (8 - choice) + b * (choice - 1)) / 7
					: choice < 6 ? (a * (6 - choice) + b * (choice - 1)) / 5
					: choice == 6 ? 0
								  : 255;
		}
		color[3] = static_cast<std::uint8_t>(alpha);
	}
	return color;
}

}  // namespace

Color unpackColor(std::span<const std::byte> bytes, std::size_t at, PaletteFormat format) {
	if (format == PaletteFormat::Rgba8888) {
		const std::uint32_t c = le32(bytes, at);
		return {static_cast<std::uint8_t>(c), static_cast<std::uint8_t>(c >> 8), static_cast<std::uint8_t>(c >> 16),
				static_cast<std::uint8_t>(c >> 24)};
	}
	const std::uint32_t c = std::to_integer<std::uint32_t>(bytes[at]) | std::to_integer<std::uint32_t>(bytes[at + 1]) << 8;
	switch (format) {
	case PaletteFormat::Rgb565: return {widen(c, 5), widen(c >> 5, 6), widen(c >> 11, 5), 255};
	case PaletteFormat::Rgba5551: return {widen(c, 5), widen(c >> 5, 5), widen(c >> 10, 5), widen(c >> 15, 1)};
	default: return {widen(c, 4), widen(c >> 4, 4), widen(c >> 8, 4), widen(c >> 12, 4)};  // 4444
	}
}

std::expected<std::vector<std::uint8_t>, Error> decodePixels(const Texture &t, std::span<const std::byte> record) {
	if (t.swizzled && inBlocks(t.format)) {
		return std::unexpected(Error{ErrorCode::Unsupported, "pixels: a swizzled image in DXT blocks"});
	}
	if (inBlocks(t.format) && t.height % 4 != 0) {
		return std::unexpected(Error{ErrorCode::Unsupported, "pixels: part of a DXT block"});
	}
	if (t.swizzled && t.height % kBlockRows != 0) {
		return std::unexpected(Error{ErrorCode::Unsupported, "pixels: part of a swizzle block"});
	}
	if (t.image > record.size() || t.imageBytes > record.size() - t.image || t.palette > record.size() ||
		t.paletteBytes > record.size() - t.palette) {
		return std::unexpected(Error{ErrorCode::Corrupt, "pixels: not this texture's record"});
	}
	const auto image = record.subspan(t.image, t.imageBytes);
	const auto palette = record.subspan(t.palette, t.paletteBytes);
	const std::size_t colorBytes = t.paletteFormat == PaletteFormat::Rgba8888 ? 4 : 2;

	std::vector<std::uint8_t> out;
	out.reserve(std::size_t{t.width} * t.height * 4);
	for (std::size_t y = 0; y < t.height; ++y) {
		for (std::size_t x = 0; x < t.width; ++x) {
			Color color{};
			switch (t.format) {
			case PixelFormat::Index4: {
				// The low half of a byte is the left pixel.
				const auto pair = std::to_integer<std::size_t>(image[position(t, x / 2, y)]);
				color = unpackColor(palette, (pair >> (x % 2 * 4) & 15) * colorBytes, t.paletteFormat);
				break;
			}
			case PixelFormat::Index8:
				color = unpackColor(palette, std::to_integer<std::size_t>(image[position(t, x, y)]) * colorBytes, t.paletteFormat);
				break;
			case PixelFormat::Dxt1:
			case PixelFormat::Dxt3:
			case PixelFormat::Dxt5: color = blockPixel(t, image, x, y); break;
			case PixelFormat::Rgba8888: color = unpackColor(image, position(t, x * 4, y), PaletteFormat::Rgba8888); break;
			// A pixel never crosses a swizzle block. These three have the numbers of the color formats.
			default: color = unpackColor(image, position(t, x * 2, y), static_cast<PaletteFormat>(t.format)); break;
			}
			out.insert(out.end(), color.begin(), color.end());
		}
	}
	return out;
}

}  // namespace socom::formats
