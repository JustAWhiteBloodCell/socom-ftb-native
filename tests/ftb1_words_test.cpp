// Where Fireteam Bravo 1 draws a text's glyphs at its node (docs/re/ftb1.md, the title's words), on a synthetic font.
#include <cmath>
#include <cstdio>
#include <string>

#include "apps/ftb1_words.h"

using namespace socom;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

// A font of scale 0.5 and spacing 2: 'a' 10 texels wide and 21 high, a space 4 wide, and '*' a picture of 24 rows on the second
// texture in its own grey, half as opaque as whole.
formats::Font font() {
	formats::Font out;
	out.name = 1;
	out.spacing = 2;
	out.scale = 0.5f;
	out.glyphs[static_cast<std::uint8_t>('a')] = {0, 64, 10, -26, -47, std::nullopt};
	out.glyphs[static_cast<std::uint8_t>(' ')] = {0, 0, 4, -2, -23, std::nullopt};
	out.glyphs[static_cast<std::uint8_t>('*')] = {1, 32, 24, -8, -32, std::array<std::uint8_t, 4>{0x96, 0x96, 0x96, 0x40}};
	return out;
}

}  // namespace

int main() {
	const formats::Font f = font();
	formats::UiText text;
	text.chars = "* a#";
	text.size = 0.2f;  // a texel is 0.1
	text.color = {1, 0.5f, 0, 1};
	text.above = 25;
	const std::array<std::array<std::uint32_t, 2>, 2> sizes{{{128, 64}, {64, 32}}};
	const apps::Words words = apps::layOut(f, text, {1, -4, 0.2f}, sizes);
	check(words.corners[0].size() == 8 && words.corners[1].size() == 4, "four corners a glyph, the picture on its own texture; '#' has no glyph");
	if (words.corners[0].size() != 8 || words.corners[1].size() != 4) {
		return 1;
	}
	// Across: (24 + 2) + (4 + 2) + (10 + 2) texels is 4.4, centred on x 1.
	const render::Vertex &star = words.corners[1][0];
	check(near(star.position[0], 1 - 2.2f), "the line is centred on its node, spacing after each glyph");
	check(near(star.position[1], -4 + 2.5f) && near(star.position[2], 0.3f), "a picture of 24 rows starts at the line's top, 25 texels above and 0.1 nearer");
	check(near(words.corners[1][2].position[0], 1 - 2.2f + 2.4f) && near(words.corners[1][2].position[1], -4 + 2.5f - 2.4f), "and is 24 texels wide and high");
	const render::Vertex &a = words.corners[0][4];
	check(near(a.position[0], 1 - 2.2f + 2.6f + 0.6f), "the next glyph after the width and spacing of those before");
	check(near(a.position[1], -4 + 2.5f - 0.1f), "a glyph of 21 rows centred in 24, the odd one below");
	check(near(words.corners[0][6].position[1], -4 + 2.5f - 0.1f - 2.1f), "down to its height");
	check(near(a.uv[0], 64.0f / 128) && near(words.corners[0][6].uv[0], 74.0f / 128), "its columns in the texture");
	check(near(a.uv[1], (64.0f - 26) / 64) && near(words.corners[0][6].uv[1], (64.0f - 47) / 64), "its rows, counted back from the texture's end");
	check(a.color == std::array<std::uint8_t, 4>{255, 128, 0, 255}, "a letter in the text's color");
	check(star.color == std::array<std::uint8_t, 4>{0x96, 0x96, 0x96, 128}, "a picture in its own color, its alpha times the text's, 80 for whole");

	const apps::Words missing = apps::layOut(f, text, {0, 0, 0}, {{{128, 64}, {0, 0}}});
	check(missing.corners[1].empty() && missing.corners[0].size() == 8 && near(missing.corners[0][4].position[0], -2.2f + 2.6f + 0.6f),
		  "a glyph whose texture is not there is not drawn, but takes its room");
	const apps::Words pulsing = apps::layOut(f, text, {0, 0, 0}, sizes, 0.5f);
	check(pulsing.corners[0][0].color[3] == 128 && pulsing.corners[1][0].color[3] == 64, "an alpha in place of the text's, times a picture's own");
	check(near(apps::chosenAlpha(0), 0.5f) && near(apps::chosenAlpha(30), 1) && near(apps::chosenAlpha(60), 0.5f) && near(apps::chosenAlpha(90), 1),
		  "the chosen button's alpha, half and whole each 60 steps");
	check(near(apps::chosenAlpha(10), 0.75f) && near(apps::chosenAlpha(50), 0.75f), "as the absolute value of a sine");
	check(apps::cursorShown(0) && apps::cursorShown(29) && !apps::cursorShown(30) && !apps::cursorShown(59) && apps::cursorShown(60),
		  "the cursor shows half a second and hides half");
	formats::UiText left = text;
	left.align = formats::UiText::Align::Left;
	check(near(apps::layOut(f, left, {1, -4, 0.2f}, sizes).corners[1][0].position[0], 1), "a line that starts at its node");
	formats::UiText right = text;
	right.align = formats::UiText::Align::Right;
	check(near(apps::layOut(f, right, {1, -4, 0.2f}, sizes).corners[1][0].position[0], 1 - 4.4f), "one that ends there");
	formats::UiText high = text;
	high.above = 15;
	check(near(apps::layOut(f, high, {1, -4, 0.2f}, sizes).corners[1][0].position[1], -4 + 1.5f), "or 15 texels above, as its record says");
	formats::UiText empty;
	check(apps::layOut(f, empty, {0, 0, 0}, sizes).corners[0].empty(), "nothing for no characters");

	if (failures == 0) {
		std::printf("ftb1_words: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
