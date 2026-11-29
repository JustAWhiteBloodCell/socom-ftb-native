#pragma once

#include <array>
#include <optional>
#include <string_view>
#include <vector>

#include "formats/pixels.h"

namespace socom::formats {

// docs/re/ui-movies.md. The menus and the HUD are such movies. Lengths are in units of 1/20 pixel, y down.

struct SurfaceVertex {
	float x = 0, y = 0, u = 0, v = 0;
	bool operator==(const SurfaceVertex &) const = default;
};

// Triangles of one color.
struct Surface {
	std::optional<std::uint32_t> texture;  // of the library
	Color color{};
	std::vector<SurfaceVertex> vertices;
};

struct MovieKey {
	std::uint16_t frame = 0;
	std::uint16_t thing = 0;  // of the dictionary
	std::uint16_t matrix = 0;
	std::uint16_t color = 0;
	std::optional<std::uint16_t> name;  // a string
};

// What is at one depth, from frame to frame. A key holds until the next.
struct MovieLayer {
	std::uint16_t depth = 0;
	std::vector<MovieKey> keys;
};

struct FrameCode {
	std::uint16_t frame = 0;
	std::optional<std::uint16_t> label;  // a string
	std::vector<std::vector<std::byte>> codes;
};

struct Timeline {
	std::uint16_t frames = 0;
	std::array<std::int16_t, 4> box{};  // left, top, right, bottom
	std::vector<MovieLayer> layers;     // from the lowest depth
	std::vector<FrameCode> code;
};

struct ButtonHandler {
	std::uint32_t condition = 0;
	std::vector<std::byte> code;
};

struct MovieButton {
	Timeline states;
	std::vector<ButtonHandler> handlers;
};

enum class Align : std::uint8_t { Left = 0, Right = 1, Middle = 2 };

struct TextField {
	std::optional<std::uint16_t> variable;  // a string
	std::uint16_t firstText = 0;            // counts the movie's hashes from 1. 0: none
	std::optional<std::uint16_t> firstString;
	std::uint16_t font = 0;  // of the library
	std::uint16_t size = 0;
	Color color{};
	std::array<std::int16_t, 4> box{};  // left, top, right, bottom
	Align align = Align::Left;
	bool wraps = false;
};

enum class ThingKind : std::uint8_t { None = 0, Shape = 1, Font = 3, Text = 5, Button = 6, Clip = 7 };

struct Thing {
	ThingKind kind = ThingKind::None;
	std::uint16_t index = 0;
};

// A point goes to (a x + c y + x, b x + d y + y).
struct MovieMatrix {
	double a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
};

struct Movie {
	std::uint32_t hash = 0;  // the CRC-32 of its name with .swf
	double rate = 0;         // as stored. The game does not use it
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::vector<Thing> dictionary;
	std::vector<std::vector<Surface>> shapes;
	std::vector<TextField> texts;
	std::vector<MovieButton> buttons;
	std::vector<Timeline> clips;
	Timeline main;
	std::vector<MovieMatrix> matrices;
	std::vector<std::array<std::int16_t, 4>> colors;  // RGBA, 256 is 1
	std::vector<char> strings;                        // each ended by 0, the last too
	std::vector<std::uint32_t> hashes;                // of texts

	// Offsets that a parsed movie holds are good.
	[[nodiscard]] std::string_view string(std::uint16_t offset) const { return strings.data() + offset; }
};

struct Glyph {
	std::uint32_t code = 0;
	std::int16_t advance = 0;
	std::array<SurfaceVertex, 2> corners{};  // from the pen, on the baseline
};

struct MovieFont {
	std::uint32_t hash = 0;
	std::uint16_t size = 0;  // 0: scalable, 1024 units to the size of a text
	std::uint32_t texture = 0;
	std::vector<Glyph> glyphs;  // by code
};

struct TextureRange {
	std::size_t offset = 0;
	std::size_t size = 0;
};

struct MovieLibrary {
	std::vector<TextureRange> textures;  // records in the entry, for parseTexture
	std::vector<MovieFont> fonts;
	std::vector<Movie> movies;
};

// Parses an FSHl entry. Fails if any of its movies cannot be read. The code of movies is not looked into.
// Things only hold things that the dictionary has before them, so a walk through a movie ends.
[[nodiscard]] std::expected<MovieLibrary, Error> parseMovies(std::span<const std::byte> entry);

}  // namespace socom::formats
