#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "formats/movie.h"

namespace socom::ui {

// docs/re/ui-text.md. Places are in units of 1/20 pixel, from the field's own place, and those of glyphs are on the baseline of
// the first line, which is the text's size under it.

struct PlacedGlyph {
	std::size_t glyph = 0;  // of the font
	float x = 0;
	float y = 0;
};

struct PlacedPicture {
	std::string name;
	float x = 0;  // of its box's left end
	std::size_t line = 0;
};

struct Laid {
	float scale = 1;  // of glyphs
	std::vector<PlacedGlyph> glyphs;
	std::vector<PlacedPicture> pictures;
};

// The width of a picture that a name in braces stands for, or none if there is none of that name.
using PictureWidth = std::function<std::optional<float>(std::string_view name)>;

// What the font lacks is left out, as are control characters and dollar signs.
[[nodiscard]] Laid layOut(const formats::MovieFont &font, const formats::TextField &field, std::string_view text, const PictureWidth &pictures);

}  // namespace socom::ui
