#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace socom::apps {

// The keyboard on the screen: its movie draws it and asks what is on its keys. docs/re/ui-menus.md
class TextEntry {
public:
	// As a movie asks, "MAXCHAR(15) MAXBYTES(63) TITLE(..) UIVAR(..) FORCETEXT". Nothing if there is no variable in it.
	[[nodiscard]] static std::optional<TextEntry> parse(std::string_view asked);

	// The name of the variable that the text goes to, without its prefix.
	const std::string &variable() const { return variable_; }
	const std::string &title() const { return title_; }
	bool forced() const { return forced_; }  // there has to be a text
	const std::string &text() const { return text_; }
	void set(std::string_view text);

	// A key by its name, as "Q" or "Comma".
	void press(std::string_view key);
	void back();
	// What is on a key: a letter, or the hash of a text that says what it does. Nothing for no such key.
	struct Label {
		std::string letter;
		std::uint32_t text = 0;
	};
	[[nodiscard]] std::optional<Label> label(std::string_view key) const;

private:
	std::string variable_, title_, text_;
	std::size_t mostLetters_ = 15, mostBytes_ = 63;
	bool forced_ = false, shift_ = false, caps_ = false, europe_ = false;
};

}  // namespace socom::apps
