#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "formats/soft_keyboard.h"

// Fireteam Bravo 1's keyboard on the screen (docs/re/ftb1.md, the screen keyboard): a cursor on a grid of keys, and the line typed.
namespace socom::apps {

class Ftb1Keyboard {
public:
	// most: how many characters the line takes. other: the keyboard that its key Switch1 changes to, if it has one.
	Ftb1Keyboard(formats::SoftKeyboard keyboard, std::size_t most, std::optional<formats::SoftKeyboard> other = std::nullopt);

	// Moves the cursor a key across (right is +1) or down (+1): a cell at a time, round at the edges, to the first cell of another key
	// that is not passed over.
	void move(int across, int down);

	enum class Done {
		Typing,   // it took the key, or it was full
		Enter,    // the line is done
		Exit,     // the keyboard is left
		NotDone,  // a key whose work is not done here: of a character above a byte, or Switch1 with no other keyboard
	};
	// Cross on the key under the cursor. Switch1 changes to the other keyboard, and back, keeping the cursor's cell, the line, CapsLock
	// and Shift.
	Done press();

	[[nodiscard]] const std::string &line() const { return line_; }
	[[nodiscard]] std::string_view key() const;  // under the cursor
	[[nodiscard]] std::size_t column() const { return column_; }
	[[nodiscard]] std::size_t row() const { return row_; }
	// Whether letters come out as capitals: CapsLock on, or Shift pressed and no letter since. Both at once was not seen in the game and
	// gives capitals.
	[[nodiscard]] bool capitals() const { return capsLock_ || shift_; }
	// What is on a key of one character: that character, a letter as capitals() says; empty for a key of a word or of a character above
	// a byte.
	[[nodiscard]] std::string label(std::string_view key) const;
	// The keyboard that the cursor is on: the first, or after Switch1 the other.
	[[nodiscard]] const formats::SoftKeyboard &keyboard() const { return keyboard_; }
	// Whether Switch1 changed to the other keyboard, and the first keyboard either way.
	[[nodiscard]] bool switched() const { return switched_; }
	[[nodiscard]] const formats::SoftKeyboard &first() const { return switched_ ? *other_ : keyboard_; }

private:
	formats::SoftKeyboard keyboard_;
	std::optional<formats::SoftKeyboard> other_;
	bool switched_ = false;
	std::size_t most_;
	std::size_t column_ = 0, row_ = 0;
	std::string line_;
	bool capsLock_ = false, shift_ = false;

	[[nodiscard]] bool passedOver(std::size_t column, std::size_t row) const;
};

}  // namespace socom::apps
