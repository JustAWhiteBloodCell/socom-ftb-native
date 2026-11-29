// Draws movies of the interface as they are at one moment, without a window: for looking at, and for tools/harness/compare_ui.py.
//
// STILL is a text file. Movies are drawn over each other in its order:
//     movie NAME FRAME       NAME without .swf, or its hash as 8 digits
//     clip PATH FRAME ALPHA  of the movie before, by depths as in 3/1. 256 is 1
//     value VARIABLE TEXT    of the movie before
#include <zlib.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "assets/interface.h"
#include "render/renderer.h"
#include "ui/still.h"

using namespace socom;

namespace {

struct Shown {
	std::uint32_t hash = 0;
	ui::Still still;
};

std::uint32_t hashOf(const std::string &name) {
	if (name.size() == 8 && name.find_first_not_of("0123456789ABCDEF") == std::string::npos) {
		return static_cast<std::uint32_t>(std::stoul(name, nullptr, 16));
	}
	const std::string full = name + ".swf";
	return static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(full.data()), full.size()));
}

std::expected<std::vector<Shown>, std::string> readStill(const std::string &path) {
	std::ifstream in(path);
	std::vector<Shown> out;
	std::string line;
	while (std::getline(in, line)) {
		std::istringstream words(line);
		std::string kind, name;
		words >> kind >> name;
		if (kind != "movie" && out.empty()) {
			return std::unexpected(path + ": no movie yet: " + line);
		}
		if (kind == "value") {
			words.get();
			std::getline(words, out.back().still.values[name]);
			continue;
		}
		std::uint16_t frame = 0;
		if (!(words >> frame) || (kind != "movie" && kind != "clip")) {
			return std::unexpected(path + ": " + line);
		}
		if (kind == "movie") {
			out.push_back({hashOf(name), {}});
			out.back().still.frame = frame;
		} else {
			ui::ClipState state{frame, 256};
			if (!(words >> state.alpha)) {
				return std::unexpected(path + ": " + line);
			}
			out.back().still.clips[name] = state;
		}
	}
	if (out.empty()) {
		return std::unexpected(path + ": no movie");
	}
	return out;
}

std::expected<void, std::string> writePicture(const std::string &path, const render::Picture &picture) {
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << picture.extent.width << ' ' << picture.extent.height << "\n255\n";
	for (std::size_t i = 0; i < picture.rgba.size(); i += 4) {
		out.write(reinterpret_cast<const char *>(picture.rgba.data() + i), 3);
	}
	return out.flush() ? std::expected<void, std::string>{} : std::unexpected(path + ": cannot write");
}

std::expected<void, std::string> shoot(const assets::Screens &screens, const std::vector<ui::Draw> &draws, const render::Settings &settings,
									   const std::string &path) {
	const auto device = render::Device::create({.instanceExtensions = {}});
	if (!device) {
		return std::unexpected(device.error().message);
	}
	auto renderer = render::Renderer::create(**device, settings);
	if (!renderer) {
		return std::unexpected(renderer.error().message);
	}
	std::vector<render::Texture> textures;
	for (const auto &[picture, clamped] : screens.textures) {
		auto made = renderer->makeTexture({{picture.width, picture.height}, picture.rgba}, {render::Filter::Linear, clamped[0], clamped[1]});
		if (!made) {
			return std::unexpected(made.error().message);
		}
		textures.push_back(std::move(*made));
	}
	std::vector<render::Vertex> vertices;
	std::vector<std::uint32_t> indices;
	std::vector<render::Batch> batches;
	for (const ui::Draw &draw : draws) {
		const render::Material material{.texture = draw.texture ? &textures[*draw.texture] : nullptr, .blend = render::Blend::Mix, .writeDepth = false};
		batches.push_back({static_cast<std::uint32_t>(indices.size()), static_cast<std::uint32_t>(draw.vertices.size()), material});
		for (const ui::Vertex &v : draw.vertices) {
			indices.push_back(static_cast<std::uint32_t>(vertices.size()));
			vertices.push_back({{v.x / 4800 - 1, v.y / 2720 - 1, 0}, draw.color, {v.u, v.v}});
		}
	}
	constexpr render::Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
	const auto picture = renderer->render({vertices, indices, kIdentity, {0, 0, 0, 1}, batches, {}});
	if (!picture) {
		return std::unexpected(picture.error().message);
	}
	return writePicture(path, *picture);
}

int fail(const std::string &what) {
	std::fprintf(stderr, "%s\n", what.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	const std::vector<std::string> args(argv + 1, argv + argc);
	if (args.size() < 4 || args.size() > 5 || (args.size() == 5 && args[4] != "--enhanced")) {
		return fail("usage: socom_ui_shot IMAGE LIBRARY STILL PICTURE.ppm [--enhanced]\nLIBRARY: a file of the disc, as "
					"PSP_GAME/USRDIR/RUN/UI_FLASH/FLASH_SP.ZDB. Prints the draws.");
	}
	auto image = disc::openDisc(args[0]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		return fail(tree.error().message);
	}
	const char *home = std::getenv("XDG_CACHE_HOME");
	auto store = cache::Store::open((home != nullptr ? std::filesystem::path(home) : std::filesystem::temp_directory_path()) / "socom-me");
	if (!store) {
		return fail(store.error());
	}
	const auto screens = assets::loadScreens(*tree, *store, args[1]);
	const auto texts = assets::loadTexts(*tree);
	if (!screens || !texts) {
		return fail((!screens ? screens.error() : texts.error()).message);
	}
	const auto stills = readStill(args[2]);
	if (!stills) {
		return fail(stills.error());
	}
	std::vector<ui::Draw> all;
	for (const Shown &shown : *stills) {
		const auto movie = std::ranges::find(screens->library.movies, shown.hash, &formats::Movie::hash);
		if (movie == screens->library.movies.end()) {
			return fail("no such movie in the library");
		}
		auto draws = ui::drawStill(screens->library, *movie, &*texts, shown.still);
		if (!draws) {
			return fail(draws.error().message);
		}
		std::ranges::move(*draws, std::back_inserter(all));
	}
	for (const ui::Draw &draw : all) {
		std::printf("%d %d %d %d %d", draw.texture ? static_cast<int>(*draw.texture) : -1, draw.color[0], draw.color[1], draw.color[2], draw.color[3]);
		for (const ui::Vertex &v : draw.vertices) {
			std::printf(" %.3f %.3f", static_cast<double>(v.x), static_cast<double>(v.y));
		}
		std::printf("\n");
	}
	if (const auto done = shoot(*screens, all, args.size() == 5 ? render::Settings::enhanced() : render::Settings::accurate(), args[3]); !done) {
		return fail(done.error());
	}
	return 0;
}
