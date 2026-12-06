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

// docs/re/gameplay-player.md, "Fireteam Bravo 1": speeds, stance scales, pitch limits and stance changes are Fireteam
// Bravo 2's; it turns in place by its own curve, capped, turns while moving by its own table, and pitches slower.
std::expected<sim::Rules, Error> Ftb1::rules() const {
	sim::Rules rules = sim::rules::all();
	rules.stillLinear = 0.46438f;
	rules.stillFifth = 2.32201f;
	rules.stillMost = 2.3220f;
	rules.turnPoints = {{0, 0, 0},
						{7, 0.0419f, 0.0407f},
						{13, 0.0769f, 0.0711f},
						{20, 0.1163f, 0.1019f},
						{32, 0.1820f, 0.1543f},
						{45, 0.2589f, 0.2269f},
						{58, 0.3574f, 0.3409f},
						{71, 0.5028f, 0.5499f},
						{83, 0.7137f, 0.9161f},
						{90, 0.8909f, 1.2580f},
						{96, 1.0875f, 1.6580f},
						{102, 1.3372f, 2.1842f}};
	rules.pitchRate = 49.27f * 0.0174533f;
	return rules;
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
