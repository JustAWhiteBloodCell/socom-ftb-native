// Decodes one texture record from a file to raw RGBA, for tools/harness/compare_pixels.py.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

#include "formats/pixels.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 3) {
		std::fprintf(stderr, "usage: texture_decode RECORD OUTPUT\n");
		return 1;
	}
	std::ifstream in(argv[1], std::ios::binary);
	const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
	const auto record = std::as_bytes(std::span(bytes));
	const auto texture = formats::parseTexture(record);
	const auto rgba = texture ? formats::decodePixels(*texture, record) : std::unexpected(texture.error());
	if (!rgba) {
		std::fprintf(stderr, "%s\n", rgba.error().message.c_str());
		return 1;
	}
	std::ofstream out(argv[2], std::ios::binary);
	for (const std::uint8_t value : *rgba) {
		out.put(static_cast<char>(value));
	}
	return out.flush() ? 0 : 1;
}
