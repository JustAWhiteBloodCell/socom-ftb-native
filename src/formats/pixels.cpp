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

// One pixel of a DXT1 image: blocks of 4x4 pixels, row after row of blocks. The PSP stores the sixteen 2-bit
// choices before the two colors, which have red in the high bits, unlike its own 565.
Color dxt1(const Texture &t, std::span<const std::byte> image, std::size_t x, std::size_t y) {
	const std::size_t at = y / 4 * (t.rowBytes * 4) + x / 4 * 8;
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
	if (t.swizzled && t.format == PixelFormat::Dxt1) {
		return std::unexpected(Error{ErrorCode::Unsupported, "pixels: a swizzled DXT1 image"});
	}
	if (t.format == PixelFormat::Dxt1 && t.height % 4 != 0) {
		return std::unexpected(Error{ErrorCode::Unsupported, "pixels: part of a DXT1 block"});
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
			case PixelFormat::Dxt1: color = dxt1(t, image, x, y); break;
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
