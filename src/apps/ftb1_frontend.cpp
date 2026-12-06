#include "ftb1_frontend.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <utility>

#include "drawable.h"
#include "ftb1_scene.h"
#include "ftb1_words.h"
#include "cache/store.h"
#include "formats/font.h"
#include "formats/source.h"
#include "formats/ui_scene.h"
#include "formats/zdb.h"
#include "game/open.h"
#include "menu_input.h"
#include "platform/controls.h"
#include "platform/window.h"
#include "ui/player.h"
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
	std::vector<formats::UiText> texts;
	std::vector<formats::UiButton> buttons;  // of the title's kind
	std::vector<formats::UiMenu> menus;
};

constexpr const char *kGlobal = "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB";

// The first entry of a type in a file of the disc.
std::expected<std::vector<std::byte>, std::string> firstOf(vfs::Tree &tree, const char *path, std::string_view type) {
	const vfs::Entry *file = tree.find(path);
	if (file == nullptr) {
		return std::unexpected(std::string("no ") + path + " on the disc");
	}
	formats::FileSource source(tree, *file);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(std::string(path) + ": " + zdb.error().message);
	}
	for (const formats::ZdbEntry &entry : zdb->entries()) {
		if (entry.typeName() == type) {
			auto bytes = zdb->load(entry);
			if (!bytes) {
				return std::unexpected(std::string(path) + ": " + bytes.error().message);
			}
			return std::move(*bytes);
		}
	}
	return std::unexpected(std::string(path) + ": no " + std::string(type) + " entry");
}

// What the game's variables start with: GLOBAL.ZDB's VALV entry, whose words keep the value in their low half and flags above it
// (docs/re/ftb1.md, the front end).
std::expected<std::vector<std::pair<std::uint32_t, std::uint32_t>>, std::string> startingValues(vfs::Tree &tree) {
	constexpr std::uint32_t kValue = 0xFFFF;
	const auto bytes = firstOf(tree, kGlobal, "VALV");
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	auto read = formats::parseVariables(*bytes);
	if (!read) {
		return std::unexpected(std::string(kGlobal) + ": " + read.error().message);
	}
	for (auto &[name, value] : *read) {
		value &= kValue;
	}
	return std::move(*read);
}

// GLOBAL.ZDB's fonts (docs/re/ftb1.md, the title's words).
std::expected<std::vector<formats::Font>, std::string> fonts(vfs::Tree &tree) {
	const auto bytes = firstOf(tree, kGlobal, "FONT");
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	auto read = formats::readFonts(*bytes);
	if (!read) {
		return std::unexpected(std::string(kGlobal) + ": " + read.error().message);
	}
	return std::move(*read);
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
	std::vector<formats::UiText> texts;
	std::vector<formats::UiButton> buttons;
	std::vector<formats::UiMenu> menus;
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
			auto words = bytes ? formats::uiTexts(*bytes) : std::unexpected(bytes.error());
			auto pressed = bytes ? formats::uiButtons(*bytes) : std::unexpected(bytes.error());
			auto lists = bytes ? formats::uiMenus(*bytes) : std::unexpected(bytes.error());
			if (!read || !words || !pressed || !lists) {
				return std::unexpected(std::string(kScene) + ": " + (!read ? read.error() : !words ? words.error() : !pressed ? pressed.error() : lists.error()).message);
			}
			opening = std::move(*read);
			texts = std::move(*words);
			buttons = std::move(*pressed);
			menus = std::move(*lists);
		}
	}
	if (!isle || !program || !opening) {
		return std::unexpected(std::string(kScene) + ": no " + (!isle ? "level" : !program ? "scripts" : "dialogs"));
	}
	// The nodes the scripts show and hide, so that the level tells which batches are theirs, those of texts, for where they are, and
	// those of the menus' buttons and their states, which the highlight shows and hides.
	std::set<std::uint32_t> objects;
	for (const formats::UiMenu &menu : menus) {
		for (const formats::UiButton &button : menu.buttons) {
			if (button.node != 0) {
				objects.insert(button.node);
				for (const auto state : {Ftb1Scene::State::Normal, Ftb1Scene::State::Active, Ftb1Scene::State::Pressed, Ftb1Scene::State::Disabled}) {
					objects.insert(Ftb1Scene::stateOf(button.node, state));
				}
			}
		}
	}
	for (const formats::UiText &text : texts) {
		if (text.node != 0) {
			objects.insert(text.node);
		}
	}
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
	return Loaded{std::move(*level), std::move(*program), std::move(*opening), std::move(texts), std::move(buttons), std::move(menus)};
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

