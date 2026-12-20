// Which game a disc is, and its profile.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "formats/names.h"
#include "game/profile.h"
#include "sim/simulation.h"

using namespace socom;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

}  // namespace

int main() {
	const auto ftb2 = game::profileFor("UCUS-98645");
	check(ftb2 && *ftb2 && (*ftb2)->title() == game::Title::Ftb2 && (*ftb2)->name() == "Fireteam Bravo 2", "Fireteam Bravo 2 by its ID");

	for (const std::string_view other : {"TEST-00001", "", "ucus-98645", "UCUS-98645 ", "UCUS-9864"}) {
		const auto refused = game::profileFor(other);
		check(!refused && refused.error().code == game::ErrorCode::Unsupported, "no profile for '" + std::string(other) + "'");
		check(!refused && refused.error().message.contains("UCUS-98645"), "the refusal says which discs play");
	}

	// Its rules are the numbers of sim/rules.h, its grades those of sim/tally.h; the first disc's grades are not known yet, and say so.
	const auto rules = (*ftb2)->rules();
	check(rules && *rules == sim::rules::all() && sim::rules::fits(*rules), "Fireteam Bravo 2's rules");
	const auto grading = (*ftb2)->grading();
	check(grading && *grading && (*grading)->grade({}, {}) == sim::gradesOf({}, {}), "Fireteam Bravo 2's grading");
	const auto older = game::profileFor(game::Title::Ftb1);
	const auto olderRules = older->rules();
	check(olderRules && rules && olderRules->opening == 0.1f && rules->opening == 0.7f, "each game's wait before a door's script");
	check(olderRules && rules && olderRules->mateWaits == 0 && rules->mateWaits == sim::rules::kMateDown, "a teammate at 0: killed in the first game, helped up in the second");
	check(olderRules && rules && olderRules->waking == sim::rules::Waking{false, false, true} && rules->waking == sim::rules::kWaking,
		  "who is awake: who is not dormant by team commands in the first game, by points in the second");
	check(olderRules && rules && olderRules->restrainedState == 0x17 && rules->restrainedState == sim::rules::kRestrainedState, "INSTATE's restrained state: 17 in the first game, 16 in the second");
	check(olderRules && rules && olderRules->loadout == 2 && rules->loadout == 1, "the player's magazines: twice the record's in the first game, the record's in the second");
	check(olderRules && rules && olderRules->wall == 6.2f && rules->wall == 6.3f, "the player stops 6.2 from a wall in the first game, 6.3 in the second");
	check(olderRules && rules && olderRules->asleepCrouch && rules->asleepCrouch, "who has not been awake crouches in both games");
	check(olderRules && rules && olderRules->skipsFrom == std::vector<float>{1000, 1600, 2000} && rules->skipsFrom.empty(), "the first game's AIs skip frames by distance");
	check(olderRules && rules && olderRules->frictionless == 0 && rules->frictionless == sim::rules::kFrictionless, "the player's slide has friction on every face in the first game, below 0.695 none in the second");
	check(olderRules && rules && olderRules->feetOnFace && !rules->feetOnFace, "who slides down a steep face keeps the feet on its plane in the first game");
	check(olderRules && rules && olderRules->stills == std::vector<sim::rules::StillOf>{{formats::nameHash("GUARD"), 0x43b9fe3c}} && rules->stills.empty(),
		  "a guard of the first game stands still by its own action; others, and all of the second, by the named clips'");
	check(olderRules && olderRules->theirArmour == sim::rules::Armour{1, 0.5f, 1, 0.25f} && olderRules->playerArmour == sim::rules::Armour{1, 1, 0.65f, 0.25f},
		  "Fireteam Bravo 1's armour: an enemy's stops half of itself, the player's all, and the player takes 0.65 of the rest");
	check(olderRules && sim::rules::fits(*olderRules) && olderRules->speeds == rules->speeds && olderRules->stanceChange == rules->stanceChange,
		  "Fireteam Bravo walks and changes stance as the second game does");
	const auto near = [](float a, float b) { return std::abs(a - b) < 0.002f; };
	check(olderRules && near(sim::turnRate(*olderRules, sim::Stance::Crouching, 102.0f / 103, 0), -2.3220f) &&
			  near(sim::turnRate(*olderRules, sim::Stance::Crouching, 71.0f / 103, 0), -0.6815f) &&
			  near(sim::turnRate(*olderRules, sim::Stance::Standing, 1, 0), -2.3220f * 4 / 3),
		  "but turns in place by its own curve, capped");
	check(olderRules && near(sim::turnRate(*olderRules, sim::Stance::Crouching, 102.0f / 103, 1), -1.3372f) &&
			  near(sim::turnRate(*olderRules, sim::Stance::Crouching, 71.0f / 103, 0.5f), -0.4125f) &&
			  near(sim::turnRate(*olderRules, sim::Stance::Prone, 102.0f / 103, 0.5f), -1.0921f),
		  "and moving by its own table");
	check(olderRules && near(olderRules->pitchRate, 49.27f * 0.0174533f) && olderRules->pitchLow == rules->pitchLow, "and pitches slower, as far");
	sim::Player looking{};
	looking.pitch = olderRules ? olderRules->pitchHigh : 0;
	const sim::Vector up = olderRules ? sim::viewOf(*olderRules, looking, 19.76f) : sim::Vector{};
	looking.pitch = olderRules ? olderRules->pitchLow : 0;
	const sim::Vector down = olderRules ? sim::viewOf(*olderRules, looking, 19.76f) : sim::Vector{};
	// Facing +z at yaw 0: behind is -z.
	check(olderRules && near(up[1], 6.85f) && near(up[2], 0.90f) && near(down[1], 32.67f) && near(down[2], -30.02f),
		  "its camera comes forward looking up and goes back looking down");
	check(olderRules && sim::viewOf(*rules, looking, 19.7f) == sim::eyeOf(looking, 19.7f) && sim::eyeOf(looking, 19.7f)[2] > 0,
		  "the second game's camera is where its sight starts");
	sim::Player still{};
	still.pitch = sim::rules::kPitchRest;
	check(olderRules && rules && rules->eyeNearer.empty() && olderRules->eyeNearer.size() == 3 &&
			  near(sim::viewOf(*olderRules, still, 8.91f)[2], -13.12f) && near(sim::viewOf(*olderRules, still, 13.25f)[2], -18.17f),
		  "the first's eye comes nearer crouched and prone, the second's never");
	check((*ftb2)->viewScale() == std::array{1.571f, 2.7724f} && older->viewScale() == std::array{1.4281f, 2.5202f},
		  "each game draws its missions with its own projection, the first's wider");
	check(olderRules && rules && olderRules->shotStarts != rules->shotStarts && olderRules->shotStarts[0] == sim::rules::ShotStart{16.00f, 3.02f},
		  "its shots start from its own points on the body");
	check(!older->grading() && older->grading().error().code == game::ErrorCode::Unsupported, "its grading is not known");

	check((*ftb2)->assets().readers.weapons && (*ftb2)->assets().readers.weapons->layout() == "weapons-190" && older->assets().readers.weapons &&
			  older->assets().readers.weapons->layout() == "weapons-004",
		  "each game's WEAP layout");
	check((*ftb2)->assets().readers.sounds && (*ftb2)->assets().readers.sounds->layout() == "sounds-table" && older->assets().readers.sounds &&
			  older->assets().readers.sounds->layout() == "sounds-inline",
		  "each game's list of sounds");
	check((*ftb2)->assets().voices && (*ftb2)->assets().reloads && !older->assets().voices && !older->assets().reloads,
		  "Fireteam Bravo 1's voices and sounds of reloading are not laid out (O48)");
	check(dynamic_cast<const sim::ConeScatter *>(&(*ftb2)->scatter()) != nullptr && dynamic_cast<const sim::AccuracyScatter *>(&older->scatter()) != nullptr,
		  "each game's scatter model");

	// Where Fireteam Bravo 2 keeps a mission's files, as the library read them before profiles.
	const auto &files = (*ftb2)->assets().files;
	check(files.missions == std::vector<std::string>{"SP.ZDB", "SP1.ZDB", "SP2.ZDB"} && files.dynamic == "DYNAMIC.ZDB" && files.common == "VCOMMON_" && files.global == "GLOBAL.ZDB", "Fireteam Bravo 2's files");

	check((*ftb2)->assets().readers.mesh && (*ftb2)->assets().readers.mesh->layout() == "mesh-140", "Fireteam Bravo 2's meshes are of the 0x140 layout");
	check((*ftb2)->assets().readers.level && (*ftb2)->assets().readers.level->layout() == "level-regions", "Fireteam Bravo 2's levels have regions");
	check((*ftb2)->assets().readers.mission && (*ftb2)->assets().readers.mission->layout() == "mission-msnd", "Fireteam Bravo 2's missions are MSNd entries");
	check((*ftb2)->assets().readers.characters && (*ftb2)->assets().readers.named && (*ftb2)->assets().readers.named->team().count == 4 &&
			  !files.globalCast && (*ftb2)->assets().cast == assets::Cast::First,
		  "Fireteam Bravo 2's characters are in each mission, the player's first, and its teams are four");
	const auto &commands = (*ftb2)->assets().readers.commands;
	check(commands && commands->shared(0x63) == 0x63 && commands->waitUntilWords() == 2, "Fireteam Bravo 2's scripts are numbered as the shared ones");

	// Fireteam Bravo 1: its disc plays too.
	const auto ftb1 = game::profileFor(game::Title::Ftb1);
	check(ftb1->title() == game::Title::Ftb1 && game::profileFor("UCUS-98615") && game::identify("UCUS-98615") == game::Title::Ftb1, "Fireteam Bravo 1 plays");
	check(game::known("UCUS-98615") == game::Title::Ftb1 && game::known("UCUS-98645") == game::Title::Ftb2 && !game::known("TEST-00001"), "but is known, to be looked at");
	check(game::playable() == "Fireteam Bravo 2 (UCUS-98645), Fireteam Bravo (UCUS-98615)", "what plays is told as playable");
	check((*ftb2)->assets().regions.routes == 0x84 && ftb1->assets().regions.routes == 0x74, "a map keeps its routes at 84 on the second disc, at 74 on the first");
	check((*ftb2)->assets().regions.regions == 0x50 && ftb1->assets().regions.regions == 0x40, "and its regions at 50 on the second, at 40 on the first");
	const formats::Readers &first = ftb1->assets().readers;
	check(first.mesh && first.mesh->layout() == "mesh-180" && first.level && first.level->layout() == "level-nodes", "its meshes and levels");
	check(first.mission && first.mission->layout() == "mission-objectives" && first.mission->entry().name == "objective_list.rdr", "its missions are its lists of objectives");
	check(first.characters && first.named && first.named->team().player == 0 && first.named->team().mate == 1 && ftb1->assets().files.globalCast &&
			  ftb1->assets().cast == assets::Cast::Named,
		  "its characters are all in the global file, the team's named by its records");
	const auto level = first.level->read({}, {}, {}, {});
	check(level && !*level, "its levels are of nodes alone: an entry with no world has none");
	check(first.commands && first.commands->shared(0x5B) == 0x63 && first.commands->shared(0x12) == 0x12 && first.commands->shared(0xA0) == 0xA9 &&
			  first.commands->shared(0x4E) != 0x4E && first.commands->shared(0x53) == 0x53 && first.commands->waitUntilWords() == 1,
		  "its commands: VALVE is 5B, 4E its own, WAIT_UNTIL of one word");
	const assets::Layout &its = ftb1->assets().files;
	check(its.missions == std::vector<std::string>{"P###.ZDB"} && its.common == "VCOMMON_" && its.global == "GLOBAL.ZDB" && its.dynamic.empty(),
		  "its missions are PNNN.ZDB, beside VCOMMON_PNNN.ZDB");
	check(assets::matches("P###.ZDB", "P323.ZDB") && !assets::matches("P###.ZDB", "P323_HE.ZDB") && !assets::matches("P###.ZDB", "PM33.ZDB") &&
			  !assets::matches("P###.ZDB", "P32.ZDB") && assets::matches("SP.ZDB", "SP.ZDB") && !assets::matches("SP.ZDB", "SP1.ZDB"),
		  "# is any digit, and nothing else differs");

	for (const game::Release &release : game::kReleases) {
		const auto title = game::known(release.id);
		const auto profile = title ? game::profileFor(*title) : nullptr;
		check(profile && profile->title() == release.title && profile->name() == release.name && game::identify(release.id).has_value() == release.plays,
			  "every release has its profile: " + std::string(release.id));
	}

	if (failures == 0) {
		std::puts("game: all passed");
	}
	return failures == 0 ? 0 : 1;
}
