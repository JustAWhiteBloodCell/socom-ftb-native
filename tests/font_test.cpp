// Fireteam Bravo 1's fonts (docs/re/ftb1.md, the title's words): a synthetic FONT entry, damaged in each way the reader refuses.
#include <array>
#include <bit>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include "formats/font.h"

using namespace socom;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

using Bytes = std::vector<std::byte>;

void put(Bytes &out, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		out[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

// The list of fonts at 10, one font at 20 with its page at 80, a table of 7 buckets at 100 and three glyphs from 200, the last
// ending the entry. Codes 3 and 10 share bucket 3; code 5 is a picture of its own color on the second texture.
constexpr std::size_t kFont = 0x20, kPage = 0x80, kTable = 0x100, kBuckets = 7, kFirst = 0x200, kGlyph = 0x40;

std::size_t bucket(std::size_t code) { return kTable + 12 * (code % kBuckets); }

void glyph(Bytes &out, std::size_t at, std::uint32_t code, std::uint32_t next, std::uint32_t flags, std::uint16_t x, std::uint16_t width, std::int16_t atTop,
		   std::int16_t pastBottom) {
	put(out, at, next);
	put(out, at + 8, code);
	put(out, at + 0xC, 0xFFFD0000 | code);
	put(out, at + 0x18, flags);
	put(out, at + 0x2C, x | static_cast<std::uint32_t>(width) << 16);
	put(out, at + 0x30, static_cast<std::uint16_t>(atTop) | static_cast<std::uint32_t>(static_cast<std::uint16_t>(pastBottom)) << 16);
}

Bytes entry() {
	Bytes out(kFirst + 3 * kGlyph);
	put(out, 0, 0x10);
	put(out, 4, 0x14);
	put(out, 8, 0x14);
	put(out, 0xC, static_cast<std::uint32_t>(out.size() - 0x10));
	put(out, 0x10, kFont);
	put(out, kFont, 0xF00D);
	put(out, kFont + 0xC, kTable);
	put(out, kFont + 0x10, kBuckets);
	put(out, kFont + 0x14, 3);
	put(out, kFont + 0x28, kPage);
	put(out, kFont + 0x2C, kPage + 8);
	put(out, kFont + 0x40, 2);
	put(out, kFont + 0x4C, std::bit_cast<std::uint32_t>(0.5f));
	put(out, kPage, 0xAAAA);
	put(out, kPage + 4, 0xBBBB);
	for (std::size_t b = 0; b < kBuckets; ++b) {
		const auto node = static_cast<std::uint32_t>(kTable + 12 * b);
		put(out, node, node);
		put(out, node + 4, node);
		put(out, node + 8, 0x8D288C);
	}
	// Bucket 3: code 3, then code 10.
	put(out, bucket(3), kFirst);
	put(out, bucket(3) + 4, kFirst + kGlyph);
	glyph(out, kFirst, 3, kFirst + kGlyph, 0xFA00, 10, 6, -2, -23);
	glyph(out, kFirst + kGlyph, 10, static_cast<std::uint32_t>(bucket(3)), 0xFA00, 20, 8, -26, -47);
	put(out, bucket(5), kFirst + 2 * kGlyph);
	put(out, bucket(5) + 4, kFirst + 2 * kGlyph);
	glyph(out, kFirst + 2 * kGlyph, 5, static_cast<std::uint32_t>(bucket(5)), 0xFA81, 51, 24, -7, -31);
	put(out, kFirst + 2 * kGlyph + 0x10, 0x00960096);
	put(out, kFirst + 2 * kGlyph + 0x14, 0x00800096);
	return out;
}

void testRead() {
	const Bytes bytes = entry();
	const auto fonts = formats::readFonts(bytes);
	check(fonts && fonts->size() == 1, "one font");
	if (!fonts || fonts->size() != 1) {
		return;
	}
	const formats::Font &font = fonts->front();
	check(font.name == 0xF00D && font.spacing == 2 && font.scale == 0.5f, "its name, spacing and scale");
	check(font.textures == std::array<std::uint32_t, 2>{0xAAAA, 0xBBBB}, "its two textures");
	check(font.glyphs.size() == 3 && font.glyphs.contains(3) && font.glyphs.contains(10) && font.glyphs.contains(5), "the glyphs of a chain, by code");
	if (font.glyphs.size() != 3) {
		return;
	}
	const formats::FontGlyph &ten = font.glyphs.at(10);
	check(ten.x == 20 && ten.width == 8 && ten.atTop == -26 && ten.pastBottom == -47 && ten.height() == 21, "a glyph's place in its texture");
	check(ten.texture == 0 && !ten.color, "a letter, on the first texture in the text's color");
	const formats::FontGlyph &five = font.glyphs.at(5);
	check(five.texture == 1 && five.color == std::array<std::uint8_t, 4>{0x96, 0x96, 0x96, 0x80}, "a picture on the second texture in its own color");
}

void testHostile() {
	const Bytes good = entry();
	for (std::size_t n = 0; n < good.size(); ++n) {
		check(!formats::readFonts(std::span(good).first(n)), "cut off at " + std::to_string(n));
	}
	const auto damaged = [&](std::size_t at, std::uint32_t value, const std::string &what) {
		Bytes bad = good;
		put(bad, at, value);
		check(!formats::readFonts(bad), what);
	};
	damaged(kFirst + kGlyph, kFirst, "a chain that goes round");
	damaged(kFirst + kGlyph + 8, 11, "a glyph in another bucket than its code's");
	damaged(kFont + 0x14, 2, "more glyphs than it says");
	damaged(kFont + 0x14, 4, "fewer glyphs than it says");
	damaged(kFont + 0x14, 0xFFFFFFFF, "a number of glyphs that cannot fit");
	damaged(kFont + 0x10, 0, "no buckets");
	damaged(kFont + 0x10, 0x10000000, "a table that cannot fit");
	damaged(kFont + 0x2C, kPage + 16, "two pages");
	damaged(kFont + 0x2C, kPage + 4, "half a page");
	damaged(kFirst + 0x30, 0xFFFE0010, "a glyph whose top row is past the texture's end");
	damaged(0x4, 0x12, "a list of fonts that is not whole");
	damaged(0x10, 0x1000, "a font past the end");
	damaged(bucket(5), 0x1000, "a glyph past the end");
	Bytes twice = good;
	put(twice, kFirst + kGlyph + 8, 3);
	put(twice, kFirst + kGlyph + 0xC, 0xFFFD0003);
	check(!formats::readFonts(twice), "two glyphs of one code");
}

}  // namespace

int main() {
	testRead();
	testHostile();
	if (failures == 0) {
		std::printf("font: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
