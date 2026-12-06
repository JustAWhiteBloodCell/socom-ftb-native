#include <cmath>
#include <cstdio>
#include <string>

#include "apps/fuzz.h"

using namespace socom;
using namespace socom::apps;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

sim::Ground floor() { return sim::Ground(std::vector<formats::CollisionPolygon>{{{{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}}, 12}}); }

void testScript() {
	const fuzz::Script a = fuzz::generate(7, 2000), b = fuzz::generate(7, 2000), c = fuzz::generate(8, 2000);
	int steps = 0;
	for (const auto &[count, input] : a) {
		steps += count;
		check(count > 0 && input.twoSticks, "a run of the modern scheme");
	}
	check(steps >= 2000 && steps < 2000 + 240, "as many steps as asked, to the last run");
	check(fuzz::write(a) == fuzz::write(b), "the same seed gives the same input");
	check(fuzz::write(a) != fuzz::write(c), "another seed another input");
	const auto back = fuzz::read(fuzz::write(a));
	check(back && fuzz::write(*back) == fuzz::write(a), "what is written is read back");
	// What is read is checked: a file is no more to be trusted than a disc.
	for (const char *bad : {"1 2 3", "1 300 0 0 0 0", "-1 0 0 0 0 0", "1 0 0 99999 0 0", "1 0 0 0 0 4096", "x"}) {
		check(!fuzz::read(bad), std::string("refused: ") + bad);
	}
	check(fuzz::read("")->empty(), "nothing is an empty script");
}

void testWatch() {
	const sim::Ground ground = floor();
	const std::array<std::array<float, 3>, 2> box{{{-300, -50, -300}, {300, 50, 300}}};
	sim::State state = sim::start(ground, {0, 0, 0}, 0);
	fuzz::Watch watch(ground, box, 0);
	std::size_t said = 0;
	for (int i = 0; i < 200; ++i) {
		sim::step(ground, sim::rules::all(), state, {.stickY = 0});
		said += watch.look(state).size();
	}
	check(said == 0, "a walk on a floor is quiet: " + std::to_string(said));
	state.player.position[0] = 350;
	check(!watch.look(state).empty(), "outside the box");
	state.player.position = {0, 0, 0};
	state.player.position[1] = std::nanf("");
	check(!watch.look(state).empty(), "not a number");
	state.player.position = {0, 0, 0};
	(void)watch.look(state);
	state.player.position[1] = 40;
	state.player.grounded = true;
	check(!watch.look(state).empty(), "a jump in height");
	state.player.position = {0, 0, 0};
	(void)watch.look(state);
	state.player.position = {30, 0, 0};
	check(!watch.look(state).empty(), "a leap across");
}

}  // namespace

int main() {
	testScript();
	testWatch();
	return failures == 0 ? 0 : 1;
}
