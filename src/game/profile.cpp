#include "game/profile.h"

#include <utility>

namespace socom::game {

// Its commands are Fireteam Bravo 2's but for their numbers from 54 on, and 4E, which is its own; its WAIT_UNTIL has one
// word before its conditions (docs/re/missions-ftb1.md, confirmed from the game's table in memory). A campaign mission
// is PNNN.ZDB in its level's directory, beside VCOMMON_PNNN.ZDB, as Fireteam Bravo 2's SP.ZDB is; the five others
// beside it (PNNN_HE and so on) are other kinds of game. It has no dynamic missions. Its characters are all in one
// CHAR of GLOBAL.ZDB; a mission's MSNv names the types of its player and teammate (docs/re/missions-ftb1.md).
Ftb1::Ftb1()
	: assets_{.files = {.missions = {"P###.ZDB"}, .dynamic = "", .common = "VCOMMON_", .global = "GLOBAL.ZDB", .globalCast = true},
			  .readers = {.mesh = std::make_shared<const formats::Mesh180>(),
						  .level = std::make_shared<const formats::LevelNodes>(),
						  .commands = std::make_shared<const formats::CommandWords>(
							  std::vector<formats::CommandWords::Range>{{0x00, 0x4D, 0x00}, {0x4F, 0x53, 0x4F}, {0x54, 0x69, 0x5C}, {0x6A, 0xA0, 0x73}}, 1),
						  .mission = std::make_shared<const formats::MissionObjectives>(),
						  .characters = std::make_shared<const formats::Characters3c0>(),
						  .named = std::make_shared<const formats::NamedMsnv1a0>(),
						  .weapons = std::make_shared<const formats::Weapons004>()},
			  .cast = assets::Cast::Named} {}

std::expected<sim::Rules, Error> Ftb1::rules() const {
	return std::unexpected(Error{ErrorCode::Unsupported, "Fireteam Bravo: how the player moves and looks is not measured yet"});
}

std::expected<const sim::Grading *, Error> Ftb1::grading() const {
	return std::unexpected(Error{ErrorCode::Unsupported, "Fireteam Bravo: how a mission is graded is not known yet"});
}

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
