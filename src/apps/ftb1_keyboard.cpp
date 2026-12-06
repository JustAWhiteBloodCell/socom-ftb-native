#include "ftb1_keyboard.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <utility>

namespace socom::apps {

namespace {

// Keys that the cursor passes over (docs/re/ftb1.md, the screen keyboard): the game shows no label on them; why is not known.
constexpr std::array<std::string_view, 3> kPassedOver{"Recip", "Legend", "null"};
// Keys of one character named by a word.
constexpr std::array<std::pair<std::string_view, char>, 4> kNamed{{{"ParenL", '('}, {"ParenR", ')'}, {"Quote1", '\''}, {"Space", ' '}}};

// The character that a key types, or 0 for a key of a word: a name of one character is it, a number of more is its code.
char characterOf(std::string_view key) {
	if (key.size() == 1) {
		return key.front();
	}
	if (const auto named = std::ranges::find(kNamed, key, &std::pair<std::string_view, char>::first); named != kNamed.end()) {
		return named->second;
	}
	unsigned code = 0;
	const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), code);
	return error == std::errc() && end == key.data() + key.size() && code > ' ' && code < 0x7F ? static_cast<char>(code) : '\0';
}

}  // namespace

Ftb1Keyboard::Ftb1Keyboard(formats::SoftKeyboard keyboard, std::size_t most) : keyboard_(std::move(keyboard)), most_(most) {}

std::string_view Ftb1Keyboard::key() const {
	return row_ < keyboard_.grid.size() && column_ < keyboard_.grid[row_].size() ? std::string_view(keyboard_.grid[row_][column_]) : std::string_view();
}

bool Ftb1Keyboard::passedOver(std::size_t column, std::size_t row) const {
	return std::ranges::contains(kPassedOver, keyboard_.grid[row][column]);
}

void Ftb1Keyboard::move(int across, int down) {
	if (keyboard_.grid.empty() || keyboard_.grid.front().empty() || (across == 0 && down == 0)) {
		return;
	}
	const auto rows = static_cast<std::ptrdiff_t>(keyboard_.grid.size()), columns = static_cast<std::ptrdiff_t>(keyboard_.grid.front().size());
	const std::string_view from = key();
	auto column = static_cast<std::ptrdiff_t>(column_), row = static_cast<std::ptrdiff_t>(row_);
	for (std::ptrdiff_t left = rows * columns; left > 0; --left) {
		column = ((column + across) % columns + columns) % columns;
		row = ((row + down) % rows + rows) % rows;
		const auto c = static_cast<std::size_t>(column), r = static_cast<std::size_t>(row);
		if (keyboard_.grid[r][c] != from && !passedOver(c, r)) {
			column_ = c;
			row_ = r;
			return;
		}
	}
}

Ftb1Keyboard::Done Ftb1Keyboard::press() {
	const std::string_view pressed = key();
	if (pressed == "Enter") {
		return Done::Enter;
	}
	if (pressed == "BackSpace") {
		if (!line_.empty()) {
			line_.pop_back();
		}
		return Done::Typing;
	}
	if (pressed == "CapsLock") {
		capsLock_ = !capsLock_;
		return Done::Typing;
	}
	if (pressed == "Shift") {
		shift_ = !shift_;
		return Done::Typing;
	}
	const char typed = characterOf(pressed);
	if (typed == '\0') {
		return Done::NotDone;
	}
	if (line_.size() < most_) {
		const bool letter = std::isalpha(static_cast<unsigned char>(typed)) != 0;
		line_.push_back(letter ? static_cast<char>(capitals() ? std::toupper(static_cast<unsigned char>(typed)) : std::tolower(static_cast<unsigned char>(typed))) : typed);
		if (letter) {
			shift_ = false;
		}
	}
	return Done::Typing;
}

std::string Ftb1Keyboard::label(std::string_view key) const {
	const char shown = characterOf(key);
	if (shown == '\0' || shown == ' ') {
		return {};
	}
	const auto c = static_cast<unsigned char>(shown);
	return std::string(1, std::isalpha(c) != 0 ? static_cast<char>(capitals() ? std::toupper(c) : std::tolower(c)) : shown);
}

}  // namespace socom::apps
