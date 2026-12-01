#include "hud/messages.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "hud/map.h"

namespace socom::hud {

namespace {

constexpr float kSeen = 6, kFades = 1, kAlpha = 249;
constexpr float kMiddle = 240, kLowest = 264, kStep = 12;  // pixels
constexpr float kUnits = 20;                               // of a pixel
constexpr std::size_t kMost = 6;                           // ours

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

void pass(std::vector<Message> &messages, float seconds, std::span<const std::string> more) {
	for (Message &message : messages) {
		message.age += seconds;
	}
	std::erase_if(messages, [](const Message &message) { return message.age >= kSeen; });
	for (const std::string &text : more) {
		messages.push_back({text, 0});
	}
	if (messages.size() > kMost) {
		messages.erase(messages.begin(), messages.end() - static_cast<std::ptrdiff_t>(kMost));
	}
}

std::vector<ui::Draw> drawMessages(const formats::MovieLibrary &library, std::span<const Message> messages) {
	std::vector<ui::Draw> out;
	for (std::size_t i = 0; i < messages.size(); ++i) {
		const float left = std::clamp((kSeen - messages[i].age) / kFades, 0.0f, 1.0f);
		const formats::Color color{0xD7, 0xEF, 0xFE, static_cast<std::uint8_t>(kAlpha * left)};
		ui::Draw draw = centred(library, kMiddle, kLowest - kStep * static_cast<float>(messages.size() - 1 - i), messages[i].text, color);
		if (draw.vertices.empty()) {
			continue;
		}
		out.push_back(std::move(draw));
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
	if (x < -kEdge || x > 2 * kMiddle + kEdge || y < -kEdge || y > kLowest + kEdge) {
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
