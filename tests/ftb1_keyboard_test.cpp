// Fireteam Bravo 1's keyboard on the screen, on a made-up grid: how the cursor moves and what cross does.
#include <cstdio>
#include <string>

#include "apps/ftb1_keyboard.h"

using namespace socom;
using Done = apps::Ftb1Keyboard::Done;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

// Four rows of five: a key over two cells across (Shift) and one over two down (Enter); Recip is passed over; 64 is the key of '@'.
formats::SoftKeyboard keyboard() {
	return {"MADE", {{"q", "w", "1", "BackSpace", "Enter"}, {"Shift", "Shift", "ParenL", "64", "Enter"}, {"CapsLock", "Recip", "x", "Quote1", "Exit"}, {"Space", "Space", "Space", "Space", "Switch1"}}, ""};
}

bool at(const apps::Ftb1Keyboard &k, std::size_t column, std::size_t row) { return k.column() == column && k.row() == row; }

void moves() {
	apps::Ftb1Keyboard k(keyboard(), 3);
	check(at(k, 0, 0) && k.key() == "q", "it starts on the first cell");
	k.move(-1, 0);
	check(at(k, 4, 0) && k.key() == "Enter", "left round the edge");
	k.move(0, 1);
	check(at(k, 4, 2), "down passes the other cell of the key it is on");
	k.move(0, 1);
	k.move(0, 1);
	check(at(k, 4, 0), "and round the bottom");
	k.move(1, 0);
	k.move(0, 1);
	check(at(k, 0, 1) && k.key() == "Shift", "down onto a key over two cells");
	k.move(1, 0);
	check(at(k, 2, 1), "right passes its other cell");
	k.move(-1, 0);
	check(at(k, 1, 1), "and left keeps the cell it comes to");
	k.move(0, 1);
	check(at(k, 1, 3) && k.key() == "Space", "down passes Recip");
	k.move(1, 0);
	check(at(k, 4, 3) && k.key() == "Switch1", "right passes the rest of a long key");
	k.move(0, 0);
	check(at(k, 4, 3), "no move");
}

void typing() {
	apps::Ftb1Keyboard k(keyboard(), 4);
	check(k.press() == Done::Typing && k.line() == "q", "a letter, small");
	k.move(0, 1);
	k.move(0, 1);
	check(k.key() == "CapsLock" && k.press() == Done::Typing, "CapsLock");
	check(k.capitals() && k.label("q") == "Q" && k.label("1") == "1", "on: the labels are capitals");
	k.move(0, -1);
	k.move(0, -1);
	k.press();
	k.press();
	check(k.line() == "qQQ", "it stays on");
	k.move(0, 1);
	k.move(0, 1);
	k.press();
	check(!k.capitals(), "and goes off");
	k.move(0, -1);
	check(k.key() == "Shift" && k.press() == Done::Typing && k.capitals(), "Shift");
	k.move(0, 1);
	k.move(1, 0);
	check(k.key() == "x", "to x past Recip");
	k.press();
	check(k.line() == "qQQX" && !k.capitals(), "Shift holds for one letter");
	k.press();
	check(k.line() == "qQQX", "the line full, nothing more");
	k.move(0, -1);
	k.move(0, -1);
	k.move(1, 0);
	check(k.key() == "BackSpace" && k.press() == Done::Typing && k.line() == "qQQ", "BackSpace takes off the last");
	k.move(0, 1);
	check(k.key() == "64" && k.press() == Done::Typing && k.line() == "qQQ@", "a key by the code of its character");
	check(k.label("ParenL") == "(" && k.label("Quote1") == "'" && k.label("64") == "@", "labels of keys named by a word for their character");
	check(k.label("Space").empty() && k.label("Enter").empty() && k.label("Switch1").empty(), "no label of the game's words, nor for Space");
	k.move(1, 0);
	check(k.key() == "Enter" && k.press() == Done::Enter, "Enter");
	k.move(0, 1);
	check(k.key() == "Exit" && k.press() == Done::Exit, "Exit");
	k.move(0, 1);
	check(k.key() == "Switch1" && k.press() == Done::NotDone && !k.switched(), "Switch1 with no other keyboard is not done");
	apps::Ftb1Keyboard empty(keyboard(), 2);
	empty.move(-1, 0);
	empty.move(-1, 0);
	check(empty.key() == "BackSpace" && empty.press() == Done::Typing && empty.line().empty(), "BackSpace on nothing");
}

// KEYBOARD2's kind: letters of Latin-1, a sign by its code, a code above a byte, and Switch1 back.
formats::SoftKeyboard accented() {
	return {"ACCENTED", {{"\xC4", "\xDF", "161", "8364", "BackSpace"}, {"Shift", "Shift", "ParenL", "64", "Enter"}, {"CapsLock", "Recip", "x", "Quote1", "Exit"}, {"Space", "Space", "Space", "Space", "Switch1"}}, "MADE"};
}

void switching() {
	formats::SoftKeyboard first = keyboard();
	first.switchTo = "ACCENTED";
	apps::Ftb1Keyboard k(first, 9, accented());
	k.press();
	k.move(0, 2);
	k.press();
	k.move(-1, 0);
	k.move(0, 1);
	check(k.key() == "Switch1" && k.press() == Done::Typing && k.switched() && k.keyboard().name == "ACCENTED" && k.first().name == "MADE",
		  "Switch1 changes to the other keyboard");
	check(at(k, 4, 3) && k.line() == "q" && k.capitals(), "keeping the cursor's cell, the line and CapsLock");
	k.move(0, 1);
	k.move(1, 0);
	check(k.key() == "\xC4" && k.label("\xC4") == "\xC4" && k.press() == Done::Typing && k.line() == "q\xC4", "a capital of Latin-1 with CapsLock");
	k.move(0, 2);
	k.press();
	k.move(0, -2);
	check(k.label("\xC4") == "\xE4" && k.press() == Done::Typing && k.line() == "q\xC4\xE4", "and small without");
	k.move(1, 0);
	k.press();
	k.move(1, 0);
	check(k.label("\xDF") == "\xDF" && k.label("161") == "\xA1" && k.press() == Done::Typing && k.line() == "q\xC4\xE4\xDF\xA1",
		  "\xDF has no capital, and a sign of Latin-1 by its code");
	k.move(1, 0);
	check(k.label("8364").empty() && k.press() == Done::NotDone && k.line() == "q\xC4\xE4\xDF\xA1", "a code above a byte is not done");
	k.move(1, 0);
	k.move(0, -1);
	check(k.key() == "Switch1" && k.press() == Done::Typing && !k.switched() && k.keyboard().name == "MADE", "and back");
}

}  // namespace

int main() {
	moves();
	typing();
	switching();
	apps::Ftb1Keyboard none(formats::SoftKeyboard{}, 3);
	none.move(1, 1);
	check(none.key().empty() && none.press() == Done::NotDone, "a keyboard of no cells");
	if (failures == 0) {
		std::printf("ftb1_keyboard: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
