#pragma once

#include <expected>
#include <string>
#include <vector>

#include "disc/disc.h"
#include "formats/zrdr.h"

// The keyboards on the screen of Fireteam Bravo 1, from UI.ZDB's UIParams.rdr (docs/re/ftb1.md, the screen keyboard).
namespace socom::formats {

struct SoftKeyboard {
	std::string name;
	// Rows of cells, each the name of its key; a key over several cells names each of them. A number names the key of the character
	// with that code, as "34".
	std::vector<std::vector<std::string>> grid;
	std::string switchTo;  // the keyboard that its key Switch1 changes to; empty for none
	bool operator==(const SoftKeyboard &) const = default;
};

// The list under SoftKeyboards, in its order. Every row of a grid has as many cells as the first.
[[nodiscard]] std::expected<std::vector<SoftKeyboard>, disc::Error> softKeyboards(const Zrdr &params);

}  // namespace socom::formats
