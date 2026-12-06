#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "disc/disc.h"

// Fireteam Bravo 1's fonts: the FONT entry of GLOBAL.ZDB (docs/re/ftb1.md, the title's words). FTB2's fonts are its movies' own
// (docs/re/ui-text.md) and are not read here.
namespace socom::formats {

struct FontGlyph {
	std::uint8_t texture = 0;  // which of its font's two
	std::uint16_t x = 0, width = 0;  // in texels
	// Rows counted back from the texture's end, negative (a texture of H rows has this one at H + row): the row drawn at the glyph's
	// top on the screen, and the one past its bottom.
	std::int16_t atTop = 0, pastBottom = 0;
	std::optional<std::array<std::uint8_t, 4>> color;  // its own, RGBA with 80 for whole: a picture, such as a button's
	[[nodiscard]] std::uint16_t height() const { return static_cast<std::uint16_t>(atTop - pastBottom); }
};

struct Font {
	std::uint32_t name = 0;  // hash
	std::array<std::uint32_t, 2> textures{};  // by hash: the letters', and the buttons'
	std::uint32_t spacing = 0;  // texels between glyphs
	float scale = 0;            // of a text's size: units of the scene for a texel
	std::map<std::uint16_t, FontGlyph> glyphs;  // by code; a text's byte is its code
};

// Every font of the entry. A table or glyph that does not fit, a glyph in another bucket than its code's, or a chain that does not
// end, is an error.
[[nodiscard]] std::expected<std::vector<Font>, disc::Error> readFonts(std::span<const std::byte> entry);

}  // namespace socom::formats
