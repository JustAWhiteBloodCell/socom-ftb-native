#include "formats/universe.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kBlock = 0x40;  // where the lights start
constexpr std::size_t kColors = 0x70;
constexpr std::size_t kAmbient = 0xA0;
constexpr std::size_t kEnd = 0xB0;

// Where an object starts, and in it.
constexpr std::size_t kObject = 0x180;
constexpr std::size_t kFogColor = 0x160, kFogFar = 0x1AC, kFogStart = 0x1B4, kFogEnd = 0x1B8;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "universe: " + what}; }

std::array<float, 3> readVector(std::span<const std::byte> bytes, std::size_t at) {
	return {std::bit_cast<float>(le32(bytes, at)), std::bit_cast<float>(le32(bytes, at + 4)), std::bit_cast<float>(le32(bytes, at + 8))};
}

bool isColor(const std::array<float, 3> &c) {
	return std::ranges::all_of(c, [](float v) { return v >= 0 && v <= 1; });
}

// The level's entries have it. What is in its place in others is not fog, and shows as values that make no sense.
std::optional<Fog> readFog(std::span<const std::byte> entry) {
	if (entry.size() < kObject + 4) {
		return std::nullopt;
	}
	const std::size_t object = le32(entry, kObject);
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
	if (entry.size() < kEnd) {
		return std::unexpected(corrupt("shorter than its lights"));
	}
	if (le32(entry, 4) != kBlock) {
		return std::unexpected(Error{ErrorCode::Unsupported, "universe: not the known layout"});
	}
	Universe out;
	out.ambient = readVector(entry, kAmbient);
	bool good = isColor(out.ambient);
	for (std::size_t i = 0; i < out.lights.size(); ++i) {
		Light &light = out.lights[i];
		light.direction = readVector(entry, kBlock + 16 * i);
		light.color = readVector(entry, kColors + 16 * i);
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
	out.fog = readFog(entry);
	return out;
}

}  // namespace socom::formats
