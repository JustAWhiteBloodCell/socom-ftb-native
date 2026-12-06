#include <cstdio>
#include <functional>
#include <random>
#include <string>
#include <vector>

#include "formats/texture.h"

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

void put(Bytes &bytes, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

// The sizes are given, not computed as the parser does.
Bytes make(std::uint32_t format, std::uint32_t width, std::uint32_t height, std::size_t imageBytes,
		   std::uint32_t paletteFormat = 0, std::size_t paletteBytes = 0) {
	Bytes out(0x30 + imageBytes + paletteBytes);
	put(out, 0x00, 0x12345678);
	put(out, 0x08, 0xCAFEF00D);
	put(out, 0x0C, 0x30);
	put(out, 0x10, format);
	put(out, 0x14, width | height << 16);
	put(out, 0x18, 0x6F000000 | std::max(width, format == 3 ? 4u : format == 4 || format == 8 ? 32u : format == 5 || format == 9 || format == 10 ? 16u : 8u));
	put(out, 0x1C, paletteBytes == 0 ? 0 : static_cast<std::uint32_t>(0x30 + imageBytes));
	put(out, 0x20, paletteFormat);
	put(out, 0x24, 0x02010200 | static_cast<std::uint32_t>(paletteBytes / 32));
	return out;
}

void testFormats() {
	struct Case {
		std::uint32_t format, width, height;
		std::size_t row, image;
		std::uint32_t paletteFormat;
		std::size_t palette;
	};
	const Case cases[] = {
		{0, 64, 32, 128, 4096, 0, 0},	{1, 64, 16, 128, 2048, 0, 0},	 {2, 16, 16, 32, 512, 0, 0},
		{3, 32, 8, 128, 1024, 0, 0},	{8, 128, 64, 64, 4096, 0, 0},	 {4, 128, 128, 64, 8192, 0, 32},
		{4, 32, 32, 16, 512, 3, 64},	{5, 64, 128, 64, 8192, 2, 512},	 {5, 64, 64, 64, 4096, 3, 1024},
		// Rows narrower than 16 bytes are padded.
		{5, 8, 8, 16, 128, 0, 512},		{4, 8, 4, 16, 64, 1, 32},		 {0, 2, 2, 16, 32, 0, 0},
		{5, 512, 512, 512, 262144, 0, 512},
		{9, 64, 32, 64, 2048, 0, 0},	{10, 16, 16, 16, 256, 0, 0},
	};
	for (const Case &c : cases) {
		const std::string what = "format " + std::to_string(c.format) + " " + std::to_string(c.width);
		const auto t = parseTexture(make(c.format, c.width, c.height, c.image, c.paletteFormat, c.palette));
		check(t.has_value(), what + (t ? "" : ": " + t.error().message));
		if (!t) {
			continue;
		}
		check(t->hash == 0xCAFEF00D && static_cast<std::uint32_t>(t->format) == c.format && t->width == c.width &&
				  t->height == c.height, what + " header");
		check(t->image == 0x30 && t->rowBytes == c.row && t->imageBytes == c.image, what + " image");
		check(t->paletteBytes == c.palette && t->palette == (c.palette == 0 ? 0 : 0x30 + c.image) &&
				  static_cast<std::uint32_t>(t->paletteFormat) == c.paletteFormat, what + " palette");
	}
}

// FTB1's three: 32 by 32 from a palette, two further levels (16 rows of 16 bytes, 8 rows padded to 16), then the palette.
Bytes mipmapped() {
	Bytes bytes = make(5, 32, 32, 1024 + 256 + 128, 0, 512);
	bytes[0x1A] = std::byte{2};
	put(bytes, 0x1C, 0x30 + 1024 + 256 + 128);
	return bytes;
}

void testMipmaps() {
	const auto t = parseTexture(mipmapped());
	check(t.has_value(), "mipmapped" + (t ? std::string() : ": " + t.error().message));
	if (t) {
		check(t->levels == 2 && t->imageBytes == 1024 && t->rowBytes == 32 && t->palette == 0x5B0 && t->paletteBytes == 512, "mipmapped ranges");
	}
	Bytes one = make(4, 32, 32, 512 + 256, 0, 32);
	one[0x1A] = std::byte{1};
	put(one, 0x1C, 0x30 + 512 + 256);
	const auto u = parseTexture(one);
	check(u && u->levels == 1 && u->imageBytes == 512, "a 4-bit level, rows padded");
	Bytes moved = mipmapped();
	put(moved, 0x1C, 0x30 + 1024);
	check(!parseTexture(moved), "palette where no levels were");
	Bytes fewer = mipmapped();
	fewer[0x1A] = std::byte{1};
	check(!parseTexture(fewer), "fewer levels than the record holds");
	const Bytes good = mipmapped();
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!parseTexture(std::span(good).first(size)), "mipmapped truncated");
	}
}

void reject(const std::string &what, ErrorCode code, const std::string &reason, const std::function<void(Bytes &)> &damage) {
	Bytes bytes = make(5, 16, 16, 256, 0, 512);
	damage(bytes);
	const auto t = parseTexture(bytes);
	check(!t && t.error().code == code && t.error().message.contains(reason), what + (t ? " (parsed)" : ": " + t.error().message));
}

