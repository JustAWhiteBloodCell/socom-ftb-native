#include "ftb1_words.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace socom::apps {

namespace {

// Fitted to lines of the title and the main menu and the title's button picture (docs/re/ftb1.md): a line is 0.1 nearer than its
// node, and each glyph is centred in a line of 24 texels, a half texel left below.
constexpr float kNearer = 0.1f;
constexpr int kLine = 24;
// The chosen button's words, measured on the title (docs/re/ftb1.md): their alpha is half and whole each 60 steps, as the
// absolute value of a sine.
constexpr double kPulse = 60;
// A glyph's own color has 80 for whole.
constexpr float kWhole = 0x80;

std::uint8_t channel(float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255)); }

}  // namespace

float chosenAlpha(std::uint64_t steps) {
	const double turn = static_cast<double>(steps % static_cast<std::uint64_t>(kPulse)) / kPulse;
	return static_cast<float>(0.5 + 0.5 * std::fabs(std::sin(std::numbers::pi * turn)));
}

bool cursorShown(std::uint64_t steps) {
	constexpr std::uint64_t kHalf = 30;
	return (steps / kHalf) % 2 == 0;
}

Words layOut(const formats::Font &font, const formats::UiText &text, std::array<float, 3> node, std::array<std::array<std::uint32_t, 2>, 2> sizes,
			 std::optional<float> alpha) {
	const float texel = text.size * font.scale;
	std::vector<const formats::FontGlyph *> glyphs;
	float across = 0;
	for (const char c : text.chars) {
		const auto found = font.glyphs.find(static_cast<std::uint8_t>(c));
		if (found != font.glyphs.end()) {
			glyphs.push_back(&found->second);
			across += static_cast<float>(found->second.width + font.spacing) * texel;
		}
	}
	const std::array<std::uint8_t, 4> color{channel(text.color[0]), channel(text.color[1]), channel(text.color[2]), channel(alpha.value_or(text.color[3]))};
	const float top = node[1] + static_cast<float>(text.above) * texel, z = node[2] + kNearer;
	float pen = node[0];
	if (text.align == formats::UiText::Align::Centre) {
		pen -= across / 2;
	} else if (text.align == formats::UiText::Align::Right) {
		pen -= across;
	}
	Words out;
	for (const formats::FontGlyph *glyph : glyphs) {
		const auto [wide, high] = sizes[glyph->texture];
		const float left = pen, right = pen + static_cast<float>(glyph->width) * texel;
		pen += static_cast<float>(glyph->width + font.spacing) * texel;
		if (wide == 0 || high == 0) {
			continue;
		}
		const float upper = top - static_cast<float>((kLine - glyph->height()) / 2) * texel, lower = upper - static_cast<float>(glyph->height()) * texel;
		const float u0 = static_cast<float>(glyph->x) / static_cast<float>(wide), u1 = static_cast<float>(glyph->x + glyph->width) / static_cast<float>(wide);
		const float v0 = static_cast<float>(static_cast<std::int64_t>(high) + glyph->atTop) / static_cast<float>(high);
		const float v1 = static_cast<float>(static_cast<std::int64_t>(high) + glyph->pastBottom) / static_cast<float>(high);
		std::array<std::uint8_t, 4> tint = color;
		if (glyph->color) {
			const auto &own = *glyph->color;
			tint = {own[0], own[1], own[2], static_cast<std::uint8_t>(std::min(255.0f, std::round(color[3] * static_cast<float>(own[3]) / kWhole)))};
		}
		auto &corners = out.corners[glyph->texture];
		corners.push_back({{left, upper, z}, tint, {u0, v0}});
		corners.push_back({{right, upper, z}, tint, {u1, v0}});
		corners.push_back({{right, lower, z}, tint, {u1, v1}});
		corners.push_back({{left, lower, z}, tint, {u0, v1}});
	}
	return out;
}

}  // namespace socom::apps
