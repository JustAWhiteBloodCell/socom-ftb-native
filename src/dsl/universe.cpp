#include "dsl/universe.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstdio>

namespace socom::dsl {

namespace {

// docs/re/lighting.md and fog.md: three lights' directions at 40, 50, 60 and colors at 70, 80, 90; the ambient color at A0; at
// 180 the place of an object, with the fog's color at 160 of it, where it ends at 1AC and 1B8, how far is drawn at 1B0 (guess),
// and where it starts at 1B4.
constexpr std::array<std::size_t, 3> kDirections{0x40, 0x50, 0x60}, kColors{0x70, 0x80, 0x90};
constexpr std::size_t kAmbient = 0xA0, kFogObject = 0x180, kFogColor = 0x160, kFogEnd = 0x1AC, kFar = 0x1B0, kFogStart = 0x1B4, kFogEndAgain = 0x1B8;

float floatAt(std::span<const std::byte> bytes, std::size_t at) {
	std::uint32_t value = 0;
	for (std::size_t i = 0; i < 4; ++i) {
		value |= static_cast<std::uint32_t>(bytes[at + i]) << (8 * i);
	}
	return std::bit_cast<float>(value);
}

void putFloat(std::vector<std::byte> &bytes, std::size_t at, float value) {
	const auto bits = std::bit_cast<std::uint32_t>(value);
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(bits >> (8 * i));
	}
}

// As few digits as read back to the same float, without an exponent, which the language has no way to write.
std::string text(float value) {
	std::array<char, 64> out{};
	const auto [end, error] = std::to_chars(out.data(), out.data() + out.size(), value, std::chars_format::fixed);
	return error == std::errc{} ? std::string(out.data(), end) : "0";
}

std::string three(std::span<const std::byte> bytes, std::size_t at) {
	return "(" + text(floatAt(bytes, at)) + ", " + text(floatAt(bytes, at + 4)) + ", " + text(floatAt(bytes, at + 8)) + ")";
}

std::optional<std::size_t> fogAt(std::span<const std::byte> entry) {
	if (entry.size() < kFogObject + 4) {
		return std::nullopt;
	}
	std::uint32_t place = 0;
	for (std::size_t i = 0; i < 4; ++i) {
		place |= static_cast<std::uint32_t>(entry[kFogObject + i]) << (8 * i);
	}
	if (place == 0 || place > entry.size() || entry.size() - place < kFogEndAgain + 4) {
		return std::nullopt;
	}
	return place;
}

}  // namespace

std::expected<std::string, std::string> decompileUniverse(std::span<const std::byte> entry, const std::string &game, const std::string &base, const Pin &pin) {
	if (entry.size() < kAmbient + 12) {
		return std::unexpected("shorter than its lights");
	}
	std::string out = "socom-mission 1\ngame " + game + "\nbase \"" + base + "\"\npin " + pin.file + " " + pin.entry + " " + pin.type + " " + pin.hash + "\n\n";
	for (std::size_t i = 0; i < kDirections.size(); ++i) {
		out += "light " + std::to_string(i + 1) + " toward " + three(entry, kDirections[i]) + " color " + three(entry, kColors[i]) + "\n";
	}
	out += "ambient " + three(entry, kAmbient) + "\n";
	if (const auto fog = fogAt(entry)) {
		out += "fog from " + text(floatAt(entry, *fog + kFogStart)) + " to " + text(floatAt(entry, *fog + kFogEnd)) + " color " + three(entry, *fog + kFogColor) + " far " +
			   text(floatAt(entry, *fog + kFar)) + "\n";
	}
	return out;
}

namespace {

class Reader {
public:
	explicit Reader(Messages &messages) : messages_(messages) {}

	std::optional<float> number(const Item &item) {
		float value = 0;
		const char *begin = item.text.data(), *end = item.text.data() + item.text.size();
		const auto [stop, error] = std::from_chars(begin, end, value);
		if (item.kind != Item::Kind::Number || error != std::errc{} || stop != end) {
			messages_.error(item.place, "a number, as 0.5 or -12");
			return std::nullopt;
		}
		return value;
	}

	std::optional<std::array<float, 3>> three(const Item &item) {
		if (item.kind != Item::Kind::Tuple || item.elements.size() != 3 || std::ranges::any_of(item.elements, [](const auto &e) { return e.size() != 1; })) {
			messages_.error(item.place, "three numbers, as (1, 0.5, -2)");
			return std::nullopt;
		}
		std::array<float, 3> out{};
		for (std::size_t i = 0; i < 3; ++i) {
			out[i] = number(item.elements[i][0]).value_or(0);
		}
		return out;
	}

	void put(std::vector<std::byte> &bytes, std::size_t at, const std::optional<std::array<float, 3>> &values) {
		if (values) {
			for (std::size_t i = 0; i < 3; ++i) {
				putFloat(bytes, at + 4 * i, (*values)[i]);
			}
		}
	}

	std::optional<std::vector<std::byte>> run(const Mission &mission, std::span<const std::byte> base) {
		if (base.size() < kAmbient + 12) {
			messages_.error({}, "the base's entry is shorter than its lights");
			return std::nullopt;
		}
		std::vector<std::byte> out(base.begin(), base.end());
		for (const Form &form : mission.forms) {
			const auto &items = form.items;
			if (items.empty() || items[0].is("socom") || items[0].is("game") || items[0].is("base") || items[0].is("pin") || items[0].is("names") || items[0].is("text")) {
				continue;
			}
			// light N toward (x, y, z) color (r, g, b)
			if (items.size() == 6 && items[0].is("light") && items[2].is("toward") && items[4].is("color")) {
				const auto which = number(items[1]);
				if (!which || (*which != 1 && *which != 2 && *which != 3)) {
					messages_.error(items[1].place, "a light is 1, 2 or 3");
					continue;
				}
				const auto index = static_cast<std::size_t>(*which) - 1;
				put(out, kDirections[index], three(items[3]));
				put(out, kColors[index], three(items[5]));
				continue;
			}
			if (items.size() == 2 && items[0].is("ambient")) {
				put(out, kAmbient, three(items[1]));
				continue;
			}
			// fog from START to END color (r, g, b) far FAR
			if (items.size() == 9 && items[0].is("fog") && items[1].is("from") && items[3].is("to") && items[5].is("color") && items[7].is("far")) {
				const auto fog = fogAt(out);
				if (!fog) {
					messages_.error(items[0].place, "the base's entry has no fog");
					continue;
				}
				const auto start = number(items[2]), end = number(items[4]), far = number(items[8]);
				if (start && end && far && !(*start < *end && *end <= *far)) {
					messages_.error(items[2].place, "the fog starts before it ends, and ends no farther than what is drawn");
				}
				putFloat(out, *fog + kFogStart, start.value_or(0));
				putFloat(out, *fog + kFogEnd, end.value_or(0));
				putFloat(out, *fog + kFogEndAgain, end.value_or(0));
				putFloat(out, *fog + kFar, far.value_or(0));
				put(out, *fog + kFogColor, three(items[6]));
				continue;
			}
			messages_.error(form.place, "light N toward (X, Y, Z) color (R, G, B), ambient (R, G, B), or fog from START to END color (R, G, B) far FAR");
		}
		if (messages_.failed()) {
			return std::nullopt;
		}
		return out;
	}

private:
	Messages &messages_;
};

}  // namespace

std::optional<std::vector<std::byte>> compileUniverse(const Mission &mission, std::span<const std::byte> base, Messages &messages) { return Reader(messages).run(mission, base); }

}  // namespace socom::dsl
