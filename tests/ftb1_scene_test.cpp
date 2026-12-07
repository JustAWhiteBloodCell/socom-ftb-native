// Fireteam Bravo 1's scenes of menus: scripts that show and hide objects, and what is drawn of them.
#include <array>
#include <bit>
#include <cstdio>
#include <string>
#include <vector>

#include "apps/ftb1_scene.h"

using namespace socom;
using formats::Op;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

constexpr std::uint32_t kLogo = 0x100, kPicture = 0x200, kGroup = 0x300, kOther = 0x400, kRequest = 0x500;

formats::Command command(std::uint16_t number, std::vector<std::uint32_t> operands) {
	formats::Command out;
	out.number = number;
	out.operands = std::move(operands);
	return out;
}
formats::Command active(std::uint32_t object, bool on) { return command(static_cast<std::uint16_t>(Op::Active), {object << 16 | (on ? 1u : 0u)}); }

// Request CAPTION, the script's symbol `name`, into its object `object`: three bytes of nothing, then the characters and a 0.
formats::Command caption(std::uint32_t name, std::uint32_t object, const std::string &text) {
	std::vector<std::uint32_t> operands{name, 0, object};
	const std::string bytes = std::string(3, '\0') + text + '\0';
	for (std::size_t i = 0; i < bytes.size(); ++i) {
		if (i % 4 == 0) {
			operands.push_back(0);
		}
		operands.back() |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])) << (8 * (i % 4));
	}
	return command(static_cast<std::uint16_t>(Op::Program), operands);
}

// A script that does not start with the scene, of one block of commands.
formats::Script called(std::uint32_t name, std::vector<std::uint32_t> symbols, std::vector<std::uint32_t> objects, std::vector<formats::Command> commands) {
	formats::Script out;
	out.name = name;
	out.symbols = std::move(symbols);
	out.objects = std::move(objects);
	out.blocks.push_back(formats::Block{0, true, std::move(commands)});
	return out;
}

constexpr std::uint32_t kTakeMenu = 0x7F525F5E, kCaption = 0xC939B77F, kMenu = 0xFA48, kTitle = 0x71, kHelp = 0x72;

