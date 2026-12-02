#pragma once

#include "dsl/lexer.h"

// The shape of a mission's source, before what its words mean: forms, one to a line, of items; lists, tuples and blocks nest.
// docs/design/mission-dsl.md, section 2.
namespace socom::dsl {

struct Item;

// What a line says, with any blocks it opens. A form goes on after a block that closes on its line: } elseif ... {
struct Form {
	std::vector<Item> items;
	Place place;
};

struct Item {
	enum class Kind { Word, Number, Hash, Record, Text, Symbol, List, Tuple, Block };
	Kind kind = Kind::Word;
	std::string text;            // of a word, number, symbol, text; [ ( { for the others
	std::uint64_t number = 0;    // of a hash or record
	Place place;
	std::vector<std::vector<Item>> elements;  // of a list or tuple, between commas
	std::vector<Form> forms;                  // of a block

	[[nodiscard]] bool is(std::string_view word) const { return (kind == Kind::Word || kind == Kind::Symbol) && text == word; }
};

// How deep lists, tuples and blocks may nest in a source.
inline constexpr std::size_t kMostNesting = 64;

// The forms of tokens that end with End. What does not fit is told to messages, and the rest is read on.
[[nodiscard]] std::vector<Form> parse(const std::vector<Token> &tokens, Messages &messages);

}  // namespace socom::dsl
