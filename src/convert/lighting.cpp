#include "convert/lighting.h"

#include <algorithm>
#include <cmath>

namespace socom::convert {

namespace {

int byteOf(float value) { return static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255)); }

}  // namespace

LightTerms lightTerms(const formats::Universe &universe, const std::array<std::uint8_t, 4> &material, float brightness) {
	LightTerms out;
	// The hardware multiplies 8-bit colors as odd numbers of 9 bits.
	const auto odd = [](int v) { return 2 * v + 1; };
	const int scale = byteOf(brightness);
	for (std::size_t n = 0; n < out.lights.size(); ++n) {
		out.lights[n].direction = universe.lights[n].direction;
		for (std::size_t i = 0; i < 3; ++i) {
			out.lights[n].color[i] = static_cast<float>(odd(byteOf(universe.lights[n].color[i])) * odd(scale));
		}
	}
	for (std::size_t i = 0; i < 3; ++i) {
		out.ambient[i] = odd(byteOf(universe.ambient[i])) * odd(material[i]) / 1024;
	}
	return out;
}

std::array<std::uint8_t, 3> light(const formats::Universe &universe, const std::array<float, 3> &normal,
								  const std::array<std::uint8_t, 4> &material, float brightness) {
	const auto dot = [](const std::array<float, 3> &a, const std::array<float, 3> &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
	const float size = std::sqrt(dot(normal, normal));
	std::array<float, 2> facing{};
	for (std::size_t n = 0; n < facing.size(); ++n) {
		const auto &direction = universe.lights[n].direction;
		const float product = size * std::sqrt(dot(direction, direction));
		facing[n] = product > 0 ? std::max(dot(normal, direction) / product, 0.0f) : 0;
	}
	const LightTerms terms = lightTerms(universe, material, brightness);
	std::array<std::uint8_t, 3> out{};
	for (std::size_t i = 0; i < 3; ++i) {
		int sum = terms.ambient[i];
		for (std::size_t n = 0; n < terms.lights.size(); ++n) {
			sum += static_cast<int>(terms.lights[n].color[i] * facing[n] / 1024);
		}
		out[i] = static_cast<std::uint8_t>(std::min(sum, 255));
	}
	return out;
}

}  // namespace socom::convert