// A menu of three buttons: being highlighted writes the button's number into the help line, but the third's script is not in the program;
// cross on the second writes PRESSED. A script that starts with the scene calls one that hides the menu's node, takes the menu and writes
// its title; the first button's script of being highlighted shows the node again.
void testMenu() {
	formats::Program program;
	constexpr std::uint32_t kHider = 0xD;
	formats::Script open = called(0xA, {0, 0xA, 0, kTakeMenu, kMenu, kCaption, kHider}, {0x2EF8, kTitle},
								  {command(static_cast<std::uint16_t>(Op::CallAnimation), {6u << 24, 0, 0, 0}),
								   command(static_cast<std::uint16_t>(Op::Program), {3, 4, 0, 0}), caption(5, 1, "MAIN MENU")});
	open.starts = true;
	program.scripts.push_back(open);
	program.scripts.push_back(called(kHider, {0, kHider, 0}, {0x2EF8, kMenu}, {active(1, false)}));
	program.scripts.push_back(called(0xB1, {0, 0xB1, 0, kCaption}, {0x2EF8, kHelp, kMenu}, {caption(3, 1, "ONE"), active(2, true)}));
	program.scripts.push_back(called(0xB2, {0, 0xB2, 0, kCaption}, {0x2EF8, kHelp}, {caption(3, 1, "TWO")}));
	program.scripts.push_back(called(0xC2, {0, 0xC2, 0, kCaption}, {0x2EF8, kHelp}, {caption(3, 1, "PRESSED")}));
	formats::UiMenu menu{kMenu, {}};
	for (std::uint32_t i = 1; i <= 3; ++i) {
		menu.buttons.push_back({0x100 * i, 0x10 * i, {{true, formats::kHighlighted, i == 3 ? 0xB3u : 0xB0 + i}, {false, formats::kCrossEvent, i == 2 ? 0xC2u : 0}}});
	}
	using State = apps::Ftb1Scene::State;
	std::map<std::uint32_t, formats::Apart> objects;
	objects[kMenu] = {.above = 0, .shown = true};
	for (const formats::UiButton &button : menu.buttons) {
		objects[button.node] = {.above = 0, .shown = true};
		for (const State state : {State::Normal, State::Active, State::Pressed, State::Disabled}) {
			objects[apps::Ftb1Scene::stateOf(button.node, state)] = {.above = button.node, .shown = true};
		}
	}
	const auto is = [&](const apps::Ftb1Scene &scene, std::uint32_t button, State state) {
		bool only = true;
		for (const State other : {State::Normal, State::Active, State::Pressed, State::Disabled}) {
			only = only && scene.shown(apps::Ftb1Scene::stateOf(button, other)) == (other == state);
		}
		return only;
	};
	const auto words = [](const apps::Ftb1Scene &scene, std::uint32_t node) { return scene.caption(node) ? *scene.caption(node) : std::string("(none)"); };

	apps::Ftb1Scene scene(program, objects, {}, {menu});
	check(scene.menu() == nullptr && is(scene, 0x100, State::Normal) && is(scene, 0x200, State::Normal), "before a menu is taken, every button Normal");
	check(scene.move(1) && scene.press(formats::kCrossEvent) && scene.highlighted() == 0, "the pad does nothing without one");
	scene.step();
	scene.step();
	check(scene.menu() != nullptr && scene.menu()->node == kMenu && scene.highlighted() == 0, "the menu the program is asked to take, its first button highlighted");
	check(is(scene, 0x100, State::Active) && is(scene, 0x200, State::Normal) && is(scene, 0x300, State::Normal), "the highlighted one Active, the rest Normal");
	check(words(scene, kTitle) == "MAIN MENU" && words(scene, kHelp) == "ONE", "the texts written, the help line by the button's script");
	check(scene.caption(0x999) == nullptr, "no text where none was written");
	check(scene.asked().requests.empty(), "neither request is told as not done");
	check(scene.shown(kMenu), "the script of being highlighted runs after the one called before the menu was taken");

	check(scene.move(1), "down");
	scene.step();
	check(scene.highlighted() == 1 && words(scene, kHelp) == "TWO" && is(scene, 0x200, State::Active) && is(scene, 0x100, State::Normal), "to the next");
	check(scene.press(formats::kCrossEvent), "cross");
	scene.step();
	check(words(scene, kHelp) == "PRESSED", "runs the highlighted button's script of cross");
	check(scene.press(7), "a button of the pad that it has no script for does nothing");
	check(!scene.move(-2), "up past the first comes round to the last, whose script of being highlighted is not in the program: told");
	scene.step();
	check(scene.highlighted() == 2 && words(scene, kHelp) == "PRESSED" && is(scene, 0x300, State::Active), "it is highlighted all the same");
	check(scene.move(1) && scene.highlighted() == 0, "down from the last comes round to the first");
}

// Characters into whole words, from a byte of the first, padded with zeros to so many words.
void putText(std::vector<std::uint32_t> &words, std::size_t at, const std::string &text) {
	for (std::size_t i = 0; i < text.size(); ++i) {
		words[at + i / 4] |= static_cast<std::uint32_t>(static_cast<unsigned char>(text[i])) << (8 * (i % 4));
	}
}

// Request C6450278 that opens the made-up keyboard MADE for the variable of symbol 4, at most 2 characters, Enter with a line running
// the script of symbol 5 and with none that of symbol 6.
formats::Command openKeyboard(const std::string &keyboard) {
	std::vector<std::uint32_t> operands(62);
	operands[0] = 3;
	operands[3] = 4u << 16;
	putText(operands, 4, "Name?");
	putText(operands, 20, "VAR");
	operands[36] = operands[37] = 0xFFFFFFFF;
	putText(operands, 38, keyboard);
	operands[55] = 2;
	operands[59] = 5;
	operands[60] = 6;
	return command(static_cast<std::uint16_t>(Op::Program), operands);
}

