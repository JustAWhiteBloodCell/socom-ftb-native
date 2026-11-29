#include <cmath>
#include <cstdio>
#include <string>

#include "apps/character.h"
#include "apps/chase.h"
#include "sim/rules.h"

using namespace socom;
using apps::Character;
using apps::Chase;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

bool close(float a, float b, float by = 1e-2f) { return std::abs(a - b) < by; }

void testChoose() {
	sim::Player player;
	const auto number = [&](float right, float back) { return Character::choose(player, {right, back}).number; };
	check(number(0, 0) == 4 && number(0, -60) == 12 && number(0, 30) == 44 && number(60, 0) == 42 && number(-60, 0) == 40, "standing");
	check(number(50, -20) == 42 && number(20, -50) == 12 && number(36, 36) == 42, "both ways");
	check(!Character::choose(player, {0, 30}).backwards, "backing is not a clip backwards");
	player.backing = true;
	check(number(36, 36) == 44 && number(50, 20) == 44 && number(50, -20) == 42, "backing, as the simulation says");
	player.stance = sim::Stance::Crouching;
	check(number(0, 0) == 9 && number(0, -60) == 34 && number(0, 30) == 38 && number(60, 0) == 37 && number(-60, 0) == 36, "crouching");
	player.stance = sim::Stance::Prone;
	check(number(0, 0) == 81 && number(0, -60) == 83 && number(0, 30) == 83 && number(5, 0) == 84 && number(-5, 0) == 85, "prone");
	check(Character::choose(player, {0, 9}).backwards && !Character::choose(player, {0, -9}).backwards && !Character::choose(player, {5, 0}).backwards, "crawling back is backwards");
	for (const auto &[stance, change, backwards] : {std::tuple{sim::Stance::Standing, 73u, false}, std::tuple{sim::Stance::Crouching, 74u, false}, std::tuple{sim::Stance::Prone, 79u, true}}) {
		player.stance = stance;
		player.change = 0.1f;
		check(Character::choose(player, {}) == Character::Choice{change, backwards, 0}, "a change of stance");
	}
	player = {};
	const float ahead = Character::choose(player, {0, -60}).fade;
	player.velocity = {0, 20};
	check(Character::choose(player, {0, -60}).fade == convert::kFadeBack && ahead == convert::kFade && Character::choose(player, {0, 30}).fade == convert::kFadeBack, "fades");
}

formats::CollisionPolygon across(float z) { return {{{-500, -500, z}, {500, -500, z}, {500, 500, z}, {-500, 500, z}}, 12}; }

void testChase() {
	const sim::Ground open(std::vector<formats::CollisionPolygon>{});
	sim::Player player;
	player.position = {100, 10, 200};
	player.pitch = sim::rules::kPitchRest;
	// Looking along +z, right is -x.
	const Chase behind = Chase::behind(open, player, Chase::height(player.stance));
	check(close(behind.eye[0], 100 - 3.99f) && close(behind.eye[1], 29.7f) && close(behind.eye[2], 200 - 17.75f), "behind");
	player.yaw = 1.5707963f;
	const Chase turned = Chase::behind(open, player, 13.25f);
	check(close(turned.eye[0], 100 - 17.75f) && close(turned.eye[1], 23.25f) && close(turned.eye[2], 200 + 3.99f), "turned, and crouching");
	player.yaw = 0;
	player.pitch = sim::rules::kPitchHigh;
	const Chase up = Chase::behind(open, player, 19.7f);
	check(close(up.eye[1], 16.9f) && close(up.eye[2], 200 - 9.8f), "looking up");
	player.pitch = 2;
	check(close(Chase::behind(open, player, 19.7f).eye[1], 16.9f), "no farther than that");
	player.pitch = -2;
	check(close(Chase::behind(open, player, 19.7f).eye[1], 42.7f), "nor down");

	player.pitch = sim::rules::kPitchRest;
	const sim::Ground wall(std::vector{across(190)});
	const Chase pulled = Chase::behind(wall, player, 19.7f);
	check(pulled.eye[2] > 190.5f && pulled.eye[2] < 195, "in front of a wall behind");
	const sim::Ground against(std::vector{across(199.9f)});
	check(Chase::behind(against, player, 19.7f).eye[2] < 200, "right at a wall it is no farther ahead than the head");

	// What is straight ahead is in the middle of the picture, what is to the right is right of it, and what is above, above.
	const render::Matrix m = behind.matrix();
	const auto seen = [&](float right, float above) {
		const float s = std::sin(behind.pitch), c = std::cos(behind.pitch);
		const std::array<float, 3> at{behind.eye[0] - right, behind.eye[1] + 100 * s + above, behind.eye[2] + 100 * c};
		std::array<float, 4> out{};
		for (std::size_t i = 0; i < 4; ++i) {
			out[i] = m[i] * at[0] + m[4 + i] * at[1] + m[8 + i] * at[2] + m[12 + i];
		}
		return std::array{out[0] / out[3], out[1] / out[3], out[2] / out[3], out[3]};
	};
	check(close(seen(0, 0)[0], 0) && close(seen(0, 0)[1], 0) && close(seen(0, 0)[3], 100, 0.1f) && seen(0, 0)[2] > 0 && seen(0, 0)[2] < 1, "straight ahead");
	check(close(seen(20, 0)[0], 1.571f * 0.2f) && seen(0, 20)[1] < -0.4f, "to the right, and up");
}

}  // namespace

int main() {
	testChoose();
	testChase();
	return failures == 0 ? 0 : 1;
}
