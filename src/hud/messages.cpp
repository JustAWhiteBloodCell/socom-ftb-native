#include "hud/messages.h"

#include <algorithm>

#include "hud/map.h"

namespace socom::hud {

namespace {

constexpr float kSeen = 6, kFades = 1, kAlpha = 249;
constexpr float kMiddle = 240, kLowest = 264, kStep = 12;  // pixels
constexpr float kUnits = 20;                               // of a pixel
constexpr std::size_t kMost = 6;                           // ours

}  // namespace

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
		ui::Draw draw = drawText(library, 0, 0, kLowest - kStep * static_cast<float>(messages.size() - 1 - i), messages[i].text, color);
		if (draw.vertices.empty()) {
			continue;
		}
		const auto [first, last] = std::ranges::minmax(draw.vertices, {}, &ui::Vertex::x);
		const float shift = kMiddle * kUnits - (first.x + last.x) / 2;
		for (ui::Vertex &vertex : draw.vertices) {
			vertex.x += shift;
		}
		out.push_back(std::move(draw));
	}
	return out;
}

}  // namespace socom::hud
