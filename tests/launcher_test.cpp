// The launcher without its window: settings, what it runs, and what keys and pointers do.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>

#include "launcher/form.h"
#include "user/directories.h"

using namespace socom;
using launcher::Asked;
using launcher::Form;
using launcher::Item;
using launcher::Settings;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

// A disc with one file, built by hand.
std::string image(const std::string &id) {
	constexpr std::size_t kSector = 2048;
	std::string out(24 * kSector, '\0');
	const auto number = [&](std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			out[at + i] = out[at + 7 - i] = static_cast<char>(value >> (8 * i) & 0xFF);
		}
	};
	const auto record = [&](std::size_t at, std::uint32_t sector, std::uint32_t size, bool directory, const std::string &name) {
		const std::size_t length = (33 + name.size() + 1) / 2 * 2;
		out[at] = static_cast<char>(length);
		number(at + 2, sector);
		number(at + 10, size);
		out[at + 25] = directory ? 2 : 0;
		out[at + 28] = out[at + 31] = 1;
		out[at + 32] = static_cast<char>(name.size());
		out.replace(at + 33, name.size(), name);
		return at + length;
	};
	const std::size_t volume = 16 * kSector, root = 20 * kSector, data = 21 * kSector;
	out.replace(volume, 7, std::string("\1CD001\1", 7));
	number(volume + 80, 24);
	out[volume + 120] = out[volume + 123] = out[volume + 124] = out[volume + 127] = 1;
	out[volume + 129] = out[volume + 130] = 8;
	record(volume + 156, 20, kSector, true, std::string(1, '\0'));
	out.replace(17 * kSector, 7, std::string("\xFF" "CD001\1", 7));
	std::size_t at = record(root, 20, kSector, true, std::string(1, '\0'));
	at = record(at, 20, kSector, true, std::string(1, '\1'));
	record(at, 21, static_cast<std::uint32_t>(id.size() + 1), false, "UMD_DATA.BIN;1");
	out.replace(data, id.size() + 1, id + "|");
	return out;
}

void put(const std::filesystem::path &file, const std::string &bytes) { std::ofstream(file, std::ios::binary) << bytes; }

void testSettings(const std::filesystem::path &scratch) {
	Settings some;
	for (int i = 0; i < 12; ++i) {
		some.use("/a b/" + std::to_string(i) + "=\xC3\xA9.iso");
	}
	some.use(some.images[3]);
	check(some.images.size() == Settings::kMostImages && some.images[0].starts_with("/a b/8") && some.images[1].starts_with("/a b/11"), "the last ones come first");
	some.look = launcher::Look::Accurate;
	some.graphics = launcher::Graphics::OpenGl;
	some.controls = launcher::Controls::Legacy;
	some.fullscreen = true;
	some.start = launcher::Start::Boot;
	check(launcher::read(launcher::write(some)) == some && launcher::read(launcher::write({})) == Settings{}, "come back");
	check(launcher::read("image=/x\r\nlook=other\nimage=\nimage=/x\n\n=\nlater=1\nimage=/y") == Settings{.images = {"/x", "/y"}}, "what is not known is left out");
	check(launcher::read("image=" + std::string(5000, 'x')) == Settings{} && launcher::read(std::string("image=a\0b", 9)) == Settings{}, "no path");
	Settings odd;
	odd.use("/x\nlook=accurate");
	check(launcher::read(launcher::write(odd)) == Settings{}, "a path of two lines");
	std::mt19937 random(1);
	for (int i = 0; i < 2000; ++i) {
		std::string text = launcher::write(some);
		for (int n = 0; n < 5; ++n) {
			text[random() % text.size()] = static_cast<char>(random() & 0xFF);
		}
		check(launcher::read(text.substr(0, random() % text.size())).images.size() <= Settings::kMostImages, "damaged");
	}
	const auto file = scratch / "new" / "launcher.cfg";
	check(launcher::readFile(file) == Settings{} && launcher::writeFile(file, some).empty() && launcher::readFile(file) == some, "in a file");
	check(launcher::writeFile(file, {}).empty() && launcher::readFile(file) == Settings{}, "in its place");
	check(!launcher::writeFile(file / "below", some).empty(), "where there can be no file");
}

