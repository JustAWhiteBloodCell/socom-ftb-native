#include "ftb1_frontend.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <utility>

#include "drawable.h"
#include "ftb1_profile.h"
#include "ftb1_scene.h"
#include "ftb1_words.h"
#include "cache/store.h"
#include "formats/font.h"
#include "formats/names.h"
#include "formats/soft_keyboard.h"
#include "formats/source.h"
#include "formats/ui_scene.h"
#include "formats/zdb.h"
#include "formats/zrdr.h"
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

// The scene's keyboards that the program's keyboard, KEYBOARD, and the one its Switch1 changes to are drawn with (docs/re/ftb1.md, the
// screen keyboard), and the nodes under each of its prompt and its typed line.
constexpr std::uint32_t kKeyboardNode = 0xED595888, kOtherKeyboardNode = 0xDF51252F, kPromptNode = 0x20E795B9, kLineNode = 0x0D41FF05;
// What the program names the keyboard that it opens, and that keyboard's name in UIParams.rdr (likely: the cursor's walk follows its grid).
constexpr std::string_view kProgramsKeyboard = "SKB_English", kKeyboard = "KEYBOARD";
constexpr const char *kParameters = "PSP_GAME/USRDIR/RUN/UI/UI.ZDB", *kParametersEntry = "UIParams.rdr";
// The texts that the program writes on the keyboard, as it has them in RAM: its prompt and line white and left of their node with their
// tops 25 texels up, the keys' labels centred on their key, 15 up, light grey but the highlighted one's white; all in font_text_01. The
// highlighted key's meshes are darker.
constexpr std::string_view kKeyboardFont = "font_text_01";
constexpr float kTextSize = 0.0321428f, kLabelGrey = 200.0f / 255.0f, kHighlightShade = 0x8C / 255.0f;
constexpr std::uint32_t kLabelAbove = 15, kLineAbove = 25;

// The scene's node of a key of KEYBOARD, as a part of a keyboard's node: named by hand, a letter's and a digit's key_ and it, the others
// as below; four whose names were not found by their hashes. The other keyboard's node has the same, a key there drawn at the node of
// KEYBOARD's key in its cell.
std::uint32_t keyNode(std::uint32_t keyboard, std::string_view key) {
	static constexpr auto kNames = std::to_array<std::pair<std::string_view, std::string_view>>({
		{"BackSpace", "key_backspace"}, {"Legend", "key_legend"}, {"Enter", "key_ENTER"}, {"Shift", "key_SHIFT"}, {"Exit", "key_EXIT"},
		{"CapsLock", "key_CAPS_LOCK"}, {"Space", "key_spacebar"}, {"~", "key_tilde"}, {"!", "key_exclamation"}, {"@", "key_at"},
		{"#", "key_pound"}, {"$", "key_dollar"}, {"%", "key_percent"}, {"^", "key_caret"}, {"&", "key_and"}, {"*", "key_asterisk"},
		{"ParenL", "key_left_parenthesis"}, {"ParenR", "key_right_parenthesis"}, {"_", "key_underscore"}, {"+", "key_plus"},
		{"`", "key_accent"}, {"-", "key_dash"}, {"=", "key_equals"}, {"[", "key_left_bracket"}, {"]", "key_right_bracket"},
		{"\\", "key_backslash"}, {";", "key_semicolon"}, {"Quote1", "key_apostrophe"}, {",", "key_comma"}, {".", "key_period"},
		{"/", "key_forwardslash"}, {":", "key_colon"}, {"34", "key_quote"}, {"<", "key_less_than"}, {">", "key_greater_than"},
		{"?", "key_question"}, {"|", "key_vertical_line"}});
	static constexpr auto kUnnamed = std::to_array<std::pair<std::string_view, std::uint32_t>>(
		{{"Recip", 0x74729062}, {"Switch1", 0x73279A2C}, {"{", 0x3CD1DB80}, {"}", 0x62602AD1}});
	std::uint32_t hash = 0;
	if (const auto named = std::ranges::find(kNames, key, &std::pair<std::string_view, std::string_view>::first); named != kNames.end()) {
		hash = formats::nameHash(named->second);
	} else if (const auto unnamed = std::ranges::find(kUnnamed, key, &std::pair<std::string_view, std::uint32_t>::first); unnamed != kUnnamed.end()) {
		hash = unnamed->second;
	} else {
		hash = formats::nameHash("key_" + std::string(key));
	}
	return formats::partOf(keyboard, hash);
}