// The node of the chosen button's words: the first shown, as the title has one; choosing among more waits on input (O40). 0 if none.
std::uint32_t chosenWords(const Loaded &loaded, const Ftb1Scene &scene) {
	for (const formats::UiText &text : loaded.texts) {
		if (text.button && !text.chars.empty() && loaded.level.apart.contains(text.node) && scene.shown(text.node)) {
			return text.node;
		}
	}
	return 0;
}

// What pressed buttons start (docs/re/ftb1.md, the main menu): in a menu that the program took, up and down move its highlight and cross
// runs the highlighted button's script of cross; on the title, which takes none, cross runs that of its button. False if a script is
// not in the program.
bool press(const Loaded &loaded, Ftb1Scene &scene, std::uint32_t buttons) {
	if (scene.menu() != nullptr) {
		bool all = true;
		if ((buttons & ui::kUp) != 0) {
			all = scene.move(-1) && all;
		}
		if ((buttons & ui::kDown) != 0) {
			all = scene.move(1) && all;
		}
		if ((buttons & ui::kCross) != 0) {
			all = scene.press(formats::kCrossEvent) && all;
		}
		return all;
	}
	const std::uint32_t chosen = (buttons & ui::kCross) != 0 ? chosenWords(loaded, scene) : 0;
	const auto button = std::ranges::find(loaded.buttons, chosen, &formats::UiButton::words);
	const std::uint32_t script = chosen != 0 && button != loaded.buttons.end() ? button->script(false, formats::kCrossEvent) : 0;
	const std::array<std::uint32_t, 1> scripts{script};
	return script == 0 || scene.open(scripts);
}

// The title in one renderer's terms: the level's meshes made once, the words made again for each picture, as the chosen button's pulse.
// Must be destroyed before its renderer.
class Drawn {
public:
	static std::expected<Drawn, std::string> make(render::Renderer &renderer, const Loaded &loaded, const std::vector<formats::Font> &fonts,
												  const assets::Asset &pages) {
		Drawn out(loaded, fonts, pages);
		auto level = Drawable::make(renderer, loaded.level);
		if (!level) {
			return std::unexpected(level.error().message);
		}
		level->sort(loaded.level, eyeOf(ftb1MenuCamera()));
		auto geometry = renderer.makeGeometry(level->vertices, loaded.level.model.indices);
		auto textures = geometry ? Drawable::make(renderer, pages) : std::unexpected(geometry.error());
		if (!textures) {
			return std::unexpected(textures.error().message);
		}
		out.level_.emplace(std::move(*level));
		out.geometry_.emplace(std::move(*geometry));
		out.pages_.emplace(std::move(*textures));
		return out;
	}

