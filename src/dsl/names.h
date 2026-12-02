#pragma once

#include <map>

#include "dsl/syntax.h"

// The names of a mission's source: what each stands for, and that every word is one or a word of the language.
// docs/design/mission-dsl.md, section 4.
namespace socom::dsl {

struct Name {
	std::string text;
	std::uint32_t hash = 0;
	bool label = false;     // ours or yours for a hash; else a true name, whose CRC-32 the hash is
	std::string declared;   // the word that declared it, or names
	Place place;
};

struct Names {
	std::map<std::string, Name> byText;
};

// Whether a word is one of the language's own.
[[nodiscard]] bool keyword(std::string_view word);

// Collects the names of the forms and checks every word against them. Errors and suggestions go to messages.
[[nodiscard]] Names checkNames(const std::vector<Form> &forms, Messages &messages);

// How many single changes make one text another, at most limit + 1.
[[nodiscard]] std::size_t distance(std::string_view a, std::string_view b, std::size_t limit);

}  // namespace socom::dsl
