// Fireteam Bravo 1's UI__ entries: which scripts opening a dialog runs, and the text records.
#include <array>
#include <bit>
#include <cstdio>
#include <string>
#include <vector>

#include "formats/ui_scene.h"

using namespace socom;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

using Bytes = std::vector<std::byte>;

void put(Bytes &out, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		out[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

// Two dialogs: the first's name at 40 with three slots at 100, a script, an empty one and another script; the second's name at 80 with none.
Bytes entry() {
	Bytes out(0x100 + 3 * 0x50);
	const auto name = [&](std::size_t at, const std::string &text) {
		for (std::size_t i = 0; i < text.size(); ++i) {
			out[at + i] = static_cast<std::byte>(text[i]);
		}
	};
	put(out, 0x30, 0x100);
	put(out, 0x34, 0x100 + 3 * 0x50);
	name(0x40, "dlgMenu.rdr");
	put(out, 0x70, 0x100);
	put(out, 0x74, 0x100);
	name(0x80, "dlgOther.rdr");
	put(out, 0x100, 1);
	put(out, 0x104, 0xAAAA);
	put(out, 0x150, 0);
	put(out, 0x154, 0xBBBB);
	put(out, 0x1A0, 1);
	put(out, 0x1A4, 0xCCCC);
	return out;
}

// A text record at an offset: its head, node 0x51, its characters after it, a font and a size and a color.
void text(Bytes &out, std::size_t at, std::uint32_t kind, const std::string &chars, std::uint32_t room) {
	put(out, at, kind);
	put(out, at + 4, 0xEEC2DA6D);
	put(out, at + 8, 0x51);
	put(out, at + 0xC, static_cast<std::uint32_t>(at + 0xC));
	put(out, at + 0x10, static_cast<std::uint32_t>(at + 0xC));
	put(out, at + 0x14, 0x8D288C);
	put(out, at + 0x20, static_cast<std::uint32_t>(at + 0xE0));
	put(out, at + 0x24, room);
	put(out, at + 0x28, static_cast<std::uint32_t>(chars.size()));
	put(out, at + 0x30, 0xF0F0);
	put(out, at + 0x48, std::bit_cast<std::uint32_t>(0.25f));
	const std::array<float, 4> color{1, 0.5f, 0.25f, 0.75f};
	for (std::size_t i = 0; i < 4; ++i) {
		put(out, at + 0x60 + 4 * i, std::bit_cast<std::uint32_t>(color[i]));
	}
	for (std::size_t i = 0; i < chars.size(); ++i) {
		out[at + 0xE0 + i] = static_cast<std::byte>(chars[i]);
	}
}

void testTexts() {
	Bytes bytes(0x400);
	text(bytes, 0x10, 0x5C6A450F, "Hello", 5);
	text(bytes, 0x200, 0x5E6A383A, "", 13);
	const auto texts = formats::uiTexts(bytes);
	check(texts && texts->size() == 2, "both kinds of text record");
	if (texts && texts->size() == 2) {
		const formats::UiText &first = texts->front();
		check(first.node == 0x51 && first.chars == "Hello" && first.font == 0xF0F0 && first.size == 0.25f, "a text's node, characters, font and size");
		check(first.color == std::array<float, 4>{1, 0.5f, 0.25f, 0.75f}, "its color");
		check(texts->back().chars.empty(), "a text that the program fills in");
		check(!first.button && texts->back().button, "a button's words by their kind");
		check(first.align == formats::UiText::Align::Left, "a line that starts at its node");
		check(first.above == 25, "with its top 25 texels above it");
		check(first.variable == 0, "showing no variable");
	}
	Bytes bound = bytes;
	put(bound, 0x10 + 0xC4, 0xB0B0);
	check(formats::uiTexts(bound) && formats::uiTexts(bound)->front().variable == 0, "a word at C4 without the mark at C0 is no variable");
	put(bound, 0x10 + 0xC0, 0x0086A970);
	check(formats::uiTexts(bound) && formats::uiTexts(bound)->front().variable == 0xB0B0, "one that shows a variable's text");
	Bytes aligned = bytes;
	aligned[0x10 + 0x94] = std::byte{0x61};
	check(formats::uiTexts(aligned) && formats::uiTexts(aligned)->front().align == formats::UiText::Align::Centre, "one centred on it, by the low bits only");
	aligned[0x10 + 0x94] = std::byte{0xB0};
	check(formats::uiTexts(aligned) && formats::uiTexts(aligned)->front().above == 15, "or 15, by bit 4");
	aligned[0x10 + 0x94] = std::byte{0x02};
	check(formats::uiTexts(aligned) && formats::uiTexts(aligned)->front().align == formats::UiText::Align::Right, "one that ends there");
	aligned[0x10 + 0x94] = std::byte{0x03};
	check(!formats::uiTexts(aligned), "an alignment that is not known");
	Bytes other = bytes;
	put(other, 0x10, 0x12345678);
	check(formats::uiTexts(other) && formats::uiTexts(other)->size() == 1, "a record of another kind is not a text");
	put(other, 0x200 + 0x10, 0);
	check(formats::uiTexts(other) && formats::uiTexts(other)->empty(), "nor one whose list does not point at itself");
	Bytes bad = bytes;
	put(bad, 0x10 + 0x24, 4);
	check(!formats::uiTexts(bad), "more characters than room");
	bad = bytes;
	put(bad, 0x10 + 0x20, 0x3FE);
	check(!formats::uiTexts(bad), "characters past the end");
	for (std::size_t n = 0; n <= bytes.size(); ++n) {
		(void)formats::uiTexts(std::span(bytes).first(n));
	}
}

// A button of the title's kind at 10: its words' record at 40, two slots at 200: the script of being highlighted, and that of cross.
void testButtons() {
	Bytes bytes(0x300);
	put(bytes, 0x10, 0xFAD226AE);
	put(bytes, 0x1C, 0x1C);
	put(bytes, 0x20, 0x1C);
	put(bytes, 0x24, 0x8D288C);
	put(bytes, 0x10 + 0x28, 0x200);
	put(bytes, 0x10 + 0x2C, 0x2A0);
	text(bytes, 0x40, 0x5E6A383A, "GO", 2);
	put(bytes, 0x200, 1);
	put(bytes, 0x204, 0xAAAA);
	put(bytes, 0x24C, 2);
	put(bytes, 0x254, 0xBBBB);
	put(bytes, 0x29C, 9);
	const auto buttons = formats::uiButtons(bytes);
	check(buttons && buttons->size() == 1, "a button");
	if (buttons && buttons->size() == 1) {
		const formats::UiButton &button = buttons->front();
		check(button.words == 0x51 && button.node == 0, "the node of the words it holds");
		check(button.slots == std::vector<formats::UiSlot>{{true, 2, 0xAAAA}, {false, 9, 0xBBBB}}, "its slots in order: a state or a pad's button, the event, the script");
		check(button.script(true, formats::kHighlighted) == 0xAAAA && button.script(false, formats::kCrossEvent) == 0xBBBB, "the script of an event");
		check(button.script(false, formats::kHighlighted) == 0 && button.script(true, formats::kCrossEvent) == 0, "by both what and which event");
	}
	Bytes bad = bytes;
	put(bad, 0x10 + 0x2C, 0x2A0 + 0x10);
	check(!formats::uiButtons(bad), "slots that are not whole");
	put(bad, 0x10 + 0x2C, 0x1000);
	check(!formats::uiButtons(bad), "slots past the end");
	put(bad, 0x10 + 0x28, 0x4);
	put(bad, 0x10 + 0x2C, 0x54);
	check(!formats::uiButtons(bad), "slots before the button");
	for (std::size_t n = 0; n <= bytes.size(); n += 3) {
		(void)formats::uiButtons(std::span(bytes).first(n));
	}
}

// A list of buttons at 10 whose record at 40 lists two buttons at 400 and 100: the first with its words' record at 420, node 0xB1, one
// slot at 700 and its words' colours; the second with node 0xB2, no slots and no colours.
Bytes menus() {
	Bytes out(0x800);
	put(out, 0x10, 0xF20E10B8);
	put(out, 0x14, 0xEEC2DA6D);
	put(out, 0x1C, 0x1C);
	put(out, 0x20, 0x1C);
	put(out, 0x24, 0x8D288C);
	put(out, 0x30, 0x40);
	put(out, 0x34, 0xFA48);
	put(out, 0x44, 0x80);
	put(out, 0x48, 0x88);
	put(out, 0x80, 0x400);
	put(out, 0x84, 0x100);
	text(out, 0x420, 0x5C6A450F, "GO", 2);
	put(out, 0x500, 0xB1);
	const std::array<float, 9> colors{227, 241, 255, 255, 255, 255, 120, 120, 0};
	for (std::size_t i = 0; i < colors.size(); ++i) {
		put(out, 0x5E8 + 4 * i, std::bit_cast<std::uint32_t>(colors[i]));
	}
	put(out, 0x610, 0x700);
	put(out, 0x614, 0x750);
	put(out, 0x700, 0);
	put(out, 0x704, 0xCCCC);
	put(out, 0x74C, 9);
	text(out, 0x120, 0x5C6A450F, "", 0);
	put(out, 0x200, 0xB2);
	put(out, 0x310, 0x700);
	put(out, 0x314, 0x700);
	return out;
}

void testMenus() {
	const Bytes bytes = menus();
	const auto read = formats::uiMenus(bytes);
	check(read && read->size() == 1, "a list of buttons");
	if (read && read->size() == 1 && read->front().buttons.size() == 2) {
		const formats::UiMenu &menu = read->front();
		check(menu.node == 0xFA48, "its node");
		check(menu.buttons[0].node == 0xB1 && menu.buttons[0].words == 0x51 && menu.buttons[1].node == 0xB2, "its buttons in its order, their nodes and words");
		check(menu.buttons[0].script(false, formats::kCrossEvent) == 0xCCCC && menu.buttons[1].slots.empty(), "their scripts");
		const formats::UiButton &first = menu.buttons[0];
		check(first.color(formats::UiButtonState::Normal) == std::array<float, 3>{227 / 255.0f, 241 / 255.0f, 1}, "its words' colour as it is");
		check(first.color(formats::UiButtonState::Highlighted) == std::array<float, 3>{1, 1, 1}, "highlighted");
		check(first.color(formats::UiButtonState::Disabled) == std::array<float, 3>{120 / 255.0f, 120 / 255.0f, 0}, "disabled");
		check(!menu.buttons[1].color(formats::UiButtonState::Highlighted), "none for a button without colours");
	} else {
		check(false, "two buttons");
	}
	const auto damaged = [&](std::size_t at, std::uint32_t value, const std::string &what) {
		Bytes bad = bytes;
		put(bad, at, value);
		check(!formats::uiMenus(bad), what);
	};
	damaged(0x48, 0x86, "a list of places that is not whole");
	damaged(0x48, 0x1000, "a list past the end");
	damaged(0x30, 0x7FC, "the record of the list past the end");
	damaged(0x84, 0x7F0, "a button past the end");
	damaged(0x420, 0x12345678, "a button without its words");
	damaged(0x614, 0x760, "slots that are not whole");
	damaged(0x610, 0x800, "slots that end before they begin");
	damaged(0x5EC, std::bit_cast<std::uint32_t>(256.0f), "a colour above 255");
	damaged(0x5F0, std::bit_cast<std::uint32_t>(-1.0f), "a colour below 0");
	damaged(0x5F4, 0x7FC00000, "a colour that is not a number");
	Bytes other = bytes;
	put(other, 0x20, 0);
	check(formats::uiMenus(other) && formats::uiMenus(other)->empty(), "not a list whose own list does not point at itself");
	for (std::size_t n = 0; n <= bytes.size(); n += 4) {
		(void)formats::uiMenus(std::span(bytes).first(n));
	}
}

}  // namespace

int main() {
	testTexts();
	testButtons();
	testMenus();
	const Bytes bytes = entry();
	const auto menu = formats::dialogScripts(bytes, "dlgMenu.rdr");
	check(menu && *menu == std::vector<std::uint32_t>{0xAAAA, 0xCCCC}, "the scripts of a dialog, in order, without slots of another kind");
	const auto other = formats::dialogScripts(bytes, "dlgOther.rdr");
	check(other && other->empty(), "a dialog that runs nothing");
	check(!formats::dialogScripts(bytes, "dlgNone.rdr"), "a dialog that is not there");
	check(!formats::dialogScripts(bytes, "dlgMenu"), "only a whole name");
	check(!formats::dialogScripts(bytes, ""), "no name");

	Bytes bad = bytes;
	put(bad, 0x34, 0x100 + 0x40);
	check(!formats::dialogScripts(bad, "dlgMenu.rdr"), "slots that are not whole");
	put(bad, 0x34, 0x10000);
	check(!formats::dialogScripts(bad, "dlgMenu.rdr"), "a list past the end");
	put(bad, 0x30, 0x200);
	put(bad, 0x34, 0x100);
	check(!formats::dialogScripts(bad, "dlgMenu.rdr"), "a list that ends before it begins");
	for (std::size_t n = 0; n <= bytes.size(); n += 5) {
		(void)formats::dialogScripts(std::span(bytes).first(n), "dlgMenu.rdr");
	}

	if (failures == 0) {
		std::printf("ui_scene: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