	// The picture of the scene so many steps after it opened. Good until the next one.
	std::expected<render::Scene, std::string> scene(const Ftb1Scene &scene, std::uint64_t steps) {
		batches_.clear();
		corners_.clear();
		indices_.clear();
		for (std::size_t i = 0; i < level_->batches.size(); ++i) {
			if (scene.shown(loaded_->level.model.batches[level_->source[i]].below)) {
				render::Batch batch = level_->batches[i];
				batch.geometry = &*geometry_;
				batches_.push_back(batch);
			}
		}
		// The words of the texts whose nodes are shown, after the meshes, in the entry's order, the chosen button's pulsing.
		const std::uint32_t chosen = chosenWords(*loaded_, scene);
		for (formats::UiText text : loaded_->texts) {
			// The program's words in place of the record's, where it wrote some.
			if (const std::string *written = scene.caption(text.node); written != nullptr) {
				text.chars = *written;
			}
			const auto font = std::ranges::find(*fonts_, text.font, &formats::Font::name);
			const auto place = loaded_->level.apart.find(text.node);
			if (text.chars.empty() || place == loaded_->level.apart.end() || !scene.shown(text.node)) {
				continue;
			}
			if (font == fonts_->end()) {
				return std::unexpected(std::string(kScene) + ": a text in font " + hex(text.font) + ", which " + kGlobal + " does not have");
			}
			std::array<std::array<std::uint32_t, 2>, 2> sizes{};
			std::array<const render::Texture *, 2> textures{};
			for (std::size_t i = 0; i < 2; ++i) {
				const auto picture = pages_->textures.find(font->textures[i]);
				const auto source = pagePictures_->textures.find(font->textures[i]);
				if (picture != pages_->textures.end() && source != pagePictures_->textures.end()) {
					sizes[i] = {source->second.picture.width, source->second.picture.height};
					textures[i] = &picture->second;
				}
			}
			std::optional<float> alpha;
			if (text.node == chosen) {
				alpha = chosenAlpha(steps);
			}
			const Words laid = layOut(*font, text, place->second.frame.at, sizes, alpha);
			for (std::size_t i = 0; i < 2; ++i) {
				if (laid.corners[i].empty()) {
					continue;
				}
				if (textures[i] == nullptr) {
					return std::unexpected(std::string(kScene) + ": the font's texture " + hex(font->textures[i]) + " is not on the disc");
				}
				render::Batch batch;
				batch.first = static_cast<std::uint32_t>(indices_.size());
				for (std::size_t c = 0; c < laid.corners[i].size(); c += 4) {
					const auto at = static_cast<std::uint32_t>(corners_.size() + c);
					indices_.insert(indices_.end(), {at, at + 1, at + 2, at, at + 2, at + 3});
				}
				corners_.insert(corners_.end(), laid.corners[i].begin(), laid.corners[i].end());
				batch.count = static_cast<std::uint32_t>(indices_.size()) - batch.first;
				batch.material.texture = textures[i];
				batch.material.blend = render::Blend::Mix;
				batch.material.writeDepth = false;
				batches_.push_back(batch);
			}
		}
		return render::Scene{corners_, indices_, ftb1MenuCamera(), {0, 0, 0, 1}, batches_, {}};
	}

private:
	Drawn(const Loaded &loaded, const std::vector<formats::Font> &fonts, const assets::Asset &pages) : loaded_(&loaded), fonts_(&fonts), pagePictures_(&pages) {}
	const Loaded *loaded_;
	const std::vector<formats::Font> *fonts_;
	const assets::Asset *pagePictures_;
	std::optional<Drawable> level_, pages_;
	std::optional<render::Geometry> geometry_;
	std::vector<render::Vertex> corners_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

// What the scene asked that is not done yet, so that nobody takes what is shown for the whole front end.
void tellUndone(const Ftb1Scene &scene) {
	const Ftb1Scene::Asked &asked = scene.asked();
	std::fprintf(stderr, "not done yet: fades, the words' colours by a button's state");
	for (const auto &[number, count] : asked.commands) {
		std::fprintf(stderr, "; command %X (%u)", number, count);
	}
	for (const auto &[name, count] : asked.requests) {
		std::fprintf(stderr, "; request %s (%u)", hex(name).c_str(), count);
	}
	if (asked.objects != 0) {
		std::fprintf(stderr, "; %u objects not in the scene", asked.objects);
	}
	if (asked.scripts != 0) {
		std::fprintf(stderr, "; %u scripts of buttons not in the program", asked.scripts);
	}
	std::fprintf(stderr, "\n");
}

// The scene in a window, 60 steps a second, until it is closed or quit, or until so many steps if frames is not negative.
int play(const MenuOptions &options, Ftb1Scene &scene, const Loaded &loaded, const std::vector<formats::Font> &fonts, const assets::Asset &pages) {
	auto window = platform::Window::create("socom-me", {1440, 816}, options.fullscreen);
	if (!window) {
		return fail(window.error().message);
	}
	auto controls = platform::Controls::create(platform::Layout(platform::Scheme::Menus));
	if (!controls) {
		return fail(std::string("no gamepads: ") + SDL_GetError());
	}
	auto renderer = render::Renderer::create((*window)->device(), options.settings);
	if (!renderer) {
		return fail(renderer.error().message);
	}
	auto drawn = Drawn::make(*renderer, loaded, fonts, pages);
	if (!drawn) {
		return fail(drawn.error());
	}
	std::printf("drawn by %s\n", (*window)->device().name().c_str());
	constexpr std::uint64_t kSecond = 1'000'000'000;
	std::uint64_t steps = 0, before = SDL_GetTicksNS(), owed = kSecond / 60;
	std::uint32_t pressed = 0;
	while (options.frames < 0 || steps < static_cast<std::uint64_t>(options.frames)) {
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			const auto actions = controls->handle(event);
			if (event.type == SDL_EVENT_QUIT || std::ranges::find(actions, platform::Action::Quit) != actions.end()) {
				tellUndone(scene);
				return 0;
			}
			pressed |= menuButtons(actions);
		}
		const std::uint64_t now = SDL_GetTicksNS();
		// After a long pause, as of a window that is moved, it does not catch up.
		owed += std::min(now - before, kSecond / 10);
		before = now;
		for (; owed >= kSecond / 60 && (options.frames < 0 || steps < static_cast<std::uint64_t>(options.frames)); owed -= kSecond / 60) {
			const auto made = options.presses.find(static_cast<std::uint32_t>(steps));
			if (!press(loaded, scene, std::exchange(pressed, 0) | (made != options.presses.end() ? made->second : 0))) {
				return fail(std::string(kScene) + ": a button names a script that is not there");
			}
			scene.step();
			++steps;
		}
		const auto picture = drawn->scene(scene, steps);
		if (!picture) {
			return fail(picture.error());
		}
		if (auto done = (*window)->present(*renderer, *picture); !done) {
			return fail(done.error().message);
		}
	}
	tellUndone(scene);
	return 0;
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
	if (!options.movie.empty() || options.boot) {
		return fail("Fireteam Bravo's front end has only its title yet: no movie or --boot");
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
	const auto fontList = values ? fonts((*library)->tree()) : std::unexpected(values.error());
	if (!fontList) {
		return fail(fontList.error());
	}
	std::vector<std::uint32_t> pageHashes;
	for (const formats::Font &font : *fontList) {
		pageHashes.insert(pageHashes.end(), font.textures.begin(), font.textures.end());
	}
	const assets::Asset pages = (*library)->pictures(pageHashes);
	Ftb1Scene scene(loaded->program, loaded->level.apart, *values, loaded->menus);
	if (!scene.open(loaded->opening)) {
		return fail(std::string(kScene) + ": " + kFirstDialog + " names a script that is not there");
	}
	if (options.picture.empty()) {
		return play(options, scene, *loaded, *fontList, pages);
	}

	for (long i = 0; i < options.frames; ++i) {
		const auto made = options.presses.find(static_cast<std::uint32_t>(i));
		if (made != options.presses.end() && !press(*loaded, scene, made->second)) {
			return fail(std::string(kScene) + ": a button names a script that is not there");
		}
		scene.step();
	}
	auto device = render::Device::create({});
	if (!device) {
		return fail(device.error().message);
	}
	auto renderer = render::Renderer::create(**device, options.settings);
	if (!renderer) {
		return fail(renderer.error().message);
	}
	auto drawn = Drawn::make(*renderer, *loaded, *fontList, pages);
	const auto picture = drawn ? drawn->scene(scene, static_cast<std::uint64_t>(std::max(options.frames, 0L))) : std::unexpected(drawn.error());
	if (!picture) {
		return fail(picture.error());
	}
	const auto made = renderer->render(*picture);
	if (!made) {
		return fail(made.error().message);
	}
	if (auto written = write(*made, options.picture); !written) {
		return fail(written.error());
	}
	tellUndone(scene);
	return 0;
}

}  // namespace socom::apps
