#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "formats/readers.h"

// What the library needs to know of the game it reads, handed to it by the game's profile (docs/design/games.md).
namespace socom::assets {

// Which files of a disc hold what.
struct Layout {
	std::vector<std::string> missions;  // names of the files of a mission for one player, in its level's directory; # is any digit
	std::string dynamic;                // the same for the dynamic kind of mission
	std::string common;                 // before a mission's file name: the file of the models it shares
	std::string global;                 // name of the file of what all missions share
};

// Whether a file's name is of a pattern of Layout: the same, but that # stands for any digit.
[[nodiscard]] constexpr bool matches(std::string_view pattern, std::string_view name) {
	if (pattern.size() != name.size()) {
		return false;
	}
	for (std::size_t i = 0; i < name.size(); ++i) {
		if (pattern[i] == '#' ? name[i] < '0' || name[i] > '9' : pattern[i] != name[i]) {
			return false;
		}
	}
	return true;
}

struct Game {
	Layout files;
	formats::Readers readers;  // all of them set
};

}  // namespace socom::assets
