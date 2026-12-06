// Which front end socom_menu plays for a disc's game.
#include <cmath>
#include <cstdio>
#include <string>

#include "apps/frontend.h"
#include "apps/ftb1_frontend.h"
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
	check(dynamic_cast<const apps::Ftb2Frontend *>(ftb2.get()) != nullptr, "Fireteam Bravo 2 has its menus");
	const auto ftb1 = apps::frontendFor(*game::profileFor(game::Title::Ftb1));
	check(dynamic_cast<const apps::Ftb1Frontend *>(ftb1.get()) != nullptr, "Fireteam Bravo has its scenes");

	// The camera of its scenes: the origin 21 ahead, in the middle; the near plane at depth 0, far ones towards 1.
	const render::Matrix camera = apps::ftb1MenuCamera();
	const auto project = [&](float x, float y, float z) {
		std::array<float, 4> out{};
		for (std::size_t row = 0; row < 4; ++row) {
			out[row] = camera[row] * x + camera[4 + row] * y + camera[8 + row] * z + camera[12 + row];
		}
		return out;
	};
	const auto middle = project(0, 0, 0), up = project(0, 1, 0), near = project(0, 0, 17), far = project(0, 0, -1000);
	check(middle[0] == 0 && middle[1] == 0 && middle[3] == 21 && middle[2] > 0 && middle[2] < middle[3], "the origin ahead, in the middle");
	check(up[1] < 0, "up is up on the screen");
	check(std::abs(near[2] / near[3]) < 1e-5f && far[2] / far[3] > 0.5f && far[2] / far[3] < 1, "depth from the near plane");

	// Options leave the first movie to the front end.
	check(apps::MenuOptions{}.movie.empty(), "no movie unless one is asked for");

	if (failures == 0) {
		std::printf("frontend: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
