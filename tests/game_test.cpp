// Which game a disc is, and its profile.
#include <cstdio>
#include <string>
#include <vector>

#include "game/profile.h"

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

	// Where Fireteam Bravo 2 keeps a mission's files, as the library read them before profiles.
	const auto &files = (*ftb2)->assets().files;
	check(files.missions == std::vector<std::string>{"SP.ZDB", "SP1.ZDB", "SP2.ZDB"} && files.dynamic == "DYNAMIC.ZDB" && files.common == "VCOMMON_" && files.global == "GLOBAL.ZDB", "Fireteam Bravo 2's files");

	check((*ftb2)->assets().readers.mesh && (*ftb2)->assets().readers.mesh->layout() == "mesh-140", "Fireteam Bravo 2's meshes are of the 0x140 layout");
	check((*ftb2)->assets().readers.level && (*ftb2)->assets().readers.level->layout() == "level-regions", "Fireteam Bravo 2's levels have regions");
	const auto &commands = (*ftb2)->assets().readers.commands;
	check(commands && commands->shared(0x63) == 0x63 && commands->waitUntilWords() == 2, "Fireteam Bravo 2's scripts are numbered as the shared ones");

	for (const game::Release &release : game::kReleases) {
		const auto profile = game::profileFor(release.id);
		check(profile && (*profile)->title() == release.title && (*profile)->name() == release.name, "every release has its profile: " + std::string(release.id));
	}

	if (failures == 0) {
		std::puts("game: all passed");
	}
	return failures == 0 ? 0 : 1;
}
