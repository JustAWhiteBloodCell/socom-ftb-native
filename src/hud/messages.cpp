#include "hud/messages.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <ranges>

#include "hud/map.h"
#include "ui/text.h"

namespace socom::hud {

namespace {

constexpr float kFades = 1, kBoxFades = 0.2f, kAlpha = 249, kBoxAlpha = 51;  // seconds
constexpr float kStep = 12, kUnits = 20;                                     // of a line in pixels, and of a pixel
constexpr std::size_t kMost = 3, kMostSaid = 16;                             // at the bottom, and at the top, which is ours

// A place of messages: a box, the sides of its text, and the baseline of its last line.
struct Box {
	float left, right, bottom, inside, lowest;
	formats::Align align;
};
constexpr Box kTop{80, 390, 56, 5, 47, formats::Align::Left}, kBottom{113, 368, 273, 5, 264, formats::Align::Middle};

constexpr formats::Color kMark{0xD8, 0xF0, 0xFF, 140};
constexpr float kUnder = 11, kOver = 21, kMetre = 10, kEdge = 100;

// Its middle at a place.
ui::Draw centred(const formats::MovieLibrary &library, float x, float y, std::string_view text, formats::Color color) {
	ui::Draw draw = drawText(library, 0, 0, y, text, color);
	if (!draw.vertices.empty()) {
		const auto [first, last] = std::ranges::minmax(draw.vertices, {}, &ui::Vertex::x);
		const float shift = x * kUnits - (first.x + last.x) / 2;
		for (ui::Vertex &vertex : draw.vertices) {
			vertex.x += shift;
		}
	}
	return draw;
}

void rectangle(ui::Draw &draw, const ui::Vertex &low, const ui::Vertex &high) {
	const ui::Vertex right{high.x, low.y, high.u, low.v}, under{low.x, high.y, low.u, high.v};
	draw.vertices.insert(draw.vertices.end(), {low, right, high, low, high, under});
}

}  // namespace

std::string withNumbers(std::string_view text, std::span<const std::uint32_t> numbers) {
	std::string out;
	for (std::size_t i = 0; i < text.size(); ++i) {
		const bool mark = i + 2 < text.size() && text[i] == '$' && text[i + 1] >= '1' && text[i + 1] <= '9' && text[i + 2] == 'v';
		const std::size_t which = mark ? static_cast<std::size_t>(text[i + 1] - '1') : 0;
		if (mark && which < numbers.size()) {
			out += std::to_string(numbers[which]);
			i += 2;
		} else {
			out += text[i];
		}
	}
	return out;
}

void pass(std::vector<Message> &messages, float seconds, std::span<const Message> more) {
	for (Message &message : messages) {
		message.age += seconds;
	}
	std::erase_if(messages, [](const Message &message) { return message.age >= message.seconds + kFades + kBoxFades; });
	messages.insert(messages.end(), more.begin(), more.end());
	for (const bool top : {false, true}) {
		auto over = std::ranges::count(messages, top, &Message::top) - static_cast<std::ptrdiff_t>(top ? kMostSaid : kMost);
		std::erase_if(messages, [&](const Message &message) { return message.top == top && over-- > 0; });
	}
}

std::vector<ui::Draw> drawMessages(const formats::MovieLibrary &library, std::span<const Message> messages) {
	std::vector<ui::Draw> out;
	if (library.fonts.empty()) {
		return out;
	}
	const formats::MovieFont &font = library.fonts[0];
	for (const bool top : {true, false}) {
		const Box &box = top ? kTop : kBottom;
		formats::TextField field;
		field.size = static_cast<std::uint16_t>(kStep * kUnits);
		field.box = {0, 0, static_cast<std::int16_t>((box.right - box.left - 2 * box.inside) * kUnits), 1000};
		field.align = box.align;
		field.wraps = true;
		float shown = 0;
		std::size_t below = 0, gone = 0;  // lines
		std::vector<ui::Draw> texts;
		for (std::size_t i = messages.size(); i-- > 0;) {
			const Message &message = messages[i];
			if (message.top != top) {
				continue;
			}
			const float left = message.seconds + kFades - message.age;
			const ui::Laid laid = ui::layOut(font, field, message.text, [](std::string_view) { return std::nullopt; });
			shown = std::max(shown, std::clamp(1 + left / kBoxFades, 0.0f, 1.0f));
			if (left <= 0) {
				gone += laid.lines;
				continue;
			}
			below += laid.lines;
			const float x = (box.left + box.inside) * kUnits, y = (box.lowest - kStep * (static_cast<float>(below) - 1)) * kUnits;
			ui::Draw draw{font.texture, formats::Color{0xD7, 0xEF, 0xFE, static_cast<std::uint8_t>(kAlpha * std::clamp(left / kFades, 0.0f, 1.0f))}, {}};
			for (const ui::PlacedGlyph &placed : laid.glyphs) {
				const auto &[low, high] = font.glyphs[placed.glyph].corners;
				rectangle(draw, {x + placed.x + low.x, y + placed.y + low.y, low.u, low.v}, {x + placed.x + high.x, y + placed.y + high.y, high.u, high.v});
			}
			if (!draw.vertices.empty()) {
				texts.push_back(std::move(draw));
			}
		}
		if (shown <= 0) {
			continue;
		}
		// That at the bottom grows, for more than three lines.
		const auto lines = static_cast<float>(std::max<std::size_t>(below > 0 ? below : gone, 3));
		const float high = top ? 0 : box.bottom - 14 - kStep * lines;
		ui::Draw back{std::nullopt, formats::Color{0, 0, 0, static_cast<std::uint8_t>(kBoxAlpha * shown)}, {}};
		rectangle(back, {box.left * kUnits, high * kUnits, 0, 0}, {box.right * kUnits, box.bottom * kUnits, 0, 0});
		out.push_back(std::move(back));
		std::ranges::move(texts | std::views::reverse, std::back_inserter(out));
	}
	return out;
}

ui::Draw drawWhite(float share) {
	constexpr float kWide = 480 * 20, kHigh = 272 * 20;
	return {std::nullopt, formats::Color{255, 255, 255, static_cast<std::uint8_t>(std::clamp(share, 0.0f, 1.0f) * 255)}, {{0, 0, 0, 0}, {kWide, 0, 0, 0}, {kWide, kHigh, 0, 0}, {0, 0, 0, 0}, {kWide, kHigh, 0, 0}, {0, kHigh, 0, 0}}};
}

ui::Draw drawStep(float x, float y, float away, float along, bool last) {
	// By eye, after pictures of it.
	constexpr float kHalf = 0.9f, kScale = 377, kThick = 0.2f, kUnits = 20;
	const auto mixed = [&](float from, float to) { return static_cast<std::uint8_t>(from + (to - from) * along); };
	ui::Draw out{std::nullopt, last ? formats::Color{0xFF, 0, 0, 220} : formats::Color{mixed(0xF0, 0xFF), mixed(0xA0, 0x20), mixed(0x28, 0), 170}, {}};
	const float half = std::clamp(kHalf * kScale / std::max(away, 1.0f), 1.5f, 14.0f) * (last ? 0.6f : 1);
	const auto box = [&](float left, float top, float right, float bottom) {
		for (const auto &[px, py] : {std::pair{left, top}, std::pair{right, top}, std::pair{right, bottom}, std::pair{left, top}, std::pair{right, bottom}, std::pair{left, bottom}}) {
			out.vertices.push_back({(x + px) * kUnits, (y + py) * kUnits, 0, 0});
		}
	};
	if (last) {
		box(-half, -half, half, half);
		return out;
	}
	const float thick = std::max(half * kThick, 0.5f), in = half - thick;
	box(-half, -half, half, -in);
	box(-half, in, half, half);
	box(-half, -in, -in, in);
	box(in, -in, half, in);
	return out;
}

std::string inMetres(float away) {
	std::array<char, 32> text{};
	std::snprintf(text.data(), text.size(), "%.1fm", static_cast<double>(away / kMetre));
	return text.data();
}

std::vector<ui::Draw> drawMark(const formats::MovieLibrary &library, std::string_view name, float away, float x, float y) {
	std::vector<ui::Draw> out;
	if (x < -kEdge || x > 480 + kEdge || y < -kEdge || y > kBottom.lowest + kEdge) {
		return out;
	}
	std::array<char, 32> metres{};
	std::snprintf(metres.data(), metres.size(), "%.1f m", static_cast<double>(away / kMetre));
	// On whole pixels, as the game has it.
	x = std::round(x);
	y = std::round(y);
	for (const auto &[text, up] : {std::pair{name, -kOver}, std::pair{std::string_view(metres.data()), kUnder}}) {
		if (ui::Draw draw = centred(library, x, y + up, text, kMark); !draw.vertices.empty()) {
			out.push_back(std::move(draw));
		}
	}
	return out;
}

}  // namespace socom::hud