void testArguments() {
	Settings some{.images = {"/a.iso", "/b.iso"}};
	using Words = std::vector<std::string>;
	check(launcher::arguments(some, false) == Words{"/a.iso", "--mode", "enhanced"}, "as it is at first");
	some.look = launcher::Look::Accurate;
	some.controls = launcher::Controls::Legacy;
	some.fullscreen = true;
	some.start = launcher::Start::Boot;
	check(launcher::arguments(some, true) == Words{"/a.iso", "--mode", "accurate", "--controls", "legacy", "--fullscreen", "--boot", "--new"}, "all changed");
	check(std::strcmp(launcher::renderer(launcher::Graphics::Automatic), "auto") == 0 && std::strcmp(launcher::renderer(launcher::Graphics::Vulkan), "vulkan") == 0 &&
			  std::strcmp(launcher::renderer(launcher::Graphics::OpenGl), "opengl") == 0,
		  "renderers");
}

void testDiscs(const std::filesystem::path &scratch) {
	const std::string good = image("UCUS-98645");
	put(scratch / "good.iso", good);
	put(scratch / "other.iso", image("TEST-00001"));
	const auto found = launcher::inspect((scratch / "good.iso").string());
	check(found.playable() && found.id == "UCUS-98645", "the game: " + found.problem);
	const auto other = launcher::inspect((scratch / "other.iso").string());
	check(!other.playable() && other.id == "TEST-00001", "another game: " + other.problem);
	check(!launcher::inspect("/\xC3\xA9\xFF.iso").playable() && launcher::pathOf("/\xC3\xA9.iso").has_value(), "a name that is not UTF-8");
	check(!launcher::inspect((scratch / "none.iso").string()).playable() && !launcher::inspect(scratch.string()).playable(), "no file");
	for (const std::size_t size : {std::size_t{0}, std::size_t{5}, std::size_t{2048}, 16 * std::size_t{2048}, 17 * std::size_t{2048}, 21 * std::size_t{2048}, good.size() - 4 * 2048}) {
		put(scratch / "cut.iso", good.substr(0, size));
		check(!launcher::inspect((scratch / "cut.iso").string()).playable(), "cut to " + std::to_string(size));
	}
}

std::string said(const Form &form) {
	std::string out;
	for (const launcher::Shape &shape : form.draw()) {
		out += shape.text + "\n";
	}
	return out;
}

void focus(Form &form, Item item) {
	for (int i = 0; i < 20 && form.focus() != item; ++i) {
		form.move(1);
	}
	check(form.focus() == item, "focus moves");
}

