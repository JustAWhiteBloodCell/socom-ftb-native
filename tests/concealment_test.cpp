#include <cmath>
#include <cstdio>
#include <string>

#include "formats/ai_grid.h"
#include "formats/names.h"
#include "sim/concealment.h"

using namespace socom;
using namespace socom::sim;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

bool near(float a, float b, float within = 0.0005f) { return std::abs(a - b) <= within; }

// A map of 3 by 2 cells of 10 from (0, 0, 0), all there but (0, 1): how dark and of which kind each is.
formats::AiGrid grid() {
	formats::AiGrid out;
	formats::AiGrid::Map map;
	map.low = {0, 0, 0};
	map.high = {30, 10, 20};
	map.width = 3;
	map.depth = 2;
	map.rows = {{0, 3, 0}, {1, 3, 3}};
	map.shades = {2, 2, 2, 0, 3};
	map.kinds = {1, 4, 5, 8, 1};
	map.cells = {1, 1, 1, 1, 1};
	map.roofed = {false, false, false, false, false};
	out.maps.push_back(map);
	return out;
}

// What the first mission gave, standing still at its start: 0.8006 in the game.
void testParts() {
	const Parts start{1, 1 - 42.0f / 127, 0, 0, Stance::Standing, 0.55f, 3};
	check(near(concealmentOf(start), 0.8006f, 0.0006f), "the first mission's start: " + std::to_string(concealmentOf(start)));
	Parts running = start;
	running.speed = 36.6f;
	check(near(concealmentOf(start) - concealmentOf(running), 0.4f * (1 - 0.2672f), 0.001f), "running");
	Parts crouching = start;
	crouching.stance = Stance::Crouching;
	check(concealmentOf(crouching) == 1, "crouching, at most 1");
	Parts lying = start;
	lying.stance = Stance::Prone;
	lying.speed = 10.9f;
	lying.level = 0.4f;
	check(near(concealmentOf(lying), 0.8006f + 0.3f - 0.4f * (1 - 0.7821f) - 0.3f, 0.002f), "crawling where the level hides less");
	Parts nothing{0, -1, 0, 100, Stance::Standing, -5, 9};
	check(concealmentOf(nothing) == 0, "at least 0");
	Parts hardest = start, harder = start;
	hardest.difficulty = 7;
	harder.difficulty = 6;
	check(near(concealmentOf(start) - concealmentOf(hardest), 0.2f * 0.58f, 0.0005f) && near(concealmentOf(harder) - concealmentOf(hardest), 0.2f * 0.16f, 0.0005f) &&
			  concealmentOf(hardest) == concealmentOf(Parts{1, 1 - 42.0f / 127, 0, 0, Stance::Standing, 0.55f, 100}),
		  "difficulty");
}

void testMap() {
	const formats::AiGrid map = grid();
	// In the middle of a cell only it counts; its darkness 2 of 3 is lit as by a byte of 42.
	check(near(*lightAt(map, {5, 0, 5}), 1 - 42.0f / 127), "the middle of a cell");
	// Near the next cell along x, (2, 0), which is as dark.
	check(near(*lightAt(map, {17.5f, 0, 5}), 1 - 42.0f / 127), "between two alike");
	// At (7.5, 7.5): cells (0, 0) and (1, 0) are 2, (1, 1) is 0, and (0, 1) is not there, so the rest is weighed alone.
	const float weighed = (0.75f * 0.75f * 2 + 0.25f * 0.75f * 2 + 0.25f * 0.25f * 0) / (0.75f * 0.75f + 0.25f * 0.75f + 0.25f * 0.25f) / 3;
	check(near(*lightAt(map, {7.5f, 0, 7.5f}), 1 - std::trunc(127 * (1 - weighed)) / 127), "a cell beside that is not there");
	check(!lightAt(map, {5, 0, 15}) && !lightAt(map, {-5, 0, 5}) && !lightAt(map, {5, 0, 50}) && !lightAt(map, {5, 500, 5}), "none where there is no cell");
	// Levels that the game lights otherwise: roofed cells darkest, or all of it.
	formats::AiGrid roofed = map;
	roofed.maps.front().roofed.front() = true;
	check(near(*lightAt(roofed, {5, 0, 5}, Hiding::Light::Roofed), 1) && near(*lightAt(roofed, {5, 0, 5}), 1 - 42.0f / 127), "a roofed cell, where the level says so");
	check(lightAt(map, {5, 0, 50}, Hiding::Light::Whole) == 1.0f && lightAt(map, {5, 0, 5}, Hiding::Light::Whole) == 1.0f, "a level dark as a whole, also where there is no cell");
	check(lightOfLevel("PSP_GAME/USRDIR/RUN/HEROIN_COMPLEX_SP/ISLAND_H.ZDB") == Hiding::Light::Roofed && lightOfLevel("PSP_GAME/USRDIR/RUN/POPPY_FIELD_SP/ISLAND_P.ZDB") == Hiding::Light::Whole &&
			  lightOfLevel("PSP_GAME/USRDIR/RUN/VILLA_SP/ISLAND_V.ZDB") == Hiding::Light::Map, "by level, as measured");
	check(groundAt(map, {15, 0, 5}) == 0.5f && groundAt(map, {25, 0, 5}) == 1 && groundAt(map, {15, 0, 15}) == 0.25f && groundAt(map, {5, 0, 5}) == 0 && groundAt(map, {5, 0, 15}) == 0,
		  "what is underfoot");
}

void testHiding() {
	const formats::AiGrid map = grid();
	const Hiding hiding{Hiding::Light::Map, 0.55f, 1, {{formats::nameHash("Mate"), 1.0f}}};
	State state;
	state.player.position = {5, 0, 5};
	state.scripts.set(formats::nameHash("ai_difficulty"), 3);
	Person mate;
	mate.type = formats::nameHash("Mate");
	mate.position = {25, 0, 5};
	state.people.push_back(mate);
	hide(hiding, map, state, 1.0f / 60);
	const float still = concealmentOf({1, *lightAt(map, {5, 0, 5}), 0, 0, Stance::Standing, 0.55f, 3});
	check(near(state.player.concealment.shown, still), "down to it at once");
	check(near(state.people[0].concealment.shown, concealmentOf({1, *lightAt(map, {25, 0, 5}), 1, 0, Stance::Standing, 0.55f, 3})), "and the teammate");
	state.player.velocity = {0, 36.6f};
	hide(hiding, map, state, 1.0f / 60);
	const float running = state.player.concealment.shown;
	check(running < still - 0.2f, "running");
	state.player.velocity = {};
	for (int i = 0; i < 30; ++i) {
		hide(hiding, map, state, 1.0f / 60);
	}
	check(near(state.player.concealment.shown, running + 0.125f, 0.001f), "back up by a quarter a second");
	for (int i = 0; i < 120; ++i) {
		hide(hiding, map, state, 1.0f / 60);
	}
	check(near(state.player.concealment.shown, still), "and no further");
	// Where the map has no cell, the last place that had one counts.
	state.player.position = {5, 0, 15};
	hide(hiding, map, state, 1.0f / 60);
	check(near(state.player.concealment.shown, still) && state.player.concealment.mapped == std::array<float, 2>{5, 5}, "off the map");
	state.people[0].health = 0;
	state.people[0].concealment.shown = 0.5f;
	hide(hiding, map, state, 1.0f / 60);
	check(state.people[0].concealment.shown == 0.5f, "not of the dead");
}

}  // namespace

int main() {
	testParts();
	testMap();
	testHiding();
	if (failures == 0) {
		std::printf("concealment: ok\n");
	}
	return failures == 0 ? 0 : 1;
}
