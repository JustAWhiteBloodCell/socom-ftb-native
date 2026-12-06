// Which front end socom_menu plays for a disc's game.
#include <cstdio>
#include <string>

#include "apps/frontend.h"
#include "apps/ftb2_frontend.h"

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
	const auto ftb2 = apps::frontendFor(*game::profileFor(game::Title::Ftb2));
	check(ftb2 && *ftb2 && dynamic_cast<const apps::Ftb2Frontend *>(ftb2->get()) != nullptr, "Fireteam Bravo 2 has its menus");

	const auto ftb1 = apps::frontendFor(*game::profileFor(game::Title::Ftb1));
	check(!ftb1, "Fireteam Bravo has no front end yet");
	check(!ftb1 && ftb1.error().contains("Fireteam Bravo") && !ftb1.error().contains("Bravo 2"), "the refusal names the game: " + (ftb1 ? std::string() : ftb1.error()));

	// Options leave the first movie to the front end.
	check(apps::MenuOptions{}.movie.empty(), "no movie unless one is asked for");

	if (failures == 0) {
		std::printf("frontend: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
