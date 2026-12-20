#include "game/profile.h"

#include "formats/names.h"

#include <utility>

namespace socom::game {

// Its commands are Fireteam Bravo 2's but for their numbers from 54 on, and 4E, which is its own; its WAIT_UNTIL has one
// word before its conditions (docs/re/missions-ftb1.md, confirmed from the game's table in memory). A campaign mission
// is PNNN.ZDB in its level's directory, beside VCOMMON_PNNN.ZDB, as Fireteam Bravo 2's SP.ZDB is; the five others
// beside it (PNNN_HE and so on) are other kinds of game. It has no dynamic missions. Its characters are all in one
// CHAR of GLOBAL.ZDB; a mission's MSNv names the types of its player and teammate (docs/re/missions-ftb1.md).
// Its AIMm maps have no routes (docs/re/gameplay-ai.md).
Ftb1::Ftb1()
	: assets_{.files = {.missions = {"P###.ZDB"}, .dynamic = "", .common = "VCOMMON_", .global = "GLOBAL.ZDB", .globalCast = true},
			  .readers = {.mesh = std::make_shared<const formats::Mesh180>(),
						  .level = std::make_shared<const formats::LevelNodes>(),
						  .commands = std::make_shared<const formats::CommandWords>(
							  std::vector<formats::CommandWords::Range>{{0x00, 0x4D, 0x00}, {0x4F, 0x53, 0x4F}, {0x54, 0x69, 0x5C}, {0x6A, 0xA0, 0x73}}, 1),
						  .mission = std::make_shared<const formats::MissionObjectives>(),
						  .characters = std::make_shared<const formats::Characters3c0>(),
						  .named = std::make_shared<const formats::NamedMsnv1a0>(),
						  .weapons = std::make_shared<const formats::Weapons004>(),
						  .sounds = std::make_shared<const formats::SoundListInline>()},
			  .cast = assets::Cast::Named,
			  .regions = {.routes = 0x74, .regions = 0x40},
			  .voices = false,
			  .reloads = false} {}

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
	// docs/re/actions.md: a door's script starts about 0.1 s after the button is let go.
	rules.opening = 0.1f;
	// docs/re/weapons.md, "Fireteam Bravo 1: what a hit does": an enemy's armour stops half of itself and loses a quarter
	// of that; the player's stops all of itself, the player takes 0.65 of the rest, and it loses a quarter of what they did
	// not take. The teammate's is taken to be an enemy's (ours).
	rules.theirArmour = {1, 0.5f, 1, 0.25f};
	rules.playerArmour = {1, 1, 0.65f, 0.25f};
	// docs/re/animations.md: there is no helping up; a teammate at health 0 is killed and the mission is lost.
	rules.mateWaits = 0;
	// Who acts is who is not dormant by the team commands; what a shot sets of who hears it, nothing reads (gameplay-ai.md, "Who is
	// awake"; animsets.md, Kinds of character).
	rules.waking = {false, false, true};
	rules.restrainedState = 0x17;  // INSTATE asks 17 of one restrained (missions-ftb1.md, Scripts)
	rules.usingState = 11;
	rules.loadout = 2;             // the SEALs begin with twice their weapons' magazines (missions-ftb1.md, Magazines)
	rules.wall = 6.2f;             // the player stops 6.2 from a wall (gameplay-collision.md, Along a wall)
	rules.load = sim::rules::Load{50, 150, 0.2f, 50, 20};  // gameplay-player.md, Top speed
	rules.frictionless = 0;  // the player's slide has friction on every face (gameplay-collision.md, Rules)
	rules.feetOnFace = true;  // who slides down a steep face keeps the feet on its plane (gameplay-collision.md, Rules)
	// Everyone starts crouched and stands at their second update, unless their team was made dormant before it (animsets.md,
	// Kinds of character).
	rules.asleepCrouch = true;
	rules.skipsFrom = {1000, 1600, 2000};
	// Its guards standing still play 66, of action 43b9fe3c; its civilians 306 as Fireteam Bravo 2's (open-items O52).
	rules.stills = {{formats::nameHash("GUARD"), 0x43b9fe3c}};
	// docs/re/gameplay-camera.md, "Fireteam Bravo 1": the eye still is 13.12 behind prone, 18.17 crouched, 18.35 standing, at
	// its heights over the feet there.
	rules.eyeNearer = {{8.91f, 18.35f - 13.12f}, {13.25f, 18.35f - 18.17f}, {19.76f, 0}};
	// docs/re/gameplay-camera.md, "Fireteam Bravo 1": its camera comes forward looking up and goes back looking down.
	constexpr float kDegree = 0.0174533f;
	rules.eyePoints = {{rules.pitchLow, 32.67f, 30.02f}, {-58.98f * kDegree, 31.78f, 27.68f}, {-44.18f * kDegree, 29.88f, 24.79f},
					   {-29.38f * kDegree, 27.13f, 22.22f}, {-14.67f * kDegree, 23.54f, 20.05f}, {sim::rules::kPitchRest, 19.76f, 18.35f},
					   {13.09f * kDegree, 15.37f, 13.34f}, {27.88f * kDegree, 11.74f, 8.26f}, {42.62f * kDegree, 8.98f, 3.59f},
					   {57.40f * kDegree, 7.05f, -0.41f}, {rules.pitchHigh, 6.85f, -0.90f}};
	rules.shotStarts = {{{16.00f, 3.02f}, {9.30f, 3.22f}, {4.19f, 4.89f}}};  // gameplay-camera.md, "Sight and shots, both games"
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
