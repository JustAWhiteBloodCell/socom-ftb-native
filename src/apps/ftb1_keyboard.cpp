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
constexpr unsigned kFirstLatin = 0xA1;  // ¡, the first sign above ASCII on a keyboard
// Keys of one character named by a word.
constexpr std::array<std::pair<std::string_view, char>, 4> kNamed{{{"ParenL", '('}, {"ParenR", ')'}, {"Quote1", '\''}, {"Space", ' '}}};

// The character that a key types, or 0 for a key of a word: a name of one byte is it, a number of more is its code. The fonts take a byte
// as Latin-1 (docs/re/ftb1.md, the screen keyboard); a code above a byte is 0 here, as the line is of bytes.
char characterOf(std::string_view key) {
	if (key.size() == 1) {
		return key.front();
	}
	if (const auto named = std::ranges::find(kNamed, key, &std::pair<std::string_view, char>::first); named != kNamed.end()) {
		return named->second;
	}
	unsigned code = 0;
	const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), code);
	const bool shown = (code > ' ' && code < 0x7F) || (code >= kFirstLatin && code <= 0xFF);
	return error == std::errc() && end == key.data() + key.size() && shown ? static_cast<char>(static_cast<unsigned char>(code)) : '\0';
}

// Letters of Latin-1: ASCII's, and the accented ones whose capitals are 20 below them, but for the signs × and ÷ between. ß and ÿ have no
// capital of a byte and stay as they are.
constexpr unsigned char kLatinCapitals = 0xC0, kLatinSmalls = 0xE0, kTimes = 0xD7, kDivide = 0xF7, kSharpS = 0xDF, kYDiaeresis = 0xFF;
constexpr unsigned char kCase = 0x20;

bool letter(unsigned char c) {
	return std::isalpha(c) != 0 || (c >= kLatinCapitals && c != kTimes && c != kDivide);
}

char asCapital(unsigned char c, bool capital) {
	if (c < 0x80) {
		return static_cast<char>(capital ? std::toupper(c) : std::tolower(c));
	}
	if (!letter(c) || c == kSharpS || c == kYDiaeresis) {
		return static_cast<char>(c);
	}
	const bool small = c >= kLatinSmalls;
	return static_cast<char>(capital == small ? (small ? c - kCase : c + kCase) : c);
}

}  // namespace

Ftb1Keyboard::Ftb1Keyboard(formats::SoftKeyboard keyboard, std::size_t most, std::optional<formats::SoftKeyboard> other)
	: keyboard_(std::move(keyboard)), other_(std::move(other)), most_(most) {}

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
	if (pressed == "Exit") {
		return Done::Exit;
	}
	if (pressed == "Switch1") {
		if (!other_) {
			return Done::NotDone;
		}
		std::swap(keyboard_, *other_);
		switched_ = !switched_;
		return Done::Typing;
	}
	const char typed = characterOf(pressed);
	if (typed == '\0') {
		return Done::NotDone;
	}
	if (line_.size() < most_) {
		const auto c = static_cast<unsigned char>(typed);
		line_.push_back(asCapital(c, capitals()));
		if (letter(c)) {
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
	return std::string(1, asCapital(static_cast<unsigned char>(shown), capitals()));
}

}  // namespace socom::apps
