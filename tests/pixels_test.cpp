#include <cstdio>
#include <random>
#include <string>

#include "formats/pixels.h"

using namespace socom::formats;
using Bytes = std::vector<std::byte>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

void put(Bytes &bytes, std::size_t at, std::uint64_t value, int count) {
	for (int i = 0; i < count; ++i) {
		bytes[at + static_cast<std::size_t>(i)] = static_cast<std::byte>(value >> (8 * i));
	}
}

// Written the other way round from the decoder: walks the stored bytes in order and says where each belongs.
Bytes swizzle(const Bytes &rows, std::size_t rowBytes) {
	Bytes out;
	for (std::size_t blockY = 0; blockY < rows.size() / rowBytes; blockY += 8) {
		for (std::size_t blockX = 0; blockX < rowBytes; blockX += 16) {
			for (std::size_t y = blockY; y < blockY + 8; ++y) {
				for (std::size_t x = blockX; x < blockX + 16; ++x) {
					out.push_back(rows[y * rowBytes + x]);
				}
			}
		}
	}
	return out;
}

Bytes record(std::uint32_t format, std::uint32_t width, std::uint32_t height, const Bytes &image, bool swizzled,
			 std::uint32_t paletteFormat = 0, const Bytes &palette = {}) {
	Bytes out(0x30);
	put(out, 0x0C, 0x30, 4);
	put(out, 0x10, format, 4);
	put(out, 0x14, width | height << 16, 4);
	const std::uint32_t bits = format == 3 ? 32 : format == 4 || format == 8 ? 4 : format == 5 || format == 9 || format == 10 ? 8 : 16;
	put(out, 0x18, std::max(width, 128 / bits), 4);
	put(out, 0x1C, palette.empty() ? 0 : 0x30 + image.size(), 4);
	put(out, 0x20, paletteFormat, 4);
	put(out, 0x24, palette.size() / 32 | (swizzled ? 0x10000 : 0), 4);
	out.insert(out.end(), image.begin(), image.end());
	out.insert(out.end(), palette.begin(), palette.end());
	return out;
}

std::expected<std::vector<std::uint8_t>, Error> decode(const Bytes &bytes) {
	const auto texture = parseTexture(bytes);
	check(texture.has_value(), texture ? "" : texture.error().message);
	return texture ? decodePixels(*texture, bytes) : std::unexpected(texture.error());
}

using Color = std::array<std::uint8_t, 4>;

Color pixel(const std::vector<std::uint8_t> &rgba, std::size_t width, std::size_t x, std::size_t y) {
	const std::size_t i = 4 * (y * width + x);
	return {rgba[i], rgba[i + 1], rgba[i + 2], rgba[i + 3]};
}

// A palette whose color i is (i, 2i, 3i, 255 - i).
Bytes widePalette(std::size_t colors) {
	Bytes out(colors * 4);
	for (std::size_t i = 0; i < colors; ++i) {
		put(out, 4 * i, (i & 255) | (2 * i & 255) << 8 | (3 * i & 255) << 16 | (255 - i) << 24, 4);
	}
	return out;
}

