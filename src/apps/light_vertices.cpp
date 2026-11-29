// Lights normals read from standard input, for tools/harness/compare_lighting.py. First the universe (two directions
// toward the lights, two colors, the ambient color), the material and the brightness, then one normal a line.
#include <cstdio>
#include <iostream>

#include "convert/lighting.h"

using namespace socom;

int main() {
	formats::Universe universe;
	const auto read = [](std::array<float, 3> &v) { std::cin >> v[0] >> v[1] >> v[2]; };
	read(universe.lights[0].direction);
	read(universe.lights[1].direction);
	read(universe.lights[0].color);
	read(universe.lights[1].color);
	read(universe.ambient);
	std::array<float, 3> material{}, normal{};
	read(material);
	float brightness = 0;
	std::cin >> brightness;
	const std::array<std::uint8_t, 4> color{static_cast<std::uint8_t>(material[0]), static_cast<std::uint8_t>(material[1]),
											static_cast<std::uint8_t>(material[2]), 255};
	while (read(normal), std::cin) {
		const auto out = convert::light(universe, normal, color, brightness);
		std::printf("%u %u %u\n", out[0], out[1], out[2]);
	}
	return 0;
}