// The keyboard on the screen that the program opens, and the one that its Switch1 changes to, if it names one.
struct Keyboards {
	formats::SoftKeyboard first;
	std::optional<formats::SoftKeyboard> other;
};

// The name of the first keyboard's key in a cell, whose node draws the key there of either keyboard.
std::string_view cellOfFirst(const Ftb1Keyboard &keyboard, std::size_t column, std::size_t row) {
	const auto &grid = keyboard.first().grid;
	return row < grid.size() && column < grid[row].size() ? std::string_view(grid[row][column]) : std::string_view();
}

// The scene's level and the scripts of its ZANM, which share the file.
struct Loaded {
	assets::Asset level;
	formats::Program program;
	std::vector<std::uint32_t> opening;  // the scripts that opening the first dialog runs
	std::vector<formats::UiText> texts;
	std::vector<formats::UiButton> buttons;  // of the title's kind
	std::vector<formats::UiMenu> menus;
	Keyboards keyboard;  // the one the program opens, and the one its Switch1 changes to
};

constexpr const char *kGlobal = "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB";

// The first entry of a type, or of a name, in a file of the disc.
std::expected<std::vector<std::byte>, std::string> firstOf(vfs::Tree &tree, const char *path, std::string_view type, std::string_view name = {}) {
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
		if ((type.empty() || entry.typeName() == type) && (name.empty() || entry.name == name)) {
			auto bytes = zdb->load(entry);
			if (!bytes) {
				return std::unexpected(std::string(path) + ": " + bytes.error().message);
			}
			return std::move(*bytes);
		}
	}
	return std::unexpected(std::string(path) + ": no " + std::string(name.empty() ? type : name) + " entry");
}

