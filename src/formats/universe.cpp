#include "formats/universe.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

// Word 4 says where the lights start: 40 on FTB2, 10 on FTB1. Their colors and the ambient follow at the same
// distances on both (docs/re/lighting.md).
constexpr std::size_t kFirstDisc = 0x10, kSecondDisc = 0x40;  // where FTB1 and FTB2 start them
constexpr std::size_t kColors = 0x30;
constexpr std::size_t kAmbient = 0x60;
constexpr std::size_t kEnd = 0x70;

// Where the word that says where an object starts is, after the lights' start, and in that object.
constexpr std::size_t kObject = 0x140;
constexpr std::size_t kFogColor = 0x160, kFogFar = 0x1AC, kFogStart = 0x1B4, kFogEnd = 0x1B8;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "universe: " + what}; }

std::array<float, 3> readVector(std::span<const std::byte> bytes, std::size_t at) {
	return {std::bit_cast<float>(le32(bytes, at)), std::bit_cast<float>(le32(bytes, at + 4)), std::bit_cast<float>(le32(bytes, at + 8))};
}

bool isColor(const std::array<float, 3> &c) {
	return std::ranges::all_of(c, [](float v) { return v >= 0 && v <= 1; });
}

// The level's entries have it. What is in its place in others is not fog, and shows as values that make no sense.
std::optional<Fog> readFog(std::span<const std::byte> entry, std::size_t block) {
	if (entry.size() < block + kObject + 4) {
		return std::nullopt;
	}
	const std::size_t object = le32(entry, block + kObject);
	if (object > entry.size() || entry.size() - object < kFogEnd) {
		return std::nullopt;
	}
	const auto number = [&](std::size_t at) { return std::bit_cast<float>(le32(entry, object + at)); };
	const Fog fog{readVector(entry, object + kFogColor), number(kFogStart), number(kFogFar)};
	if (!isColor(fog.color) || !(fog.start >= 0) || !(fog.end > fog.start) || !std::isfinite(fog.end)) {
		return std::nullopt;
	}
	return fog;
}

}  // namespace

std::expected<Universe, Error> parseUniverse(std::span<const std::byte> entry) {
	if (entry.size() < 8) {
		return std::unexpected(corrupt("shorter than its lights"));
	}
	const std::size_t block = le32(entry, 4);
	if (block != kFirstDisc && block != kSecondDisc) {
		return std::unexpected(Error{ErrorCode::Unsupported, "universe: not the known layout"});
	}
	if (entry.size() < block + kEnd) {
		return std::unexpected(corrupt("shorter than its lights"));
	}
	Universe out;
	out.ambient = readVector(entry, block + kAmbient);
	bool good = isColor(out.ambient);
	for (std::size_t i = 0; i < out.lights.size(); ++i) {
		Light &light = out.lights[i];
		light.direction = readVector(entry, block + 16 * i);
		light.color = readVector(entry, block + kColors + 16 * i);
		float length = 0;
		for (float &v : light.direction) {
			v = -v;  // stored as the way the light goes
			length += v * v;
		}
		good &= isColor(light.color) && std::isfinite(length) && length > 0;
	}
	if (!good) {
		return std::unexpected(corrupt("light"));
	}
	out.fog = readFog(entry, block);
	return out;
}

}  // namespace socom::formats
