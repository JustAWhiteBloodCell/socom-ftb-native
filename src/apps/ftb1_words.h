#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/font.h"
#include "formats/ui_scene.h"
#include "render/types.h"

// Where Fireteam Bravo 1 draws the words of a text at its node (docs/re/ftb1.md, the title's words).
namespace socom::apps {

// Glyphs as rectangles of four corners each, top left first and then round, for each of the font's two textures.
struct Words {
	std::array<std::vector<render::Vertex>, 2> corners;
};

// The text across its node as it is aligned, in the scene's units; sizes are those of the font's two textures, in texels. A byte without a
// glyph takes no room. alpha: in place of the text's own.
[[nodiscard]] Words layOut(const formats::Font &font, const formats::UiText &text, std::array<float, 3> node,
						   std::array<std::array<std::uint32_t, 2>, 2> sizes, std::optional<float> alpha = std::nullopt);

// The alpha of the chosen button's words so many steps (of 60 a second) after the scene opened: from half to whole and back each second.
[[nodiscard]] float chosenAlpha(std::uint64_t steps);

// The typed line's cursor (docs/re/ftb1.md, the screen keyboard): the glyph of |, at half alpha, after the line.
inline constexpr char kCursor = '|';
inline constexpr float kCursorAlpha = 128.0f / 255.0f;
// Whether it shows so many steps after the scene opened: for half a second, then hidden for half. Which half the scene starts in is a guess.
[[nodiscard]] bool cursorShown(std::uint64_t steps);

}  // namespace socom::apps
