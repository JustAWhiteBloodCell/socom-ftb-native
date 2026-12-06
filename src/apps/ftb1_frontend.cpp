#include "ftb1_frontend.h"

#include <cstdio>
#include <fstream>
#include <set>

#include "drawable.h"
#include "ftb1_scene.h"
#include "cache/store.h"
#include "formats/source.h"
#include "formats/ui_scene.h"
#include "formats/zdb.h"
#include "game/open.h"
#include "render/backend.h"
#include "user/directories.h"

namespace socom::apps {

namespace {

// The single player scene: the title, the main menu, campaign, mission select, instant action and options.
constexpr const char *kScene = "PSP_GAME/USRDIR/RUN/UI/UISP.ZDB";
// The dialog that the game opens there first, whose scripts show the publisher's card and then the title.
constexpr const char *kFirstDialog = "dlgMenu.rdr";

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

std::string hex(std::uint32_t value) {
	std::array<char, 16> text{};
	std::snprintf(text.data(), text.size(), "%08X", value);
	return text.data();
}

// The scene's level and the scripts of its ZANM, which share the file.
struct Loaded {
	assets::Asset level;
	formats::Program program;
	std::vector<std::uint32_t> opening;  // the scripts that opening the first dialog runs
};

// What the game's variables start with: GLOBAL.ZDB's VALV entry, whose words keep the value in their low half and flags above it
// (docs/re/ftb1.md, the front end).
std::expected<std::vector<std::pair<std::uint32_t, std::uint32_t>>, std::string> startingValues(vfs::Tree &tree) {
	constexpr const char *kGlobal = "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB";
	constexpr std::uint32_t kValue = 0xFFFF;
	const vfs::Entry *file = tree.find(kGlobal);
	if (file == nullptr) {
		return std::unexpected(std::string("no ") + kGlobal + " on the disc");
	}
	formats::FileSource source(tree, *file);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(std::string(kGlobal) + ": " + zdb.error().message);
	}
	for (const formats::ZdbEntry &entry : zdb->entries()) {
		if (entry.typeName() == "VALV") {
			auto bytes = zdb->load(entry);
			auto read = bytes ? formats::parseVariables(*bytes) : std::unexpected(bytes.error());
			if (!read) {
				return std::unexpected(std::string(kGlobal) + ": " + read.error().message);
			}
			for (auto &[name, value] : *read) {
				value &= kValue;
			}
			return std::move(*read);
		}
	}
	return std::unexpected(std::string(kGlobal) + ": no variables");
}

std::expected<Loaded, std::string> load(assets::Library &library, const formats::CommandWords &commands) {
	vfs::Tree &tree = library.tree();
	const vfs::Entry *file = tree.find(kScene);
	if (file == nullptr) {
		return std::unexpected(std::string("no ") + kScene + " on the disc");
	}
	formats::FileSource source(tree, *file);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(std::string(kScene) + ": " + zdb.error().message);
	}
	std::optional<std::size_t> isle;
	std::optional<formats::Program> program;
	std::optional<std::vector<std::uint32_t>> opening;
	for (std::size_t i = 0; i < zdb->entries().size(); ++i) {
		const formats::ZdbEntry &entry = zdb->entries()[i];
		if (entry.typeName() == "ISLE" && !isle) {
			isle = i;
		} else if (entry.typeName() == "ZANM" && !program) {
			auto bytes = zdb->load(entry);
			auto read = bytes ? formats::readScene(*bytes, commands) : std::unexpected(bytes.error());
			if (!read) {
				return std::unexpected(std::string(kScene) + ", its scripts: " + read.error().message);
			}
			program = std::move(*read);
		} else if (entry.typeName() == "UI__" && !opening) {
			auto bytes = zdb->load(entry);
			auto read = bytes ? formats::dialogScripts(*bytes, kFirstDialog) : std::unexpected(bytes.error());
			if (!read) {
				return std::unexpected(std::string(kScene) + ": " + read.error().message);
			}
			opening = std::move(*read);
		}
	}
	if (!isle || !program || !opening) {
		return std::unexpected(std::string(kScene) + ": no " + (!isle ? "level" : !program ? "scripts" : "dialogs"));
	}
	// The nodes the scripts show and hide, so that the level tells which batches are theirs.
	std::set<std::uint32_t> objects;
	for (const formats::Script &script : program->scripts) {
		for (const std::uint32_t object : script.objects) {
			if (object != 0) {
				objects.insert(object);
			}
		}
	}
	auto level = library.load(kScene, *isle, std::nullopt, false, objects);
	if (!level) {
		return std::unexpected(std::string(kScene) + ": " + level.error().message);
	}
	return Loaded{std::move(*level), std::move(*program), std::move(*opening)};
}