void testKeyboard() {
	constexpr std::uint32_t kVariable = 0x7A, kEntered = 0xE1, kNone = 0xE2, kBoard = 0x900, kLine = 0x73;
	formats::Program program;
	formats::Script open = called(0xA, {0, 0xA, 0, 0xC6450278, kVariable, kEntered, kNone}, {0x2EF8}, {openKeyboard("MADE")});
	open.starts = true;
	program.scripts.push_back(open);
	program.scripts.push_back(called(kEntered, {0, kEntered, 0, kCaption}, {0x2EF8, kLine}, {caption(3, 1, "ENTERED")}));
	program.scripts.push_back(called(kNone, {0, kNone, 0, kCaption}, {0x2EF8, kLine}, {caption(3, 1, "NONE")}));
	// Whether the variable holds a line (request A0BC6092 in a condition), written into the line.
	constexpr std::uint32_t kAsk = 0xC0;
	formats::Command ask = command(static_cast<std::uint16_t>(Op::If), {}), otherwise = command(static_cast<std::uint16_t>(Op::Else), {}),
					 end = command(static_cast<std::uint16_t>(Op::EndIf), {});
	ask.conditions = {command(static_cast<std::uint16_t>(Op::Program), {4, 5, 0, 0})};
	ask.next = 2;
	ask.end = otherwise.end = otherwise.next = 4;
	program.scripts.push_back(called(kAsk, {0, kAsk, 0, kCaption, 0xA0BC6092, kVariable}, {0x2EF8, kLine}, {ask, caption(3, 1, "HELD"), otherwise, caption(3, 1, "EMPTY"), end}));
	const std::array<std::uint32_t, 1> asking{kAsk};
	std::map<std::uint32_t, formats::Apart> objects;
	objects[kBoard] = {.above = 0, .shown = true};
	std::map<std::string, apps::Ftb1Scene::Keyboard, std::less<>> keyboards;
	keyboards.emplace("MADE", apps::Ftb1Scene::Keyboard{{"MADE", {{"a", "b", "Enter"}}, ""}, kBoard, std::nullopt, 0});
	apps::Ftb1Scene scene(program, objects, {}, {}, keyboards);
	check(!scene.shown(kBoard) && scene.typing() == nullptr, "a keyboard's object is hidden until it opens");
	scene.moveKey(1, 0);
	check(scene.pressKey(), "the pad does nothing on no keyboard");
	scene.step();
	const apps::Ftb1Scene::Typing *typing = scene.typing();
	check(typing != nullptr && scene.shown(kBoard), "the request opens it and shows its object");
	if (typing == nullptr) {
		return;
	}
	check(typing->prompt == "Name?" && typing->variable == kVariable && typing->entered == kEntered && typing->none == kNone, "its prompt, variable and scripts");
	scene.pressKey();
	scene.moveKey(1, 0);
	scene.pressKey();
	scene.pressKey();
	check(scene.typing()->keyboard.line() == "ab", "typing, no more than the most");
	scene.moveKey(1, 0);
	check(scene.pressKey() && scene.typing() == nullptr && !scene.shown(kBoard), "Enter closes it");
	check(scene.line(kVariable) != nullptr && *scene.line(kVariable) == "ab", "and puts the line into the variable");
	scene.step();
	check(scene.caption(kLine) != nullptr && *scene.caption(kLine) == "ENTERED", "its script of Enter with a line runs");
	scene.open(asking);
	scene.step();
	check(*scene.caption(kLine) == "HELD", "the variable holds a line");

	apps::Ftb1Scene empty(program, objects, {}, {}, keyboards);
	empty.step();
	empty.moveKey(-1, 0);
	empty.pressKey();
	empty.step();
	check(empty.line(kVariable) == nullptr && empty.caption(kLine) != nullptr && *empty.caption(kLine) == "NONE", "Enter with none runs the other");
	empty.open(asking);
	empty.step();
	check(*empty.caption(kLine) == "EMPTY", "and the variable holds none");

	check(scene.lines() == std::map<std::uint32_t, std::string>{{kVariable, "ab"}}, "the lines, as a profile keeps them");
	apps::Ftb1Scene kept(program, objects, {}, {}, keyboards);
	kept.restore(scene.lines());
	kept.open(asking);
	kept.step();
	check(kept.line(kVariable) != nullptr && *kept.line(kVariable) == "ab" && *kept.caption(kLine) == "HELD", "a kept line held from the start");

	// A keyboard whose Switch1 changes to another, drawn by its own object; Exit leaves with the line not kept.
	constexpr std::uint32_t kOtherBoard = 0x901;
	objects[kOtherBoard] = {.above = 0, .shown = false};
	std::map<std::string, apps::Ftb1Scene::Keyboard, std::less<>> two;
	two.emplace("MADE", apps::Ftb1Scene::Keyboard{{"MADE", {{"a", "Switch1", "Exit"}}, "OTHER"}, kBoard, formats::SoftKeyboard{"OTHER", {{"b", "Switch1", "Exit"}}, "MADE"}, kOtherBoard});
	apps::Ftb1Scene switching(program, objects, {}, {}, two);
	switching.step();
	switching.pressKey();
	switching.moveKey(1, 0);
	switching.pressKey();
	check(switching.typing()->keyboard.switched() && switching.typing()->object == kOtherBoard && switching.shown(kOtherBoard) && !switching.shown(kBoard),
		  "Switch1 shows the other keyboard's object in place of the first's");
	switching.moveKey(-1, 0);
	switching.pressKey();
	check(switching.typing()->keyboard.line() == "ab", "the line goes on across the switch");
	switching.moveKey(2, 0);
	check(switching.pressKey() && switching.typing() == nullptr && !switching.shown(kOtherBoard) && !switching.shown(kBoard), "Exit closes it");
	switching.step();
	check(switching.line(kVariable) == nullptr && *switching.caption(kLine) == "NONE", "and runs the script of none, the line not kept");

	apps::Ftb1Scene none(program, objects, {}, {}, {});
	none.step();
	check(none.typing() == nullptr && none.asked().requests.count(0xC6450278) == 1, "a keyboard that it does not have is told");
}

}  // namespace

