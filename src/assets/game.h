#pragma once

#include <string>
#include <vector>

#include "formats/readers.h"

// What the library needs to know of the game it reads, handed to it by the game's profile (docs/design/games.md).
namespace socom::assets {

// Which files of a disc hold what.
struct Layout {
	std::vector<std::string> missions;  // names of the files of a mission for one player, in its level's directory
	std::string dynamic;                // the same for the dynamic kind of mission
	std::string common;                 // before a mission's file name: the file of the models it shares
	std::string global;                 // name of the file of what all missions share
};

struct Game {
	Layout files;
	formats::Readers readers;  // all of them set
};

}  // namespace socom::assets