void testIndexed() {
	for (const auto &[width, height] : {std::pair{64u, 32u}, {32u, 64u}, {16u, 8u}, {8u, 8u}, {128u, 16u}}) {
		const std::string size = std::to_string(width) + "x" + std::to_string(height);
		std::mt19937 random(width);
		std::vector<std::uint8_t> index(std::size_t{width} * height);
		for (auto &i : index) {
			i = static_cast<std::uint8_t>(random());
		}
		const std::size_t row8 = std::max(16u, width), row4 = std::max(16u, width / 2);
		Bytes rows8(row8 * height), rows4(row4 * height);
		for (std::size_t y = 0; y < height; ++y) {
			for (std::size_t x = 0; x < width; ++x) {
				const std::uint8_t v = index[y * width + x];
				rows8[y * row8 + x] = static_cast<std::byte>(v);
				rows4[y * row4 + x / 2] |= static_cast<std::byte>((v & 15) << (x % 2 * 4));
			}
		}
		const auto eight = decode(record(5, width, height, swizzle(rows8, row8), true, 3, widePalette(256)));
		const auto four = decode(record(4, width, height, swizzle(rows4, row4), true, 3, widePalette(16)));
		check(eight && eight->size() == index.size() * 4 && four && four->size() == index.size() * 4, size + " sizes");
		if (!eight || !four) {
			continue;
		}
		bool ok8 = true, ok4 = true;
		for (std::size_t y = 0; y < height; ++y) {
			for (std::size_t x = 0; x < width; ++x) {
				const auto expected = [](unsigned i) {
					return Color{static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(2 * i), static_cast<std::uint8_t>(3 * i),
								 static_cast<std::uint8_t>(255 - i)};
				};
				const unsigned v = index[y * width + x];
				ok8 &= pixel(*eight, width, x, y) == expected(v);
				ok4 &= pixel(*four, width, x, y) == expected(v & 15);
			}
		}
		check(ok8, size + " 8-bit");
		check(ok4, size + " 4-bit");
	}
}

void testPaletteFormats() {
	struct Case {
		std::uint32_t format;
		std::uint16_t value;
		Color color;
	};
	const Case cases[] = {
		{0, 0xFFFF, {255, 255, 255, 255}}, {0, 0x0000, {0, 0, 0, 255}},	   {0, 0x001F, {255, 0, 0, 255}},
		{0, 0x07E0, {0, 255, 0, 255}},	   {0, 0xF800, {0, 0, 255, 255}},  {0, 0x0821, {8, 4, 8, 255}},
		{1, 0x001F, {255, 0, 0, 0}},	   {1, 0x83E0, {0, 255, 0, 255}},  {1, 0x7C00, {0, 0, 255, 0}},
		{1, 0x8010, {132, 0, 0, 255}},	   {2, 0xF00F, {255, 0, 0, 255}},  {2, 0x00F0, {0, 255, 0, 0}},
		{2, 0x8F00, {0, 0, 255, 136}},	   {2, 0x1234, {68, 51, 34, 17}},
	};
	for (const Case &c : cases) {
		Bytes palette(32);
		put(palette, 2 * 9, c.value, 2);
		const auto rgba = decode(record(4, 16, 8, Bytes(16 * 8, std::byte{0x99}), true, c.format, palette));
		check(rgba && pixel(*rgba, 16, 5, 3) == c.color, "palette format " + std::to_string(c.format) + " " + std::to_string(c.value));
	}
}

void testDirect() {
	Bytes rows(32 * 4 * 16);
	for (std::size_t i = 0; i < rows.size() / 4; ++i) {
		put(rows, 4 * i, i * 0x01020305u, 4);
	}
	const auto rgba = decode(record(3, 32, 16, swizzle(rows, 128), true));
	check(rgba && rgba->size() == rows.size(), "8888 size");
	bool same = rgba.has_value();
	for (std::size_t i = 0; same && i < rows.size(); ++i) {
		same = std::to_integer<std::uint8_t>(rows[i]) == (*rgba)[i];
	}
	check(same, "8888");
}