std::expected<void, std::string> write(const render::Picture &picture, const std::string &path) {
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << picture.extent.width << ' ' << picture.extent.height << "\n255\n";
	for (std::size_t i = 0; i < picture.rgba.size(); ++i) {
		if (i % 4 != 3) {
			out.put(static_cast<char>(picture.rgba[i]));
		}
	}
	return out.flush() ? std::expected<void, std::string>() : std::unexpected(path + ": cannot write");
}

}  // namespace

render::Matrix ftb1MenuCamera() {
	// The game's projection: 2.52 high and 1.428 wide for 1 ahead, the near plane at 4 (docs/re/ftb1.md). Vulkan's clip space has y down and depth 0 to 1.
	constexpr float kHigh = 2.52f, kWide = 1.428f, kNear = 4, kFar = 8000, kBack = 21;
	constexpr float kDepth = kFar / (kFar - kNear);
	render::Matrix m{};
	m[0] = kWide;
	m[5] = -kHigh;
	m[10] = -kDepth;
	m[11] = -1;
	m[14] = kDepth * (kBack - kNear);
	m[15] = kBack;
	return m;
}

int Ftb1Frontend::run(const MenuOptions &options, overrides::Opened opened) const {
	if (!options.movie.empty() || options.boot || options.picture.empty()) {
		return fail("Fireteam Bravo's front end draws only its title yet, as a picture: --frames N --picture OUT.ppm, without a movie or --boot");
	}
	const auto directory = cache::userCacheDirectory();
	auto store = directory ? cache::Store::open(*directory) : std::unexpected(std::string("no cache directory: set XDG_CACHE_HOME or HOME"));
	if (!store) {
		return fail(store.error());
	}
	auto library = game::lookOver(std::move(opened.tree), opened.disc, *store);
	if (!library) {
		return fail(library.error().message);
	}
	const auto profile = game::profileFor(game::Title::Ftb1);
	auto loaded = load(**library, *profile->assets().readers.commands);
	if (!loaded) {
		return fail(loaded.error());
	}
	const auto values = startingValues((*library)->tree());
	if (!values) {
		return fail(values.error());
	}
	Ftb1Scene scene(loaded->program, loaded->level.apart, *values);
	if (!scene.open(loaded->opening)) {
		return fail(std::string(kScene) + ": " + kFirstDialog + " names a script that is not there");
	}
	for (long i = 0; i < options.frames; ++i) {
		scene.step();
	}

	auto device = render::Device::create({});
	if (!device) {
		return fail(device.error().message);
	}
	auto renderer = render::Renderer::create(**device, options.settings);
	auto drawable = renderer ? Drawable::make(*renderer, loaded->level) : std::unexpected(renderer.error());
	if (!drawable) {
		return fail(drawable.error().message);
	}
	const render::Matrix camera = ftb1MenuCamera();
	drawable->sort(loaded->level, eyeOf(camera));
	std::vector<render::Batch> shown;
	for (std::size_t i = 0; i < drawable->batches.size(); ++i) {
		if (scene.shown(loaded->level.model.batches[drawable->source[i]].below)) {
			shown.push_back(drawable->batches[i]);
		}
	}
	const auto drawn = renderer->render({drawable->vertices, loaded->level.model.indices, camera, {0, 0, 0, 1}, shown, {}});
	if (!drawn) {
		return fail(drawn.error().message);
	}
	if (auto written = write(*drawn, options.picture); !written) {
		return fail(written.error());
	}
	// What is not drawn yet, so that nobody takes the picture for the whole title.
	const Ftb1Scene::Asked &asked = scene.asked();
	std::fprintf(stderr, "not done yet: the scene's words and button pictures, and fades");
	for (const auto &[number, count] : asked.commands) {
		std::fprintf(stderr, "; command %X (%u)", number, count);
	}
	for (const auto &[name, count] : asked.requests) {
		std::fprintf(stderr, "; request %s (%u)", hex(name).c_str(), count);
	}
	if (asked.objects != 0) {
		std::fprintf(stderr, "; %u objects not in the scene", asked.objects);
	}
	std::fprintf(stderr, "\n");
	return 0;
}

}  // namespace socom::apps
