#include "game/profile.h"

#include <utility>

namespace socom::game {

// Its commands are Fireteam Bravo 2's but for their numbers from 54 on, and 4E, which is its own; its WAIT_UNTIL has one
// word before its conditions (docs/re/missions-ftb1.md, confirmed from the game's table in memory). Where a mission's
// files are does not fit a list of names (PNNN.ZDB and five beside it), so none are given and the library finds no mission.
Ftb1::Ftb1()
	: assets_{.files = {},
			  .readers = {.mesh = std::make_shared<const formats::Mesh180>(),
						  .level = std::make_shared<const formats::LevelNodes>(),
						  .commands = std::make_shared<const formats::CommandWords>(
							  std::vector<formats::CommandWords::Range>{{0x00, 0x4D, 0x00}, {0x4F, 0x53, 0x4F}, {0x54, 0x69, 0x5C}, {0x6A, 0xA0, 0x73}}, 1)}} {}

std::unique_ptr<const Profile> profileFor(Title title) {
	switch (title) {
	case Title::Ftb2:
		return std::make_unique<const Ftb2>();
	case Title::Ftb1:
		return std::make_unique<const Ftb1>();
	}
	std::unreachable();  // every title has a case, and -Wswitch says when one is missing
}

std::expected<std::unique_ptr<const Profile>, Error> profileFor(std::string_view discId) {
	return identify(discId).transform([](Title title) { return profileFor(title); });
}

}  // namespace socom::game