// The keyboard on the screen that the program opens, from UI.ZDB's UIParams.rdr, and the one that its Switch1 changes to, if it names one.
std::expected<Keyboards, std::string> keyboard(vfs::Tree &tree) {
	const auto bytes = firstOf(tree, kParameters, {}, kParametersEntry);
	auto params = bytes ? formats::readZrdr(*bytes) : std::unexpected(bytes.error());
	if (!params) {
		return std::unexpected(std::string(kParameters) + ", " + kParametersEntry + ": " + params.error());
	}
	auto all = formats::softKeyboards(*params);
	if (!all) {
		return std::unexpected(std::string(kParameters) + ": " + all.error().message);
	}
	const auto found = std::ranges::find(*all, kKeyboard, &formats::SoftKeyboard::name);
	if (found == all->end()) {
		return std::unexpected(std::string(kParameters) + ": no keyboard " + std::string(kKeyboard));
	}
	Keyboards out{*found, std::nullopt};
	if (!found->switchTo.empty()) {
		const auto other = std::ranges::find(*all, found->switchTo, &formats::SoftKeyboard::name);
		if (other == all->end()) {
			return std::unexpected(std::string(kParameters) + ": no keyboard " + found->switchTo + ", which " + std::string(kKeyboard) + "'s Switch1 names");
		}
		if (other->grid.size() != found->grid.size() || (!other->grid.empty() && other->grid.front().size() != found->grid.front().size())) {
			return std::unexpected(std::string(kParameters) + ": keyboard " + found->switchTo + " is not of " + std::string(kKeyboard) + "'s cells");
		}
		out.other = *other;
	}
	return out;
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
	auto keys = keyboard(tree);
	if (!keys) {
		return std::unexpected(keys.error());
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
	// The keyboard, each of its keys, which the highlight darkens and whose label is drawn there, and the places of its two lines.
	for (const std::uint32_t drawn : {kKeyboardNode, kOtherKeyboardNode}) {
		objects.insert({drawn, formats::partOf(drawn, kPromptNode), formats::partOf(drawn, kLineNode)});
		for (const auto &row : keys->first.grid) {
			for (const std::string &key : row) {
				objects.insert(keyNode(drawn, key));
			}
		}
	}
	auto level = library.load(kScene, *isle, std::nullopt, false, objects);
	if (!level) {
		return std::unexpected(std::string(kScene) + ": " + level.error().message);
	}
	return Loaded{std::move(*level), std::move(*program), std::move(*opening), std::move(texts), std::move(buttons), std::move(menus), std::move(*keys)};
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

// The colour of a list button's words by its state (docs/re/ftb1.md, the main menu): highlighted if its list is the menu's and it is the
// highlighted one, else as it is. None for words that are no list button's, or whose button has no colours.
std::optional<std::array<float, 3>> buttonColor(const Loaded &loaded, const Ftb1Scene &scene, std::uint32_t words) {
	for (const formats::UiMenu &menu : loaded.menus) {
		for (std::size_t i = 0; i < menu.buttons.size(); ++i) {
			if (menu.buttons[i].words == words) {
				const bool highlighted = scene.menu() != nullptr && scene.menu()->node == menu.node && scene.highlighted() == i;
				return menu.buttons[i].color(highlighted ? formats::UiButtonState::Highlighted : formats::UiButtonState::Normal);
			}
		}
	}
	return std::nullopt;
}

// What pressed buttons start (docs/re/ftb1.md, the main menu): in a menu that the program took, up and down move its highlight and cross
// runs the highlighted button's script of cross; on the title, which takes none, cross runs that of its button. False if a script is
// not in the program.
bool press(const Loaded &loaded, Ftb1Scene &scene, std::uint32_t buttons) {
	if (scene.typing() != nullptr) {
		// The keyboard takes the pad while it is open.
		scene.moveKey(((buttons & ui::kRight) != 0 ? 1 : 0) - ((buttons & ui::kLeft) != 0 ? 1 : 0), ((buttons & ui::kDown) != 0 ? 1 : 0) - ((buttons & ui::kUp) != 0 ? 1 : 0));
		return (buttons & ui::kCross) == 0 || scene.pressKey();
	}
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
		const Ftb1Scene::Typing *typing = scene.typing();
		const std::uint32_t highlighted = typing != nullptr ? keyNode(typing->object, cellOfFirst(typing->keyboard, typing->keyboard.column(), typing->keyboard.row())) : 0;
		for (std::size_t i = 0; i < level_->batches.size(); ++i) {
			const std::uint32_t below = loaded_->level.model.batches[level_->source[i]].below;
			if (!scene.shown(below)) {
				continue;
			}
			render::Batch batch = level_->batches[i];
			if (below == highlighted) {
				darker(batch);
			} else {
				batch.geometry = &*geometry_;
			}
			batches_.push_back(batch);
		}
		// The words of the texts whose nodes are shown, after the meshes, in the entry's order, the chosen button's pulsing.
		const std::uint32_t chosen = chosenWords(*loaded_, scene);
		for (formats::UiText text : loaded_->texts) {
			// The program's words in place of the record's, where it wrote some.
			if (const std::string *written = scene.caption(text.node); written != nullptr) {
				text.chars = *written;
			} else if (const std::string *held = text.variable != 0 ? scene.line(text.variable) : nullptr; held != nullptr) {
				text.chars = *held;
			}
			if (!scene.shown(text.node)) {
				continue;
			}
			if (const auto rgb = buttonColor(*loaded_, scene, text.node)) {
				std::ranges::copy(*rgb, text.color.begin());
			}
			std::optional<float> alpha;
			if (text.node == chosen) {
				alpha = chosenAlpha(steps);
			}
			if (auto done = words(text, alpha); !done) {
				return std::unexpected(done.error());
			}
		}
		if (typing != nullptr) {
			if (auto done = keyboardWords(*typing, steps); !done) {
				return std::unexpected(done.error());
			}
		}
		return render::Scene{corners_, indices_, ftb1MenuCamera(), {0, 0, 0, 1}, batches_, {}};
	}

private:
	Drawn(const Loaded &loaded, const std::vector<formats::Font> &fonts, const assets::Asset &pages) : loaded_(&loaded), fonts_(&fonts), pagePictures_(&pages) {}

	// A batch of the level drawn from the scene's own corners, its colours darker, as the highlighted key's.
	void darker(render::Batch &batch) {
		const auto first = static_cast<std::uint32_t>(indices_.size());
		for (std::uint32_t k = batch.first; k < batch.first + batch.count; ++k) {
			render::Vertex corner = level_->vertices[loaded_->level.model.indices[k]];
			for (std::size_t c = 0; c < 3; ++c) {
				corner.color[c] = static_cast<std::uint8_t>(static_cast<float>(corner.color[c]) * kHighlightShade);
			}
			indices_.push_back(static_cast<std::uint32_t>(corners_.size()));
			corners_.push_back(corner);
		}
		batch.first = first;
		batch.geometry = nullptr;
	}

	// The words of a text at its node, if it has some and its node is in the level. cursor: in place of them, only the cursor's glyph
	// where a character after them would stand, at alpha.
	std::expected<void, std::string> words(const formats::UiText &shown, std::optional<float> alpha, bool cursor = false) {
		formats::UiText text = shown;
		if (cursor) {
			text.chars.push_back(kCursor);
		}
		const auto font = std::ranges::find(*fonts_, text.font, &formats::Font::name);
		const auto place = loaded_->level.apart.find(text.node);
		if (text.chars.empty() || place == loaded_->level.apart.end()) {
			return {};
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
		Words laid = layOut(*font, text, place->second.frame.at, sizes, alpha);
		if (cursor) {
			// The cursor is the last glyph laid out: the last corners of the texture whose glyphs it added to.
			const Words before = layOut(*font, shown, place->second.frame.at, sizes, alpha);
			for (std::size_t i = 0; i < 2; ++i) {
				const bool added = laid.corners[i].size() > before.corners[i].size();
				laid.corners[i].erase(laid.corners[i].begin(), added ? laid.corners[i].end() - 4 : laid.corners[i].end());
			}
		}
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
		return {};
	}

	// What the program writes on its keyboard: the prompt, the line typed, and the labels of the keys of one character. The labels of the
	// others are the program's own words, which are not on the disc.
	// The cursor blinks after the line, so many steps after the scene opened.
	std::expected<void, std::string> keyboardWords(const Ftb1Scene::Typing &typing, std::uint64_t steps) {
		const auto text = [](std::uint32_t node, std::string chars, formats::UiText::Align align, std::uint32_t above, float shade) {
			formats::UiText out;
			out.node = node;
			out.chars = std::move(chars);
			out.font = formats::nameHash(kKeyboardFont);
			out.size = kTextSize;
			out.color = {shade, shade, shade, 1};
			out.align = align;
			out.above = above;
			return out;
		};
		using Align = formats::UiText::Align;
		const std::string_view highlighted = typing.keyboard.key();
		const auto &grid = typing.keyboard.keyboard().grid;
		std::set<std::string_view> done;
		for (std::size_t row = 0; row < grid.size(); ++row) {
			for (std::size_t column = 0; column < grid[row].size(); ++column) {
				const std::string &key = grid[row][column];
				if (!done.insert(key).second) {
					continue;
				}
				const std::uint32_t node = keyNode(typing.object, cellOfFirst(typing.keyboard, column, row));
				if (auto drawn = words(text(node, typing.keyboard.label(key), Align::Centre, kLabelAbove, key == highlighted ? 1 : kLabelGrey), {}); !drawn) {
					return drawn;
				}
			}
		}
		if (auto drawn = words(text(formats::partOf(typing.object, kPromptNode), typing.prompt, Align::Left, kLineAbove, 1), {}); !drawn) {
			return drawn;
		}
		const formats::UiText line = text(formats::partOf(typing.object, kLineNode), typing.keyboard.line(), Align::Left, kLineAbove, 1);
		if (auto drawn = words(line, {}); !drawn) {
			return drawn;
		}
		return cursorShown(steps) ? words(line, kCursorAlpha, true) : std::expected<void, std::string>();
	}
	const Loaded *loaded_;
	const std::vector<formats::Font> *fonts_;
	const assets::Asset *pagePictures_;
	std::optional<Drawable> level_, pages_;
	std::optional<render::Geometry> geometry_;
	std::vector<render::Vertex> corners_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

// The profile as the engine keeps it in a file: the game asks before it saves, in words that are not on the disc, so the engine keeps
// each change at once (docs/re/ftb1.md, the screen keyboard).
class KeptProfile {
public:
	// Takes the file's profile into the scene. A file that cannot be read is not written over: it is an error, or with tell only
	// told, after which nothing is kept.
	static std::expected<KeptProfile, std::string> open(const std::filesystem::path &file, std::string disc, Ftb1Scene &scene, bool tell) {
		auto read = readFtb1Profile(file, disc);
		if (!read) {
			if (!tell) {
				return std::unexpected("the profile in " + file.string() + ": " + read.error());
			}
			std::fprintf(stderr, "the profile in %s: %s. What is made now is not kept\n", file.string().c_str(), read.error().c_str());
			return KeptProfile();
		}
		if (*read) {
			scene.restore((*read)->lines);
		}
		KeptProfile out;
		out.file_ = file;
		out.disc_ = std::move(disc);
		out.written_.lines = scene.lines();
		return out;
	}
	// Writes what changed. A failed write is told, and nothing more is kept.
	void keep(const Ftb1Scene &scene) {
		if (file_.empty() || scene.lines() == written_.lines) {
			return;
		}
		written_.lines = scene.lines();
		if (const auto done = writeFtb1Profile(file_, written_, disc_); !done) {
			std::fprintf(stderr, "the profile is not kept: %s\n", done.error().c_str());
			file_.clear();
		}
	}

private:
	std::filesystem::path file_;  // empty: nothing kept
	std::string disc_;
	Ftb1Profile written_;
};

// What the scene asked that is not done yet, so that nobody takes what is shown for the whole front end.
void tellUndone(const Ftb1Scene &scene) {
	const Ftb1Scene::Asked &asked = scene.asked();
	std::fprintf(stderr, "not done yet: fades, disabled buttons");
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
	if (asked.keys != 0) {
		std::fprintf(stderr, "; %u presses of keys of the keyboard that are not done (codes above a byte)", asked.keys);
	}
	std::fprintf(stderr, "\n");
}

// The scene in a window, 60 steps a second, until it is closed or quit, or until so many steps if frames is not negative.
int play(const MenuOptions &options, Ftb1Scene &scene, KeptProfile &kept, const Loaded &loaded, const std::vector<formats::Font> &fonts, const assets::Asset &pages) {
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
			kept.keep(scene);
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
	std::map<std::string, Ftb1Scene::Keyboard, std::less<>> keyboards;
	keyboards.emplace(kProgramsKeyboard, Ftb1Scene::Keyboard{loaded->keyboard.first, kKeyboardNode, loaded->keyboard.other, kOtherKeyboardNode});
	Ftb1Scene scene(loaded->program, loaded->level.apart, *values, loaded->menus, std::move(keyboards));
	// Not where presses are made up, so that those runs repeat, unless a file is given.
	std::optional<std::filesystem::path> profileFile = options.profile;
	if (!profileFile && options.presses.empty() && options.frames < 0) {
		if (const auto data = user::dataDirectory()) {
			profileFile = *data / "ftb1-profile";
		} else {
			std::fprintf(stderr, "no directory for the profile: set XDG_DATA_HOME or HOME, or on Windows LOCALAPPDATA. What is made now is not kept\n");
		}
	}
	auto kept = profileFile ? KeptProfile::open(*profileFile, opened.disc, scene, !options.profile) : std::expected<KeptProfile, std::string>(KeptProfile());
	if (!kept) {
		return fail(kept.error());
	}
	if (!scene.open(loaded->opening)) {
		return fail(std::string(kScene) + ": " + kFirstDialog + " names a script that is not there");
	}
	if (options.picture.empty()) {
		return play(options, scene, *kept, *loaded, *fontList, pages);
	}

	for (long i = 0; i < options.frames; ++i) {
		const auto made = options.presses.find(static_cast<std::uint32_t>(i));
		if (made != options.presses.end() && !press(*loaded, scene, made->second)) {
			return fail(std::string(kScene) + ": a button names a script that is not there");
		}
		scene.step();
		kept->keep(scene);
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
