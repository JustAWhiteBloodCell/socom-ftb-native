#include "overlay.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <format>

#include "sim/rules.h"

namespace socom::apps {

namespace {

using Rows = std::array<std::uint8_t, 7>;
struct Sign {
	char character;
	Rows rows;
};
constexpr Rows kUnknown{0x1F, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1F};
constexpr std::array kSigns{
	Sign{' ', {}},
	Sign{'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}}, Sign{'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
	Sign{'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}}, Sign{'D', {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}},
	Sign{'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}}, Sign{'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
	Sign{'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}}, Sign{'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
	Sign{'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}}, Sign{'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
	Sign{'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}}, Sign{'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
	Sign{'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}}, Sign{'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
	Sign{'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, Sign{'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
	Sign{'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}}, Sign{'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
	Sign{'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}}, Sign{'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
	Sign{'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, Sign{'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
	Sign{'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}}, Sign{'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
	Sign{'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}}, Sign{'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
	Sign{'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, Sign{'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
	Sign{'2', {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}}, Sign{'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
	Sign{'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, Sign{'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
	Sign{'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, Sign{'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
	Sign{'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, Sign{'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
	Sign{'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}}, Sign{',', {0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08}},
	Sign{':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}}, Sign{'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
	Sign{'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}}, Sign{'/', {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}},
	Sign{'(', {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}}, Sign{')', {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}},
	Sign{'_', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}}, Sign{'%', {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}},
	Sign{'?', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}},
};

constexpr float kColumn = 6, kLine = 9, kMargin = 4;
constexpr std::size_t kColumns = 76;  // as many as fit in the width
constexpr std::array<std::uint8_t, 4> kPanel{0, 0, 0, 160}, kInk{255, 255, 255, 255};

std::string_view nameOf(sim::Stance stance) {
	switch (stance) {
	case sim::Stance::Crouching: return "crouching";
	case sim::Stance::Prone: return "prone";
	default: return "standing";
	}
}

std::string_view onOff(bool on) { return on ? "on" : "off"; }

// So that it never reads -0.0.
float tidy(float value) { return std::abs(value) < 0.005f ? 0 : value; }

}  // namespace

std::array<std::uint8_t, 7> signOf(char character) {
	const char capital = character >= 'a' && character <= 'z' ? static_cast<char>(character - 'a' + 'A') : character;
	const auto found = std::ranges::find(kSigns, capital, &Sign::character);
	return found == kSigns.end() ? kUnknown : found->rows;
}

std::vector<std::string> describe(const Facts &facts) {
	const sim::Player &p = facts.player;
	constexpr float kDegrees = 57.29578f;
	float facing = std::fmod(p.yaw * kDegrees, 360.0f);
	facing = facing < 0 ? facing + 360 : facing;
	const bool accurate = facts.settings == render::Settings::accurate(), enhanced = facts.settings == render::Settings::enhanced();
	std::vector<std::string> lines;
	lines.push_back(facts.level);
	lines.push_back(std::format("at {:.2f} {:.2f} {:.2f}  facing {:.1f}  pitch {:.1f}", tidy(p.position[0]), tidy(p.position[1]), tidy(p.position[2]),
								facing, tidy(p.pitch * kDegrees)));
	lines.push_back(std::format("camera {:.2f} {:.2f} {:.2f}", tidy(facts.eye[0]), tidy(facts.eye[1]), tidy(facts.eye[2])));
	lines.push_back(std::format("speed {:.1f}  ahead {:.1f}  right {:.1f}  fall {:.1f}  slide {:.1f}", std::hypot(p.velocity[0], p.velocity[1]), tidy(-p.velocity[1]),
								tidy(p.velocity[0]), tidy(p.fall), tidy(p.slide)));
	lines.push_back(std::format("{}{}, {}", nameOf(p.stance), p.change > 0 ? std::format(" to {}", nameOf(p.next)) : std::string(), p.grounded ? "on the ground" : "in the air"));
	lines.push_back(std::format("step aside {}  target lock {}  look around {}", onOff(sim::sideways(facts.input)), onOff(facts.input.lock), onOff(p.freeLook)));
	lines.push_back(std::format("stick {:.2f} {:.2f}{}", tidy(sim::deflection(facts.input.stickX)), tidy(-sim::deflection(facts.input.stickY)),
								facts.input.twoSticks ? std::format("  look {:.2f} {:.2f}", tidy(0.01f * facts.input.lookX), tidy(0.01f * facts.input.lookY)) : std::string()));
	lines.push_back(std::format("look {}  {}x{}  antialiasing {}  smooth {}  depth {}", accurate ? "accurate" : enhanced ? "enhanced" : "custom", facts.extent.width,
								facts.extent.height, facts.samples > 1 ? std::format("{}x", facts.samples) : std::string("off"), onOff(facts.settings.smoothUpscale),
								facts.settings.fineDepth ? "fine" : "16 bit"));
	lines.push_back(facts.fog && facts.fog->end > facts.fog->start ? std::format("fog {:.0f} to {:.0f}", facts.fog->start, facts.fog->end) : "fog off");
	lines.push_back(std::format("game speed {:g}x  tick {}  time {:.1f} s{}", facts.speed, facts.tick, static_cast<double>(facts.tick) * static_cast<double>(sim::rules::kStep),
								facts.framesPerSecond ? std::format("  {:.0f} pictures/s", *facts.framesPerSecond) : std::string()));
	if (!facts.objectives.empty()) {
		std::string text = facts.over ? "mission over, objectives" : "objectives";
		for (const auto &[which, name] : {std::pair{sim::Standing::Active, "active"}, std::pair{sim::Standing::Done, "done"}, std::pair{sim::Standing::Failed, "failed"}}) {
			if (std::ranges::contains(facts.objectives, which)) {
				text += std::format("  {}", name);
			}
			for (std::size_t i = 0; i < facts.objectives.size(); ++i) {
				text += facts.objectives[i] == which ? std::format(" {}", i + 1) : "";
			}
		}
		lines.push_back(text);
	}
	lines.push_back(facts.device);
	lines.emplace_back("F1 hides this");
	return lines;
}

Flat darken(float seconds) {
	constexpr float kFrom = 2.5f, kFor = 3;
	const float dark = std::clamp((seconds - kFrom) / kFor, 0.0f, 1.0f);
	Flat out;
	if (dark > 0) {
		const std::array<std::uint8_t, 4> color{0, 0, 0, static_cast<std::uint8_t>(std::lround(dark * 255))};
		out.vertices = {{{-1, -1, 0}, color}, {{1, -1, 0}, color}, {{1, 1, 0}, color}, {{-1, 1, 0}, color}};
		out.indices = {0, 1, 2, 0, 2, 3};
	}
	return out;
}

std::optional<std::size_t> lineAt(const std::vector<std::string> &lines, float x, float y) {
	const float row = (y - 2 * kMargin) / kLine, column = (x - 2 * kMargin) / kColumn;
	if (!(row >= 0) || !(row < static_cast<float>(lines.size())) || !(column >= 0)) {
		return std::nullopt;
	}
	const auto at = static_cast<std::size_t>(row);
	return column < static_cast<float>(std::min(lines[at].size(), kColumns)) ? std::optional(at) : std::nullopt;
}

Flat layOut(const std::vector<std::string> &lines) {
	Flat out;
	if (lines.empty()) {
		return out;
	}
	const auto box = [&](float x0, float y0, float x1, float y1, const std::array<std::uint8_t, 4> &color) {
		const auto base = static_cast<std::uint32_t>(out.vertices.size());
		constexpr auto kWidth = static_cast<float>(render::kPspScreen.width), kHeight = static_cast<float>(render::kPspScreen.height);
		const float left = x0 / kWidth * 2 - 1, right = x1 / kWidth * 2 - 1, top = y0 / kHeight * 2 - 1, bottom = y1 / kHeight * 2 - 1;
		out.vertices.insert(out.vertices.end(), {{{left, top, 0}, color}, {{right, top, 0}, color}, {{right, bottom, 0}, color}, {{left, bottom, 0}, color}});
		for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
			out.indices.push_back(base + i);
		}
	};
	std::size_t columns = 0;
	for (const std::string &line : lines) {
		columns = std::max(columns, std::min(line.size(), kColumns));
	}
	box(kMargin, kMargin, 3 * kMargin + kColumn * static_cast<float>(columns), 3 * kMargin + kLine * static_cast<float>(lines.size()), kPanel);
	for (std::size_t row = 0; row < lines.size(); ++row) {
		for (std::size_t column = 0; column < std::min(lines[row].size(), kColumns); ++column) {
			const auto sign = signOf(lines[row][column]);
			const float left = 2 * kMargin + kColumn * static_cast<float>(column), top = 2 * kMargin + 1 + kLine * static_cast<float>(row);
			for (std::size_t y = 0; y < sign.size(); ++y) {
				// One box for pixels that are next to each other.
				for (unsigned x = 0; x < 5; ++x) {
					const unsigned first = x;
					while (x < 5 && (sign[y] >> (4 - x) & 1) != 0) {
						++x;
					}
					if (x > first) {
						const float at = top + static_cast<float>(y);
						box(left + static_cast<float>(first), at, left + static_cast<float>(x), at + 1, kInk);
					}
				}
			}
		}
	}
	return out;
}

}  // namespace socom::apps