void testForm(const std::filesystem::path &scratch) {
	const std::string good = (scratch / "good.iso").string(), other = (scratch / "other.iso").string();
	Form form({});
	check(form.focus() == Item::Browse && form.choose() == Asked::Browse, "asks for an image first");
	focus(form, Item::Play);
	check(form.choose() == Asked::Browse, "nothing to play");
	form.use(other);
	check(form.choose() == Asked::Nothing && said(form).contains("UCUS-98645"), "another game is refused, and why is told");
	form.use(good);
	check(form.focus() == Item::Play && form.choose() == Asked::Play, "plays");
	focus(form, Item::Image);
	form.change(1);
	check(form.settings().images.front() == other && !form.disc().playable(), "the one before");
	form.change(-1);
	check(form.settings().images.front() == good && form.disc().playable(), "and back");
	for (const Item item : {Item::Look, Item::Window, Item::Controls, Item::Start}) {
		focus(form, item);
		const Settings before = form.settings();
		check(form.choose() == Asked::Nothing && form.settings() != before, "changes");
		form.change(-1);
		check(form.settings() == before, "changes back");
	}
	focus(form, Item::Keys);
	const Settings unchanged = form.settings();
	form.change(1);
	check(form.choose() == Asked::Keys && form.settings() == unchanged, "asks for the page of keys");
	focus(form, Item::MenuKeys);
	check(form.choose() == Asked::MenuKeys && form.settings() == unchanged, "and for that of the menus");
	focus(form, Item::Graphics);
	form.change(-1);
	check(form.settings().graphics == launcher::Graphics::OpenGl, "from the first to the last");
	focus(form, Item::Campaign);
	form.change(1);
	check(form.newCampaign() && !launcher::write(form.settings()).contains("new"), "a new campaign is not kept as a choice");
	form.played();
	check(!form.newCampaign(), "begun once");
	focus(form, Item::Browse);
	form.move(-1);
	check(form.focus() == Item::Quit && form.choose() == Asked::Quit, "quits");
	std::filesystem::remove(good);
	focus(form, Item::Play);
	check(form.choose() == Asked::Nothing && !form.disc().playable(), "gone since");

	// Each item is where it is drawn, and nothing is drawn past the edges.
	Form pointed({});
	int boxes = 0;
	for (const launcher::Shape &shape : pointed.draw()) {
		const float width = shape.text.empty() ? shape.box.width : static_cast<float>(shape.text.size()) * 8 * shape.size;
		check(shape.box.x >= 0 && shape.box.x + width <= Form::kWidth && shape.box.y + 8 * shape.size <= Form::kHeight, "inside: " + shape.text);
		if (shape.text.empty() && shape.box.width < Form::kWidth) {
			pointed.point(shape.box.x + 1, shape.box.y + 1);
			check(pointed.focus() == launcher::kItems[static_cast<std::size_t>(boxes)], "where it is pointed");
			++boxes;
		}
	}
	check(boxes == static_cast<int>(launcher::kItems.size()), "all are drawn");
	check(pointed.click(1, 1) == Asked::Nothing, "beside them");
	pointed.use("/" + std::string(300, '\xC3') + "\xA9.iso");
	pointed.say(std::string(300, 'x') + "\n");
	for (const launcher::Shape &shape : pointed.draw()) {
		check(shape.box.x + static_cast<float>(shape.text.size()) * 8 * shape.size <= Form::kWidth, "long texts are cut");
	}
}

void testPage() {
	launcher::Page page{"title", "told", std::vector<std::string>(100, std::string(200, 'x')), 3, {"one", std::string(200, 'y')}};
	page.rows[3] = "focused";
	float focus = -1, text = -1;
	std::size_t rows = 0;
	for (const launcher::Shape &shape : launcher::draw(page)) {
		const float width = shape.text.empty() ? shape.box.width : static_cast<float>(shape.text.size()) * 8;
		check(shape.box.x + width <= Form::kWidth && shape.box.y + 8 <= Form::kHeight, "a page's inside: " + shape.text);
		rows += shape.text.starts_with("xxx") || shape.text == "focused" ? 1u : 0u;
		if (shape.text.empty() && shape.box.width < Form::kWidth) {
			focus = shape.box.y;
		} else if (shape.text == "focused") {
			text = shape.box.y;
		}
	}
	check(rows == launcher::Page::kRows && focus > 0 && std::abs(focus - text) < 2, "as many rows as there is room for, and the focus at its own");
	check(launcher::rowAt(100, text + 4) == 3 && launcher::rowAt(100, focus) == 3 && !launcher::rowAt(1, text) && !launcher::rowAt(100, 1) && !launcher::rowAt(100, Form::kHeight - 1), "rows where they are drawn");
	check(launcher::draw(launcher::Page{}).size() == 1, "nothing in it");
}

}  // namespace

int main() {
	const auto scratch = std::filesystem::temp_directory_path() / ("launcher_test_" + std::to_string(std::random_device{}()));
	std::filesystem::create_directories(scratch);
	testSettings(scratch);
	testArguments();
	testDiscs(scratch);
	testForm(scratch);
	testPage();
	std::filesystem::remove_all(scratch);
	std::printf(failures == 0 ? "ok\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
