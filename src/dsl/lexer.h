#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The words of a mission's source. docs/design/mission-dsl.md, section 2.
namespace socom::dsl {

// Where something is in a source: a file of those that were read, line and column from 1.
struct Place {
	std::uint32_t file = 0, line = 1, column = 1;
	bool operator==(const Place &) const = default;
};

struct Message {
	enum class Kind { Error, Warning, Note };
	Kind kind = Kind::Error;
	Place place;
	std::string text;
};

// What went wrong and what is worth saying, at most so many errors: more are counted and not kept.
class Messages {
public:
	static constexpr std::size_t kMostErrors = 100;

	void error(Place place, std::string text);
	void warning(Place place, std::string text);
	void note(Place place, std::string text);

	[[nodiscard]] bool failed() const { return errors_ > 0; }
	[[nodiscard]] std::size_t errors() const { return errors_; }
	[[nodiscard]] const std::vector<Message> &all() const { return all_; }

private:
	std::vector<Message> all_;
	std::size_t errors_ = 0;
};

struct Token {
	enum class Kind {
		End,
		Word,     // a name or a keyword: letters, digits and _, not beginning with a digit
		Number,   // as written, with what follows it of letters: 1.5s, 10f, 0x1E, -3
		Hash,     // #7A3F1C22: the value in number
		Record,   // @12: the number in number
		Text,     // "...": the text without quotes, its escapes undone
		Symbol,   // { } [ ] ( ) , : = += -= < <= > >= == != .. -
		Line,     // the end of a line that has something on it
	};
	Kind kind = Kind::End;
	std::string text;
	std::uint64_t number = 0;
	Place place;
};

// The tokens of a source, ending with End. A comment is # followed by a space, a tab or the end of the line, to the end of it;
// # followed by eight hexadecimal digits is a hash. Errors are told to messages.
[[nodiscard]] std::vector<Token> lex(std::string_view source, std::uint32_t file, Messages &messages);

}  // namespace socom::dsl
