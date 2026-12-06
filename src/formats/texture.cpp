#include "formats/texture.h"

#include <algorithm>
#include <bit>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x30;
// The PSP cannot address more.
constexpr std::uint32_t kMaxSide = 512;
constexpr std::size_t kPaletteUnit = 32;
constexpr std::size_t kRowUnit = 16;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "texture: " + what}; }
Error unsupported(const std::string &what) { return Error{ErrorCode::Unsupported, "texture: " + what}; }

std::size_t bitsPerPixel(std::uint32_t format) {
	switch (format) {
	case 0:
	case 1:
	case 2: return 16;
	case 3: return 32;
	case 4:
	case 8: return 4;
	case 5:
	case 9:
	case 10: return 8;
	default: return 0;
	}
}

std::size_t colorCount(std::uint32_t format) { return format == 4 ? 16 : format == 5 ? 256 : 0; }

}  // namespace

std::expected<Texture, Error> parseTexture(std::span<const std::byte> record) {
	if (record.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	if (le32(record, 0x0C) != kHeader) {
		return std::unexpected(unsupported("not the known layout"));
	}
	const std::uint32_t format = le32(record, 0x10);
	const std::size_t bits = bitsPerPixel(format);
	if (bits == 0) {
		return std::unexpected(unsupported("format " + std::to_string(format)));
	}
	Texture texture;
	texture.hash = le32(record, 0x08);
	texture.format = static_cast<PixelFormat>(format);
	texture.width = le32(record, 0x14) & 0xFFFF;
	texture.height = le32(record, 0x14) >> 16;
	if (!std::has_single_bit(texture.width) || !std::has_single_bit(texture.height) ||
		std::max(texture.width, texture.height) > kMaxSide) {
		return std::unexpected(corrupt("size"));
	}
	const auto byteAt = [&](std::size_t at) { return std::to_integer<std::uint32_t>(record[at]); };
	const std::size_t row = le32(record, 0x18) & 0xFFFF;
	// Rows of small block images are not padded where the interface stores them.
	const bool bare = format >= 8 && texture.width >= 8 && row == texture.width;
	if (!bare && row != std::max<std::size_t>(texture.width, kRowUnit * 8 / bits)) {
		return std::unexpected(corrupt("row width"));
	}
	texture.levels = static_cast<std::uint8_t>(byteAt(0x1A));
	if (texture.levels != 0 && bare) {
		return std::unexpected(unsupported("mipmaps of an image in blocks"));
	}
	if (texture.levels >= std::bit_width(std::min(texture.width, texture.height))) {
		return std::unexpected(corrupt("more mipmap levels than the size has"));
	}
	if (byteAt(0x26) > 1) {
		return std::unexpected(unsupported("pixel order"));
	}
	texture.swizzled = byteAt(0x26) == 1;
	texture.blend = static_cast<std::uint8_t>(byteAt(0x27));
	texture.translucent = (byteAt(0x2A) & 4) != 0 || texture.blend < 2;
	texture.clamped = {byteAt(0x28) == 1, byteAt(0x29) == 1};
	texture.image = kHeader;
	texture.rowBytes = bare ? row * bits / 8 : (texture.width * bits / 8 + kRowUnit - 1) / kRowUnit * kRowUnit;
	texture.imageBytes = texture.rowBytes * texture.height;

	// Further levels follow the image, their rows padded to 16 bytes as its are; the palette follows them all.
	std::size_t end = kHeader + texture.imageBytes;
	for (unsigned level = 1; level <= texture.levels; ++level) {
		end += (static_cast<std::size_t>(texture.width >> level) * bits / 8 + kRowUnit - 1) / kRowUnit * kRowUnit * (texture.height >> level);
	}
	const std::size_t colors = colorCount(format);
	if (le32(record, 0x1C) != (colors == 0 ? 0 : end)) {
		return std::unexpected(corrupt("palette position"));
	}
	if (colors != 0) {
		const std::uint32_t paletteFormat = le32(record, 0x20);
		if (paletteFormat > 3) {
			return std::unexpected(unsupported("palette format"));
		}
		texture.paletteFormat = static_cast<PaletteFormat>(paletteFormat);
		texture.palette = end;
		texture.paletteBytes = colors * (paletteFormat == 3 ? 4 : 2);
		if ((le32(record, 0x24) & 0xFF) * kPaletteUnit != texture.paletteBytes) {
			return std::unexpected(corrupt("palette size"));
		}
	}
	// Not just "fits": records are packed, so a wrong idea of the layout shows up here.
	if (end + texture.paletteBytes != record.size()) {
		return std::unexpected(corrupt("record size"));
	}
	return texture;
}

}  // namespace socom::formats