void testRejects() {
	const auto corrupt = ErrorCode::Corrupt, unsupported = ErrorCode::Unsupported;
	reject("short", corrupt, "shorter", [](Bytes &b) { b.resize(0x2F); });
	reject("layout", unsupported, "layout", [](Bytes &b) { put(b, 0x0C, 0x40); });
	for (const std::uint32_t format : {6u, 7u, 11u, 0x10005u}) {
		reject("format", unsupported, "format", [&](Bytes &b) { put(b, 0x10, format); });
	}
	for (const std::uint32_t size : {0u, 16u, 16u << 16, 16u | 12u << 16, 12u | 16u << 16, 1024u | 16u << 16, 16u | 1024u << 16, 0xFFFFFFFFu}) {
		reject("size", corrupt, "size", [&](Bytes &b) { put(b, 0x14, size); });
	}
	reject("palette position", corrupt, "palette position", [](Bytes &b) { put(b, 0x1C, 0x120); });
	reject("no palette position", corrupt, "palette position", [](Bytes &b) { put(b, 0x1C, 0); });
	reject("palette format", unsupported, "palette format", [](Bytes &b) { put(b, 0x20, 4); });
	reject("palette size", corrupt, "palette size", [](Bytes &b) { put(b, 0x24, 8); });
	reject("palette of wide colors", corrupt, "palette size", [](Bytes &b) { put(b, 0x20, 3); });
	reject("one byte short", corrupt, "record size", [](Bytes &b) { b.pop_back(); });
	reject("one byte long", corrupt, "record size", [](Bytes &b) { b.push_back(std::byte{0}); });
	Bytes unwanted = make(0, 16, 16, 512);
	put(unwanted, 0x1C, 0x30 + 512);
	const auto t = parseTexture(unwanted);
	check(!t && t.error().message.contains("palette position"), "palette on a format without one");
	reject("row width", corrupt, "row width", [](Bytes &b) { put(b, 0x18, 32); });
	reject("no row width", corrupt, "row width", [](Bytes &b) { put(b, 0x18, 0); });
	reject("mipmaps without room", corrupt, "palette position", [](Bytes &b) { put(b, 0x18, 0x10010); });
	reject("mipmaps past one pixel", corrupt, "mipmap levels", [](Bytes &b) { put(b, 0x18, 0x50010); });
	Bytes blocks = make(8, 64, 32, 2048);
	blocks[0x1A] = std::byte{1};
	const auto inBlocks = parseTexture(blocks);
	check(!inBlocks && inBlocks.error().code == unsupported && inBlocks.error().message.contains("mipmaps"), "mipmaps of blocks");
	reject("pixel order", unsupported, "pixel order", [](Bytes &b) { b[0x26] = std::byte{2}; });
	Bytes drawn = make(5, 16, 16, 256, 0, 512);
	drawn[0x27] = std::byte{5};
	drawn[0x28] = std::byte{1};
	const auto u = parseTexture(drawn);
	drawn[0x28] = std::byte{0};
	drawn[0x29] = std::byte{1};
	const auto v = parseTexture(drawn);
	drawn[0x2A] = std::byte{0x14};
	const auto seeThrough = parseTexture(drawn);
	drawn[0x2A] = std::byte{0x1B};
	const auto solid = parseTexture(drawn);
	drawn[0x27] = std::byte{1};
	const auto mode = parseTexture(drawn);
	check(seeThrough && seeThrough->translucent && solid && !solid->translucent && mode && mode->translucent, "translucent");
	check(u && v && u->blend == 5 && u->clamped == std::array{true, false} && v->clamped == std::array{false, true}, "blend and clamp");
	for (const unsigned order : {0u, 1u}) {
		Bytes bytes = make(5, 16, 16, 256, 0, 512);
		bytes[0x26] = static_cast<std::byte>(order);
		const auto parsed = parseTexture(bytes);
		check(parsed && parsed->swizzled == (order == 1), "pixel order " + std::to_string(order));
	}
}

void testDamage() {
	std::mt19937 random(1);
	for (const Bytes &good : {make(5, 16, 16, 256, 0, 512), make(3, 16, 4, 256), mipmapped()}) {
		for (std::size_t size = 0; size < good.size(); ++size) {
			check(!parseTexture(std::span(good).first(size)), "truncated");
		}
		for (int n = 0; n < 40000; ++n) {
			Bytes bytes = good;
			for (int k = 0; k < 2; ++k) {
				bytes[random() % 0x30] = static_cast<std::byte>(random());
			}
			if (const auto t = parseTexture(bytes)) {
				check(t->levels != 0 ? t->palette + t->paletteBytes == bytes.size() : t->image + t->imageBytes + t->paletteBytes == bytes.size(),
					  "parsed ranges fill the record");
			}
		}
	}
}

}  // namespace

int main() {
	testFormats();
	testRejects();
	testMipmaps();
	testDamage();
	return failures == 0 ? 0 : 1;
}