int main() {
	// One script that starts with the scene: it hides the group, shows the picture, fades for half a second, then shows the group,
	// asks the program for something and shows an object that is not there.
	formats::Script script;
	script.name = 0xA;
	script.starts = true;
	script.symbols = {0, 0xA, 0, kRequest};
	script.objects = {0x2EF8, kGroup, kPicture, kOther + 1};  // the first is the scene itself
	script.blocks.push_back(formats::Block{0, true,
							 {active(1, false), active(2, true), command(0x4A, {0x205, 0xFFFFFFFF, std::bit_cast<std::uint32_t>(0.5f)}), active(1, true),
							  command(static_cast<std::uint16_t>(Op::Program), {3, 0}), active(3, true), active(4, true), command(0x99, {})}});
	formats::Program program;
	program.scripts.push_back(script);

	std::map<std::uint32_t, formats::Apart> objects;
	objects[kGroup] = {.above = 0, .shown = true};
	objects[kLogo] = {.above = kGroup, .shown = true};
	objects[kPicture] = {.above = 0, .shown = false};
	const std::vector<std::pair<std::uint32_t, std::uint32_t>> variables{{0x600, 99}};
	apps::Ftb1Scene scene(program, objects, variables);
	check(scene.scripts().variable(0x600) == 99, "variables start as they are given");
	check(scene.shown(kLogo) && !scene.shown(kPicture) && scene.shown(0) && scene.shown(kOther), "as the file has them, before a step");

	scene.step();
	check(!scene.shown(kGroup) && !scene.shown(kLogo) && scene.shown(kPicture), "hidden with what is above it, and shown");
	for (int i = 0; i < 29; ++i) {
		scene.step();
	}
	check(!scene.shown(kLogo), "a fade takes half a second");
	scene.step();
	scene.step();
	check(scene.shown(kGroup) && scene.shown(kLogo), "and then the rest runs");
	const auto &asked = scene.asked();
	check(asked.requests.size() == 1 && asked.requests.count(kRequest) == 1, "requests to the program are told");
	check(asked.objects == 2, "objects that are not in the scene, or not of the script, are told");
	check(asked.commands.count(0x4A) == 1 && asked.commands.count(0x99) == 1, "commands that are not done are told");

	testMenu();
	testKeyboard();
	if (failures == 0) {
		std::printf("ftb1_scene: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