// The same image in both orders decodes to the same pixels, in every format that has both.
void testPlain() {
	for (const std::uint32_t format : {0u, 1u, 2u, 3u, 4u, 5u}) {
		std::mt19937 random(format);
		const std::size_t row = format == 3 ? 256 : format == 4 ? 32 : format == 5 ? 64 : 128;
		Bytes rows(row * 16);
		for (auto &b : rows) {
			b = static_cast<std::byte>(random());
		}
		const Bytes palette = format == 4 ? widePalette(16) : format == 5 ? widePalette(256) : Bytes{};
		const auto plain = decode(record(format, 64, 16, rows, false, palette.empty() ? 0 : 3, palette));
		const auto mixed = decode(record(format, 64, 16, swizzle(rows, row), true, palette.empty() ? 0 : 3, palette));
		check(plain && mixed && *plain == *mixed && plain->size() == 64 * 16 * 4, "plain format " + std::to_string(format));
		const auto swapped = decode(record(format, 64, 16, rows, true, palette.empty() ? 0 : 3, palette));
		check(plain && swapped && *plain != *swapped, "order matters, format " + std::to_string(format));
	}
	// No height limit without blocks: the second of two rows.
	Bytes two(32);
	put(two, 16 + 2 * 3, 0x07E0, 2);
	const auto thin = decode(record(0, 8, 2, two, false));
	check(thin && pixel(*thin, 8, 3, 1) == Color{0, 255, 0, 255} && pixel(*thin, 8, 3, 0) == Color{0, 0, 0, 255}, "plain 565");
	Bytes padded(16 * 8);
	put(padded, 16 * 5, 1, 1);
	const auto narrow = decode(record(5, 8, 8, padded, false, 3, widePalette(256)));
	check(narrow && pixel(*narrow, 8, 0, 5) == Color{1, 2, 3, 254}, "padded row");
}

void testDirect16() {
	struct Case {
		std::uint32_t format;
		std::uint16_t value;
		Color color;
	};
	for (const Case &c : {Case{0, 0x0821, {8, 4, 8, 255}}, Case{1, 0x8010, {132, 0, 0, 255}}, Case{2, 0x1234, {68, 51, 34, 17}}}) {
		Bytes rows(32 * 8);
		put(rows, 32 * 6 + 2 * 11, c.value, 2);
		const auto rgba = decode(record(c.format, 16, 8, swizzle(rows, 32), true));
		check(rgba && pixel(*rgba, 16, 11, 6) == c.color, "16-bit format " + std::to_string(c.format));
	}
}

void testDxt1() {
	// Blocks of 8 bytes: choices, then colors. Two rows of eight blocks; the block at (4..7, 4..7) is number 9.
	Bytes image(8 * 16);
	const auto block = [&](std::uint32_t first, std::uint32_t second) {
		put(image, 8 * 9, 0xE4, 1);  // row 0: choices 0, 1, 2, 3 from the left
		put(image, 8 * 9 + 1, 0x1B, 1);  // row 1: 3, 2, 1, 0
		put(image, 8 * 9 + 4, first | second << 16, 4);
		return decode(record(8, 32, 8, image, false));
	};
	// Red is in the high bits. Colors are not widened: 31 is 248 and 63 is 252.
	const auto opaque = block(0xF800, 0x001F);
	check(opaque && pixel(*opaque, 32, 4, 4) == Color{248, 0, 0, 255} && pixel(*opaque, 32, 5, 4) == Color{0, 0, 248, 255} &&
			  pixel(*opaque, 32, 6, 4) == Color{165, 0, 82, 255} && pixel(*opaque, 32, 7, 4) == Color{82, 0, 165, 255} &&
			  pixel(*opaque, 32, 4, 5) == Color{82, 0, 165, 255} && pixel(*opaque, 32, 7, 5) == Color{248, 0, 0, 255} &&
			  pixel(*opaque, 32, 7, 6) == Color{248, 0, 0, 255}, "DXT1 four colors");
	const auto clear = block(0x001F, 0xFFE0);
	check(clear && pixel(*clear, 32, 4, 4) == Color{0, 0, 248, 255} && pixel(*clear, 32, 5, 4) == Color{248, 252, 0, 255} &&
			  pixel(*clear, 32, 6, 4) == Color{124, 126, 124, 255} && pixel(*clear, 32, 7, 4) == Color{0, 0, 0, 0}, "DXT1 with a hole");
	const auto equal = block(0x001F, 0x001F);
	check(equal && pixel(*equal, 32, 7, 4) == Color{0, 0, 0, 0}, "DXT1 equal colors");
}

