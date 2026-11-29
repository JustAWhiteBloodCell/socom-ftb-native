#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <string>

#include "apps/character.h"
#include "apps/chase.h"
#include "apps/overlay.h"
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

// Three vertices of two bones, whose weights add up to 128, 127 and 120.
assets::Asset makeWeighted() {
	assets::Piece piece;
	const auto put = [&](std::uint32_t value) {
		for (unsigned i = 0; i < 4; ++i) {
			piece.object.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	};
	const std::array<std::array<std::uint32_t, 2>, 3> weights{{{64, 64}, {64, 63}, {100, 20}}};
	const std::array<std::array<float, 3>, 3> positions{{{0, 10, 0}, {1, 12, -2}, {-3, 8, 1}}};
	for (std::size_t i = 0; i < 3; ++i) {
		put(weights[i][0] | weights[i][1] << 8);
		for (const float value : positions[i]) {
			put(std::bit_cast<std::uint32_t>(value));
		}
	}
	formats::DrawList list;
	list.format = {.bits = 1u << 9, .stride = 16, .position = 4, .weights = 2};
	list.count = 3;
	list.draws = {{3, 3}};
	list.bones = {0, 1};
	piece.mesh.lists = {list};
	piece.mesh.materials.resize(1);
	piece.skeleton.emplace();  // without one, bones are not used
	assets::Asset asset;
	asset.pieces.push_back(std::move(piece));
	return asset;
}

void testStanding() {
	const assets::Asset asset = makeWeighted();
	const std::vector<std::vector<convert::Matrix>> bones{{formats::node::kIdentity, formats::node::kIdentity}};
	const std::array<float, 3> far{-279.2f, -23.9f, 300};
	for (const float yaw : {0.0f, 0.8f, 1.5707963f, 3.0f, 4.7f}) {
		sim::Player player;
		player.yaw = yaw;
		const convert::Model here = Character::standing(asset, bones, player);
		player.position = far;
		const convert::Model there = Character::standing(asset, bones, player);
		check(here.vertices.size() == 3 && there.vertices.size() == 3, "all vertices");
		for (std::size_t v = 0; v < 3 && v < there.vertices.size(); ++v) {
			for (std::size_t axis = 0; axis < 3; ++axis) {
				check(close(there.vertices[v].position[axis], here.vertices[v].position[axis] + far[axis]), "keeps its shape wherever it is");
			}
		}
	}
	// It looks along -z in its own space, so a player who looks along +z has it turned about, and one along +x a quarter.
	sim::Player player;
	const convert::Model turned = Character::standing(asset, bones, player);
	const float share = 127.0f / 128;
	const auto &at = turned.vertices[1].position;
	check(close(at[0], -share) && close(at[1], 12 * share) && close(at[2], 2 * share), "along +z");
	player.yaw = 1.5707963f;
	const auto aside = Character::standing(asset, bones, player).vertices[1].position;
	check(close(aside[0], 2 * share) && close(aside[1], 12 * share) && close(aside[2], share), "along +x");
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

bool tells(const std::vector<std::string> &lines, const std::string &what) {
	return std::ranges::any_of(lines, [&](const std::string &line) { return line.contains(what); });
}

void testOverlay() {
	apps::Facts facts;
	facts.level = "DISC LEVEL";
	facts.device = "driver";
	facts.tick = 90;
	facts.player.position = {-279.2f, -0.001f, 0.5f};
	facts.player.yaw = -1.5707963f;
	facts.player.velocity = {3, -4};
	facts.eye = {1, 2, 3};
	facts.settings = render::Settings::enhanced();
	facts.extent = {1440, 816};
	facts.samples = 4;
	const auto lines = apps::describe(facts);
	check(tells(lines, "DISC LEVEL") && tells(lines, "driver") && tells(lines, "at -279.20 0.00 0.50  facing 270.0"), "where");
	check(tells(lines, "camera 1.00 2.00 3.00") && tells(lines, "speed 5.0  ahead 4.0  right 3.0"), "how fast");
	check(tells(lines, "standing, in the air") && tells(lines, "step aside off  target lock off  look around off") && tells(lines, "stick 0.00 0.00"), "nothing done");
	check(tells(lines, "look enhanced  1440x816  antialiasing 4x  smooth on  depth fine") && tells(lines, "fog off"), "enhanced");
	check(tells(lines, "game speed 1x  tick 90  time 1.5 s") && !tells(lines, "pictures/s"), "clock");
	facts.player.stance = sim::Stance::Crouching;
	facts.player.next = sim::Stance::Prone;
	facts.player.change = 0.1f;
	facts.player.grounded = facts.player.freeLook = true;
	facts.input = {255, 0, true, true, false, false};
	facts.settings = render::Settings::accurate();
	facts.extent = {480, 272};
	facts.samples = 1;
	facts.fog = render::Fog{{}, 100, 900};
	facts.speed = 0.5f;
	facts.framesPerSecond = 59.6f;
	const auto other = apps::describe(facts);
	check(tells(other, "crouching to prone, on the ground") && tells(other, "step aside on  target lock on  look around on") && tells(other, "stick 0.99 0.99"), "all done");
	check(tells(other, "look accurate  480x272  antialiasing off  smooth off  depth 16 bit") && tells(other, "fog 100 to 900") && tells(other, "game speed 0.5x") &&
			  tells(other, "60 pictures/s"), "accurate");

	// Every sign that is used has a picture of its own.
	for (const auto &all : {lines, other}) {
		for (const std::string &line : all) {
			check(std::ranges::none_of(line, [](char c) { return apps::signOf(c) == apps::signOf('~'); }), "signs for: " + line);
		}
	}
	const std::string signs = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:-+/()_%";
	for (std::size_t i = 0; i < signs.size(); ++i) {
		check(apps::signOf(signs[i]) != apps::signOf('~') && apps::signOf(signs[i]) != apps::signOf(' '), "a sign");
		for (std::size_t k = 0; k < i; ++k) {
			check(apps::signOf(signs[i]) != apps::signOf(signs[k]), std::string("not the same: ") + signs[i] + signs[k]);
		}
	}
	check(apps::signOf('q') == apps::signOf('Q'), "small letters");

	check(apps::layOut({}).indices.empty(), "no lines");
	const apps::Flat flat = apps::layOut({"-"});
	// The panel and the one bar of the sign: 5 pixels wide from 8, in the fourth row of a line that starts at 9.
	check(flat.vertices.size() == 8 && flat.indices.size() == 12, "a panel and a bar");
	if (flat.vertices.size() == 8) {
		const auto &a = flat.vertices[4].position, &b = flat.vertices[6].position;
		check(close(a[0], 8.0f / 240 - 1, 1e-4f) && close(b[0], 13.0f / 240 - 1, 1e-4f) && close(a[1], 12.0f / 136 - 1, 1e-4f) && close(b[1], 13.0f / 136 - 1, 1e-4f), "where the bar is");
	}
	for (const std::vector<std::string> &text : {other, std::vector<std::string>{std::string(500, 'x')}}) {
		const apps::Flat whole = apps::layOut(text);
		check(std::ranges::all_of(whole.vertices, [](const render::Vertex &v) { return std::abs(v.position[0]) <= 1 && std::abs(v.position[1]) <= 1 && v.position[2] == 0; }) &&
				  std::ranges::all_of(whole.indices, [&](std::uint32_t i) { return i < whole.vertices.size(); }), "fits on the screen");
	}
}

}  // namespace

int main() {
	testChoose();
	testStanding();
	testChase();
	testOverlay();
	return failures == 0 ? 0 : 1;
}
