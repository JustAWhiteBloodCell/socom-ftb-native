// Draws the test cube once in each mode, without a window, and writes accurate.ppm and enhanced.ppm.
#include <cstdio>
#include <fstream>
#include <string>

#include "cube.h"
#include "render/renderer.h"

using namespace socom;

namespace {

std::expected<void, render::Error> shoot(const render::Device &device, const render::Settings &settings, float angle,
										 const std::string &path) {
	auto renderer = render::Renderer::create(device, settings);
	if (!renderer) {
		return std::unexpected(renderer.error());
	}
	const auto pattern = renderer->makeTexture(cube::makePattern(), {});
	if (!pattern) {
		return std::unexpected(pattern.error());
	}
	const cube::Cube shape = cube::makeCube();
	const render::Batch batch{0, static_cast<std::uint32_t>(shape.indices.size()), {.texture = &*pattern}};
	const auto picture =
		renderer->render({shape.vertices, shape.indices, cube::makeTransform(angle), {0.05f, 0.06f, 0.08f, 1}, {&batch, 1}, {}});
	if (!picture) {
		return std::unexpected(picture.error());
	}
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << picture->extent.width << ' ' << picture->extent.height << "\n255\n";
	for (std::size_t i = 0; i < picture->rgba.size(); i += 4) {
		for (std::size_t channel = 0; channel < 3; ++channel) {
			out.put(static_cast<char>(picture->rgba[i + channel]));
		}
	}
	if (!out.flush()) {
		return std::unexpected(render::Error{path + ": cannot write"});
	}
	std::printf("%s: %ux%u, %u samples\n", path.c_str(), picture->extent.width, picture->extent.height, renderer->samples());
	return {};
}

}  // namespace

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: socom_shots DIRECTORY\n");
		return 1;
	}
	const std::string directory = argv[1];
	const auto device = render::Device::create({.instanceExtensions = {}});
	if (!device) {
		std::fprintf(stderr, "%s\n", device.error().message.c_str());
		return 1;
	}
	for (const auto &[name, settings] : {std::pair{"accurate", render::Settings::accurate()}, {"enhanced", render::Settings::enhanced()}}) {
		if (auto done = shoot(**device, settings, 0.7f, directory + "/" + name + ".ppm"); !done) {
			std::fprintf(stderr, "%s\n", done.error().message.c_str());
			return 1;
		}
	}
	return 0;
}