// The colors of DXT1, then 8 bytes of alpha.
void testDxtAlpha() {
	Bytes image(16 * 8);
	constexpr std::size_t kBlock = 16 * 5;  // of four blocks a row: (4..7, 4..7)
	put(image, kBlock, 0xE4, 1);
	put(image, kBlock + 4, 0x001F | 0xFFE0u << 16, 4);  // the first is not larger: as DXT1, but the alpha is the block's own
	put(image, kBlock + 8, 0xF850, 2);
	const auto dxt3 = decode(record(9, 16, 8, image, false));
	check(dxt3 && pixel(*dxt3, 16, 4, 4) == Color{0, 0, 248, 0} && pixel(*dxt3, 16, 5, 4) == Color{248, 252, 0, 80} &&
			  pixel(*dxt3, 16, 6, 4) == Color{124, 126, 124, 128} && pixel(*dxt3, 16, 7, 4) == Color{0, 0, 0, 240}, "DXT3");
	const auto dxt5 = [&](std::uint32_t a, std::uint32_t b) {
		Bytes copy = image;
		// Choices 0, 1, 2, 7 from the left, and 6 at the last of the sixteen.
		put(copy, kBlock + 8, 0u | 1u << 3 | 2u << 6 | 7u << 9, 4);
		put(copy, kBlock + 12, 6u << 13, 2);
		put(copy, kBlock + 14, a | b << 8, 2);
		return decode(record(10, 16, 8, copy, false));
	};
	const auto falling = dxt5(240, 100);
	check(falling && pixel(*falling, 16, 4, 4)[3] == 240 && pixel(*falling, 16, 5, 4)[3] == 100 && pixel(*falling, 16, 6, 4)[3] == 220 &&
			  pixel(*falling, 16, 7, 4)[3] == 120 && pixel(*falling, 16, 7, 7)[3] == 140 && pixel(*falling, 16, 5, 4)[0] == 248, "DXT5 of eight alphas");
	const auto rising = dxt5(100, 240);
	check(rising && pixel(*rising, 16, 6, 4)[3] == 128 && pixel(*rising, 16, 7, 4)[3] == 255 && pixel(*rising, 16, 7, 7)[3] == 0, "DXT5 of six");
	// Rows of the smallest are not padded: two by two blocks.
	Bytes small = record(9, 8, 8, Bytes(64), false);
	put(small, 0x18, 8, 2);
	const auto texture = parseTexture(small);
	check(texture && texture->rowBytes == 8 && texture->imageBytes == 64 && decodePixels(*texture, small), "small DXT3");
}

void testRejects() {
	const auto mixed = decode(record(8, 32, 32, Bytes(512), true));
	check(!mixed && mixed.error().code == ErrorCode::Unsupported && mixed.error().message.contains("swizzled"), "swizzled DXT1");
	const auto cutBlock = decode(record(8, 32, 2, Bytes(32), false));
	check(!cutBlock && cutBlock.error().message.contains("DXT block"), "DXT1 height 2");
	const auto thin = decode(record(5, 16, 4, Bytes(64), true, 0, Bytes(512)));
	check(!thin && thin.error().message.contains("swizzle block"), "height 4");
	const Bytes good = record(5, 16, 8, Bytes(128), true, 0, Bytes(512));
	const auto texture = parseTexture(good);
	for (const std::size_t size : {std::size_t{0}, std::size_t{0x2F}, std::size_t{0x31}, std::size_t{0xAF}, good.size() - 1}) {
		const auto rgba = decodePixels(*texture, std::span(good).first(size));
		check(!rgba && rgba.error().code == ErrorCode::Corrupt, "another record of " + std::to_string(size));
	}
	// Without a palette, only the check on the image can refuse it.
	const Bytes direct = record(3, 16, 8, Bytes(512), true);
	const auto directTexture = parseTexture(direct);
	const auto cut = decodePixels(*directTexture, std::span(direct).first(direct.size() - 1));
	check(!cut && cut.error().code == ErrorCode::Corrupt, "cut image without a palette");
}

}  // namespace

int main() {
	testIndexed();
	testPaletteFormats();
	testDirect();
	testPlain();
	testDirect16();
	testDxt1();
	testDxtAlpha();
	testRejects();
	return failures == 0 ? 0 : 1;
}
