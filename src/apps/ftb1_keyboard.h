#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "formats/soft_keyboard.h"

// Fireteam Bravo 1's keyboard on the screen (docs/re/ftb1.md, the screen keyboard): a cursor on a grid of keys, and the line typed.
namespace socom::apps {

class Ftb1Keyboard {
public:
	// most: how many characters the line takes.
	Ftb1Keyboard(formats::SoftKeyboard keyboard, std::size_t most);

	// Moves the cursor a key across (right is +1) or down (+1): a cell at a time, round at the edges, to the first cell of another key
	// that is not passed over.
	void move(int across, int down);

	enum class Done {
		Typing,   // it took the key, or it was full
		Enter,    // the line is done
		NotDone,  // a key whose work is not done here: Exit, Switch1
	};
	// Cross on the key under the cursor.
	Done press();

	[[nodiscard]] const std::string &line() const { return line_; }
	[[nodiscard]] std::string_view key() const;  // under the cursor
	[[nodiscard]] std::size_t column() const { return column_; }
	[[nodiscard]] std::size_t row() const { return row_; }
	// Whether letters come out as capitals: CapsLock on, or Shift pressed and no letter since. Both at once was not seen in the game and
	// gives capitals.
	[[nodiscard]] bool capitals() const { return capsLock_ || shift_; }
	// What is on a key of one character: that character, a letter as capitals() says; empty for a key of a word.
	[[nodiscard]] std::string label(std::string_view key) const;
	[[nodiscard]] const formats::SoftKeyboard &keyboard() const { return keyboard_; }

private:
	formats::SoftKeyboard keyboard_;
	std::size_t most_;
	std::size_t column_ = 0, row_ = 0;
	std::string line_;
	bool capsLock_ = false, shift_ = false;

	[[nodiscard]] bool passedOver(std::size_t column, std::size_t row) const;
};

}  // namespace socom::apps
