#include "launcher/form.h"

#include <algorithm>

#include "vfs/iso9660.h"

namespace socom::launcher {

namespace {

constexpr Color kGround{18, 22, 26}, kPanel{32, 39, 46}, kFocus{58, 92, 72}, kText{222, 226, 220}, kDim{138, 148, 150}, kGood{126, 200, 140}, kBad{232, 128, 104};
constexpr float kLetter = 8, kMargin = 16, kValueAt = 160;

const char *nameOf(Item item) {
	switch (item) {
	case Item::Browse: return "Choose a disc image...";
	case Item::Image: return "Disc image";
	case Item::Look: return "Look";
	case Item::Graphics: return "Graphics";
	case Item::Window: return "Window";
	case Item::Controls: return "Controls";
	case Item::Keys: return "Keys in missions";
	case Item::MenuKeys: return "Keys in menus";
	case Item::Start: return "Start at";
	case Item::Campaign: return "Campaign";
	case Item::Play: return "Play";
	case Item::Quit: return "Quit";
	}
	return "";
}

// The letters that can be drawn, and no more than fit.
std::string fit(const std::string &text, std::size_t most) {
	std::string out;
	for (const char c : text) {
		const auto byte = static_cast<unsigned char>(c);
		// One mark for each letter that takes more bytes than one.
		if ((byte & 0xC0) != 0x80) {
			out += byte >= 0x20 && byte < 0x7F ? c : '?';
		}
	}
	if (out.size() <= most) {
		return out;
	}
	return out.substr(0, most - 3) + "...";
}

}  // namespace

Disc inspect(const std::string &image) {
	const auto path = pathOf(image);
	if (!path) {
		return {{}, "no file can have this name"};
	}
	auto opened = disc::openDisc(*path);
	auto tree = opened ? vfs::IsoTree::open(std::move(*opened)) : std::unexpected(opened.error());
	auto id = tree ? vfs::discId(*tree) : std::unexpected(tree.error());
	if (!id) {
		return {{}, id.error().message};
	}
	// Other releases may differ, and none was tried.
	return {*id, *id == "UCUS-98645" ? "" : "of another game. Only Fireteam Bravo 2 (UCUS-98645) plays."};
}

Form::Form(Settings settings) : settings_(std::move(settings)) {
	if (!settings_.images.empty()) {
		disc_ = inspect(settings_.images.front());
		if (disc_.playable()) {
			focus_ = Item::Play;
		}
	}
}

void Form::use(const std::string &image) {
	settings_.use(image);
	disc_ = inspect(image);
	message_.clear();
	if (disc_.playable()) {
		focus_ = Item::Play;
	}
}

void Form::move(int by) {
	const int count = static_cast<int>(kItems.size());
	focus_ = static_cast<Item>((static_cast<int>(focus_) + by % count + count) % count);
}

void Form::change(int by) {
	const auto turn = [&](int value, int count) { return (value + by % count + count) % count; };
	switch (focus_) {
	case Item::Image:
		if (settings_.images.size() > 1) {
			// Their order turns, so that going on brings the first one back.
			const auto places = turn(0, static_cast<int>(settings_.images.size()));
			std::ranges::rotate(settings_.images, settings_.images.begin() + places);
			disc_ = inspect(settings_.images.front());
			message_.clear();
		}
		break;
	case Item::Look: settings_.look = static_cast<Look>(turn(static_cast<int>(settings_.look), 2)); break;
	case Item::Graphics: settings_.graphics = static_cast<Graphics>(turn(static_cast<int>(settings_.graphics), 3)); break;
	case Item::Window: settings_.fullscreen = !settings_.fullscreen; break;
	case Item::Controls: settings_.controls = static_cast<Controls>(turn(static_cast<int>(settings_.controls), 2)); break;
	case Item::Start: settings_.start = static_cast<Start>(turn(static_cast<int>(settings_.start), 2)); break;
	case Item::Campaign: newCampaign_ = !newCampaign_; break;
	case Item::Browse:
	case Item::Keys:
	case Item::MenuKeys:
	case Item::Play:
	case Item::Quit: break;
	}
}

Asked Form::choose() {
	switch (focus_) {
	case Item::Browse: return Asked::Browse;
	case Item::Keys: return Asked::Keys;
	case Item::MenuKeys: return Asked::MenuKeys;
	case Item::Quit: return Asked::Quit;
	case Item::Play:
		if (settings_.images.empty()) {
			return Asked::Browse;
		}
		// It may have come or gone since.
		disc_ = inspect(settings_.images.front());
		return disc_.playable() ? Asked::Play : Asked::Nothing;
	default: change(1); return Asked::Nothing;
	}
}

Box Form::boxOf(Item item) {
	const float y = 48 + 20 * static_cast<float>(item);
	switch (item) {
	case Item::Play: return {kMargin, 280, 288, 26};
	case Item::Quit: return {312, 280, kWidth - kMargin - 312, 26};
	// Below it is what the image was found to be.
	case Item::Browse:
	case Item::Image: return {kMargin, y, kWidth - 2 * kMargin, 18};
	default: return {kMargin, y + 24, kWidth - 2 * kMargin, 18};
	}
}

std::optional<Item> Form::at(float x, float y) const {
	const auto found = std::ranges::find_if(kItems, [&](Item item) { return boxOf(item).holds(x, y); });
	return found == kItems.end() ? std::nullopt : std::optional(*found);
}

void Form::point(float x, float y) { focus_ = at(x, y).value_or(focus_); }

Asked Form::click(float x, float y) {
	const auto item = at(x, y);
	if (!item) {
		return Asked::Nothing;
	}
	focus_ = *item;
	return choose();
}

std::string Form::valueOf(Item item) const {
	switch (item) {
	case Item::Image: return settings_.images.empty() ? "none" : settings_.images.front().substr(settings_.images.front().find_last_of("/\\") + 1);
	case Item::Look: return settings_.look == Look::Accurate ? "Accurate, as on a PSP" : "Enhanced, sharper";
	case Item::Graphics:
		return settings_.graphics == Graphics::Vulkan ? "Vulkan" : settings_.graphics == Graphics::OpenGl ? "OpenGL" : "Automatic";
	case Item::Window: return settings_.fullscreen ? "Full screen" : "Window";
	case Item::Controls: return settings_.controls == Controls::Modern ? "Modern" : "Legacy, as on a PSP";
	case Item::Keys:
	case Item::MenuKeys: return "Show and change";
	case Item::Start: return settings_.start == Start::Boot ? "The game's start-up" : "Main menu";
	case Item::Campaign: return newCampaign_ ? "New, replaces the saved one" : "Go on with the saved one";
	case Item::Browse:
	case Item::Play:
	case Item::Quit: break;
	}
	return {};
}

std::vector<Shape> Form::draw() const {
	std::vector<Shape> out{{{0, 0, kWidth, kHeight}, kGround}, {{kMargin, 16, 0, 0}, kText, "socom-me", 2}};
	for (const Item item : kItems) {
		const Box box = boxOf(item);
		const bool focused = item == focus_, button = item == Item::Play || item == Item::Quit;
		out.push_back({box, focused ? kFocus : kPanel});
		const std::string name = nameOf(item);
		const float textY = box.y + (box.height - kLetter) / 2;
		const bool off = item == Item::Play && !disc_.playable();
		if (button) {
			const float width = static_cast<float>(name.size()) * kLetter;
			out.push_back({{box.x + (box.width - width) / 2, textY, 0, 0}, off ? kDim : kText, name});
			continue;
		}
		out.push_back({{box.x + kLetter, textY, 0, 0}, kText, name});
		if (item == Item::Browse) {
			continue;
		}
		const bool turns = item != Item::Keys && item != Item::MenuKeys && (item != Item::Image || settings_.images.size() > 1);
		const auto room = static_cast<std::size_t>((box.x + box.width - kValueAt) / kLetter) - 3;
		const bool warned = item == Item::Campaign && newCampaign_;
		out.push_back({{kValueAt, textY, 0, 0}, warned ? kBad : kText, fit(valueOf(item), room)});
		if (turns && focused) {
			out.push_back({{kValueAt - 2 * kLetter, textY, 0, 0}, kDim, "<"});
			out.push_back({{box.x + box.width - 2 * kLetter, textY, 0, 0}, kDim, ">"});
		}
	}
	const bool good = disc_.playable();
	const std::string found = settings_.images.empty() ? "An ISO or CSO of your disc. Dropping it here works too."
							  : good                  ? "Fireteam Bravo 2, " + disc_.id
													  : disc_.problem;
	const auto columns = static_cast<std::size_t>((kWidth - 2 * kMargin) / kLetter);
	const float line = boxOf(Item::Image).y + 24;
	out.push_back({{kMargin, line, 0, 0}, settings_.images.empty() ? kDim : good ? kGood : kBad, fit(found, columns)});
	if (message_.empty()) {
		out.push_back({{kMargin, 318, 0, 0}, kDim, "Arrow keys and Enter, mouse or gamepad. Escape quits."});
		return out;
	}
	const std::string told = fit(message_, 2 * columns);
	out.push_back({{kMargin, 312, 0, 0}, kBad, told.substr(0, columns)});
	if (told.size() > columns) {
		out.push_back({{kMargin, 324, 0, 0}, kBad, told.substr(columns)});
	}
	return out;
}

namespace {

constexpr float kListTop = 34, kListStep = 11;

}  // namespace

std::vector<Shape> draw(const Page &page) {
	const auto columns = static_cast<std::size_t>((Form::kWidth - 2 * kMargin) / kLetter);
	std::vector<Shape> out{{{0, 0, Form::kWidth, Form::kHeight}, kGround}, {{kMargin, 16, 0, 0}, kText, fit(page.title, columns)}};
	for (std::size_t i = 0; i < std::min(page.rows.size(), Page::kRows); ++i) {
		const float y = kListTop + kListStep * static_cast<float>(i);
		if (i == page.at) {
			out.push_back({{kMargin, y - 1, Form::kWidth - 2 * kMargin, kListStep - 1}, kFocus});
		}
		out.push_back({{kMargin, y, 0, 0}, kText, fit(page.rows[i], columns)});
	}
	float y = kListTop + kListStep * static_cast<float>(Page::kRows) + 4;
	out.push_back({{kMargin, y, 0, 0}, kGood, fit(page.message, columns)});
	for (const std::string &line : page.below) {
		y += kListStep;
		out.push_back({{kMargin, y, 0, 0}, kDim, fit(line, columns)});
	}
	std::erase_if(out, [](const Shape &shape) { return shape.text.empty() && shape.box.width == 0; });
	return out;
}

std::optional<std::size_t> rowAt(float x, float y) {
	const float row = (y - kListTop + 1) / kListStep;
	return x < kMargin || x >= Form::kWidth - kMargin || row < 0 || row >= static_cast<float>(Page::kRows) ? std::nullopt : std::optional(static_cast<std::size_t>(row));
}

}  // namespace socom::launcher
