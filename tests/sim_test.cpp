#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include <string>

#include <zlib.h>

#include "sim/rules.h"
#include "sim/save.h"

using namespace socom;
using namespace socom::sim;
using formats::CollisionPolygon;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

bool close(float a, float b, float by = 1e-3f) { return std::abs(a - b) < by; }

constexpr float kBig = 1000;
constexpr std::uint32_t kPlain = 12;

// y = height + slope * x, over a square of x and z. Wound either way.
CollisionPolygon plane(float height, float slope = 0, float size = kBig, std::uint32_t material = kPlain, bool other = false) {
	const auto at = [&](float x, float z) { return Vector{x, height + slope * x, z}; };
	CollisionPolygon out{{at(-size, -size), at(size, -size), at(size, size), at(-size, size)}, material};
	if (other) {
		std::ranges::reverse(out.corners);
	}
	return out;
}

// Upright, across z, from a height to another.
CollisionPolygon wall(float x, float low, float high) { return {{{x, low, -kBig}, {x, high, -kBig}, {x, high, kBig}, {x, low, kBig}}, kPlain}; }

// A step up to a height for x over a place.
std::vector<CollisionPolygon> ledge(float x, float height) {
	return {plane(0), wall(x, 0, height), {{{x, height, -kBig}, {kBig, height, -kBig}, {kBig, height, kBig}, {x, height, kBig}}, kPlain}};
}

constexpr float kAlongX = 1.5707963f;  // yaw that looks along +x
constexpr Input kForward{.stickY = 0};

void steps(const Ground &ground, State &state, const Input &input, int count) {
	for (int i = 0; i < count; ++i) {
		step(ground, state, input);
	}
}

void testSupport() {
	for (const bool other : {false, true}) {
		const Ground flat(std::vector{plane(5, 0, kBig, kPlain, other)});
		const auto on = flat.support(1, 2, 100);
		check(on && close(on->feet, 5) && on->face && close(on->normal[1], 1), "on a plane");
	}
	for (const float slope : {0.2f, 0.7f, 1.5f}) {
		const float ny = 1 / std::sqrt(1 + slope * slope);
		const Ground ground(std::vector{plane(0, slope)});
		const auto on = ground.support(50, 3, 1000);
		check(on && close(on->feet, slope * 50 + 6 * (1 / ny - 1), 0.02f) && close(on->normal[1], ny) && on->normal[0] < 0, "on a slope");
	}
	const Ground two(std::vector{plane(0), plane(50)}), turned(std::vector{plane(50), plane(0)});
	check(close(turned.support(0, 0, 60)->feet, 50), "the highest, whatever the order");
	const Ground top(std::vector{wall(0, 0, 20), plane(0)});
	check(close(top.support(0, 0, 60)->feet, 20) && !top.support(0, 0, 60)->face, "an edge over a face");
	check(close(two.support(0, 0, 60)->feet, 50) && close(two.support(0, 0, 49)->feet, 0) && !two.support(0, 0, -1), "the highest that is low enough");
	check(!two.support(kBig + 7, 0, 60) && two.support(kBig + 5, 0, 60), "past an edge");
	// Over an edge: a circle around it.
	const auto edge = two.support(kBig + 3, 0, 60);
	check(edge && close(edge->feet, 50 + std::sqrt(27.0f) - 6, 0.02f) && !edge->face && close(edge->normal[0], 0.5f), "on an edge");
	const auto corner = two.support(kBig + 3, kBig + 4, 60);
	check(corner && close(corner->feet, 50 + std::sqrt(11.0f) - 6, 0.02f) && !corner->face, "on a corner");
	// The top of an upright edge, with no face near.
	const Ground pole(std::vector<CollisionPolygon>{{{{0, 0, 0}, {0, 10, 0}, {100, 0, 0}}, kPlain}});
	check(pole.support(-2, 0, 60) && close(pole.support(-2, 0, 60)->feet, 10 + std::sqrt(32.0f) - 6, 0.02f), "on a point");
	// An edge that goes up under the sphere: against many points of it.
	const Ground ridge(std::vector<CollisionPolygon>{{{{-20, 0, 0}, {20, 30, 0}, {0, -100, 0.001f}}, kPlain}});
	float most = -100;
	for (int i = 0; i <= 4000; ++i) {
		const float t = static_cast<float>(i) / 4000, x = -20 + 40 * t, y = 30 * t, d = (3 - x) * (3 - x) + 4;
		most = d < 36 ? std::max(most, y + std::sqrt(36 - d) - 6) : most;
	}
	check(ridge.support(3, 2, 100) && close(ridge.support(3, 2, 100)->feet, most, 0.02f), "on an edge that goes up");
	const Ground upright(std::vector{wall(0, 0, 10)});
	check(close(upright.support(0, 0, 20)->feet, 10) && !upright.support(0, 0, 20)->face, "on a wall's top edge");

	const Ground under(std::vector{plane(0), plane(0, 1.5f)});
	check(close(under.support(20, 0, 100, Ground::Over::NothingSteep)->feet, 0) && under.support(20, 0, 100)->feet > 20, "what is too steep left out");
	check(close(top.support(0, 0, 60, Ground::Over::NothingSteep)->feet, 20), "but not walls");
	const Ground water(std::vector{plane(0), plane(3, 0, kBig, rules::kWater)});
	check(close(water.support(0, 0, 60)->feet, 0), "through water");
	const Ground only(std::vector{plane(3, 0, kBig, rules::kWater)});
	check(close(only.support(0, 0, 60)->feet, 3), "on water with nothing below");
	check(close(water.water(1, 2, 0).value_or(0), 3) && !water.water(1, 2, 3.5f) && !water.water(kBig + 1, 2, 0) && !Ground(std::vector{plane(3)}).water(1, 2, 0), "water over a point");
	for (const auto &[first, second] : {std::pair{8.0f, 3.0f}, std::pair{3.0f, 8.0f}}) {
		const Ground ponds(std::vector{plane(first, 0.1f, kBig, rules::kWater), plane(second, 0.1f, kBig, rules::kWater)});
		check(close(ponds.water(20, 0, 0).value_or(0), 5) && close(ponds.water(20, 0, 6).value_or(0), 10), "the lowest of two waters");
	}
	const Ground soft(std::vector{plane(0, 0, kBig, rules::kSoft)});
	check(close(soft.support(0, 0, 60)->feet, -0.8f), "into what is soft");

	check(Ground(std::vector<CollisionPolygon>{{{{0, 0, 0}, {1, 0, 0}, {2, 0, 0}}, kPlain}}).triangles() == 0, "without area");
	check(Ground(std::vector{plane(0)}).triangles() == 2, "four corners");
	const Ground huge(std::vector{plane(1, 0, 1e6f)});
	check(huge.support(-70000, 123456, 10) && close(huge.support(-70000, 123456, 10)->feet, 1, 0.1f), "over very many cells");
	check(!huge.support(std::numeric_limits<float>::infinity(), 0, 10) && !huge.support(std::numeric_limits<float>::quiet_NaN(), 0, 10), "nowhere");
}

void testClear() {
	const Ground ground(std::vector{wall(0, 0, 100)});
	const auto move = ground.clear({-4, 50, 3}, 6);
	check(close(move[0], -2) && close(move[1], 0), "out of a wall");
	check(close(ground.clear({4, 50, 3}, 6)[0], 2), "out of its other side");
	check(ground.clear({-6, 50, 3}, 6) == std::array<float, 2>{}, "clear already");
	check(close(std::abs(ground.clear({0, 50, 3}, 6)[0]), 6), "right in it");
	// Its top edge is 3 below the middle: the move is along x only.
	check(close(ground.clear({-1, 103, 3}, 5)[0], -3), "by its top edge");
	check(ground.clear({-1, 106, 3}, 5) == std::array<float, 2>{}, "over it");
	check(Ground(std::vector{plane(0)}).clear({0, 3, 0}, 6) == std::array<float, 2>{}, "a floor moves nothing aside");

	check(close(ground.open({-10, 50, 0}, {10, 50, 0}), 0.5f) && close(ground.open({10, 50, 0}, {-30, 50, 0}), 0.25f), "open up to a wall");
	const Ground walls(std::vector{wall(0, 0, 100), wall(5, 0, 100)});
	check(close(walls.open({-10, 50, 0}, {10, 50, 0}), 0.5f) && close(walls.open({10, 50, 0}, {-10, 50, 0}), 0.25f), "open up to the nearest wall");
	check(ground.open({-10, 150, 0}, {10, 150, 0}) == 1 && ground.open({-10, 50, 0}, {-1, 50, 0}) == 1 && ground.open({1, 50, 0}, {10, 50, 0}) == 1, "open");
	check(Ground(std::vector{plane(0, 0, kBig, rules::kWater)}).open({0, 5, 0}, {0, -5, 0}) == 1, "open through water");
}

void testStick() {
	check(deflection(128) == 0 && deflection(128 + 25) == 0 && deflection(128 - 25) == 0, "dead zone");
	check(close(deflection(0), -102.0f / 103) && close(deflection(255), 102.0f / 103) && close(deflection(154), 1.0f / 103), "deflection");
	Player p;
	check(close(wanted(p, kForward)[1], -65 * 102.0f / 103) && wanted(p, kForward)[0] == 0, "forward");
	check(close(wanted(p, {.stickY = 255})[1], 37 * 102.0f / 103), "back");
	check(close(wanted(p, {.stickY = 0, .lock = true})[1], -65 * 0.6f * 102.0f / 103) && close(wanted(p, {.stickY = 255, .lock = true})[1], 37 * 0.6f * 102.0f / 103) &&
			  close(wanted(p, {.stickX = 0, .strafe = true, .lock = true})[0], -65 * 0.6f * 102.0f / 103), "locked");
	check(wanted(p, {.stickX = 255}) == std::array<float, 2>{} && close(wanted(p, {.stickX = 255, .strafe = true})[0], 65 * 102.0f / 103), "aside");
	const auto both = wanted(p, {.stickX = 0, .stickY = 0, .strafe = true});
	check(close(both[0], -45.96f, 0.01f) && close(both[1], -45.96f, 0.01f), "both ways are no faster");
	check(wanted(p, {.stickY = 128 + 28}) == std::array<float, 2>{} && wanted(p, {.stickY = 128 + 29})[1] > 0, "the least that moves");
	// As the game was seen to go, back and aside.
	const auto bent = wanted(p, {.stickX = 216, .stickY = 189, .strafe = true}), steep = wanted(p, {.stickX = 128 + 127, .stickY = 255, .strafe = true});
	check(close(bent[0], 34.097f, 0.002f) && close(bent[1], 19.484f, 0.002f), "back and aside");
	check(close(steep[0], 36.0624f, 0.001f) && close(steep[1], 36.0624f, 0.001f), "back and aside alike");
	p.stance = Stance::Prone;
	check(close(wanted(p, kForward)[1], -11 * 102.0f / 103) && wanted(p, {.stickX = 255, .strafe = true}) == std::array<float, 2>{}, "prone");
	const auto ahead = wanted(p, {.stickX = 189, .stickY = 40, .strafe = true});
	p.across = true;
	const auto across = wanted(p, {.stickX = 221, .stickY = 78, .strafe = true});
	check(ahead[0] == 0 && close(ahead[1], -5.616f, 0.002f) && close(across[0], 4.445f, 0.002f) && across[1] == 0, "crawls one way at a time");
	check(close(wanted(p, {.stickX = 255, .strafe = true})[0], 5.5f * 102.0f / 103), "crawls aside");
	p.change = 0.1f;
	check(wanted(p, kForward) == std::array<float, 2>{}, "not while changing stance");
}

void testTurn() {
	const float full = 102.0f / 103;
	check(close(turnRate(Stance::Standing, full, 0), -3.7747f, 0.005f) && close(turnRate(Stance::Standing, -full, 0), 3.7747f, 0.005f), "turning");
	check(close(turnRate(Stance::Crouching, full, 0), -3.7747f * 0.75f, 0.005f) && close(turnRate(Stance::Prone, full, 0), -3.7747f / 2, 0.005f), "turning by stance");
	check(close(turnRate(Stance::Standing, full, full), -1.5137f, 0.06f) && close(turnRate(Stance::Standing, 71.0f / 103, 1), -0.6322f), "turning while running");
	check(close(turnRate(Stance::Standing, 71.0f / 103, 0.5f), -0.6842f) && close(turnRate(Stance::Prone, 71.0f / 103, 1), -0.3161f), "turning while going slowly, and prone");
	check(close(turnRate(Stance::Crouching, 71.0f / 103, 1), -0.6322f), "the same crouching");
	check(close(turnRate(Stance::Standing, 35.5f / 103, 1), -(0.2492f + (0.3481f - 0.2492f) * 3.5f / 13)), "between points");
	check(close(turnRate(Stance::Standing, 71.0f / 103, 0.25f), -(1.0680f + 0.6842f) / 2, 0.002f) && close(turnRate(Stance::Standing, 71.0f / 103, 0.75f), -(0.6322f + 0.6842f) / 2), "between speeds");
	check(close(turnRate(Stance::Prone, 71.0f / 103, 0.5f), -0.3421f) && close(turnRate(Stance::Standing, 1, 1), -1.5137f), "prone and going slowly, and a stick past its end");
	check(turnRate(Stance::Standing, 0, 1) == 0 && turnRate(Stance::Standing, 0, 0) == 0, "not turning");
}

void testWalk() {
	const Ground ground(std::vector{plane(0)});
	State state = start(ground, {0, 3, 0}, kAlongX);
	check(state.player.grounded && close(state.player.position[1], 0), "starts on the ground");
	step(ground, state, kForward);
	// From rest: 5 r + 500 / r.
	check(close(state.player.velocity[1], -(5 * 64.369f + 500 / 64.369f) / 60, 0.01f), "the first gain");
	const float v = state.player.velocity[1], r = 64.369f + v;
	step(ground, state, kForward);
	check(close(state.player.velocity[1], v - (5 * r + 1000 / r) / 60, 0.01f), "the gain when going");
	steps(ground, state, kForward, 58);
	check(close(state.player.velocity[1], -64.369f, 0.01f) && state.player.velocity[0] == 0 && state.tick == 60, "top speed");
	check(state.player.position[0] > 40 && close(state.player.position[2], 0, 0.01f), "forward is along x");
	// Turned round: only 5 r while it still goes the old way.
	step(ground, state, {.stickY = 255});
	check(close(state.player.velocity[1], -64.369f + 5 * (64.369f + 36.641f) / 60, 0.01f), "braking");
	step(ground, state, {});
	check(state.player.velocity == std::array<float, 2>{}, "stops at once");
	const Vector there = state.player.position;
	steps(ground, state, {}, 10);
	check(state.player.position == there, "stays");

	state = start(ground, {0, 0, 0}, 0);
	steps(ground, state, {.stickX = 255, .strafe = true}, 60);
	check(close(state.player.position[2], 0, 0.01f) && state.player.position[0] < -40 && state.player.yaw == 0, "right of +z is -x, without turning");
	state = start(ground, {0, 0, 0}, 0);
	step(ground, state, {.stickX = 255});
	check(close(state.player.yaw, 6.2831853f - 3.7747f / 60, 0.001f) && state.player.position[0] == 0, "turns right, on the spot");
	step(ground, state, {.stickX = 0});
	check(close(std::remainder(state.player.yaw, 6.2831853f), 0, 0.001f) && state.player.yaw >= 0, "and left");
	state = start(ground, {0, 0, 0}, 0);
	step(ground, state, {.stickX = 255, .stickY = 0, .strafe = true});
	check(close(state.player.velocity[0], -state.player.velocity[1]) && state.player.velocity[0] > 0, "both ways at once");
}

// Going two ways at once: what it does with them. Sticks by angle from aside, down, as far as that goes within a circle.
void testWays() {
	const Ground ground(std::vector{plane(0)});
	const auto stick = [](float degrees) {
		const float x = std::cos(degrees / 57.29578f) * 0.7f, y = std::sin(degrees / 57.29578f) * 0.7f;
		const auto byte = [](float v) { return static_cast<std::uint8_t>(128 + std::lround(v * 103 + (std::abs(v) < 0.005f ? 0.0f : v < 0 ? -25.0f : 25.0f))); };
		return Input{.stickX = byte(x), .stickY = byte(y), .strafe = true};
	};
	const auto backing = [&](std::initializer_list<float> angles) {
		State state = start(ground, {0, 0, 0}, 0);
		for (const float angle : angles) {
			step(ground, state, stick(angle));
		}
		return state.player.backing;
	};
	check(!backing({34}) && backing({37}) && backing({146 - 3}) && !backing({146}), "backing starts");
	check(backing({37, 12}) && !backing({37, 8}) && !backing({37, 8, 12}) && !backing({37, -45, 12}), "backing ends");
	State rest = start(ground, {0, 0, 0}, 0);
	step(ground, rest, stick(50));
	step(ground, rest, {});
	step(ground, rest, stick(30));
	check(rest.player.backing, "backing lasts through a rest");

	// The velocity aside, in the step in which it starts and the next: what it would be, times a part.
	State state = start(ground, {0, 0, 0}, 0);
	const Input equal{.stickX = 255, .stickY = 255, .strafe = true};
	step(ground, state, equal);
	check(close(state.player.velocity[0] / state.player.velocity[1], 1 - 28.0f / 65 * 10 / 55), "starts to back");
	const std::array<float, 2> v = state.player.velocity, e{36.0624f - v[0], 36.0624f - v[1]};
	const float much = std::hypot(e[0], e[1]), alike = (v[0] + v[1]) / std::hypot(v[0], v[1]) / std::sqrt(2.0f);
	const float gain = (5 * much + 1000 / much * (1 + alike) / 2) / 60;
	step(ground, state, equal);
	check(close(state.player.velocity[0], (v[0] + e[0] / much * gain) * (1 - 28.0f / 65 * 35 / 80)) && close(state.player.velocity[1], v[1] + e[1] / much * gain), "goes on backing");
	state = start(ground, {0, 0, 0}, 0);
	steps(ground, state, stick(20), 90);
	check(close(state.player.velocity[0], wanted(state.player, stick(20))[0]), "stepping aside and a little back");

	const auto across = [&](std::initializer_list<float> angles) {
		State prone = start(ground, {0, 0, 0}, 0, Stance::Prone);
		for (const float angle : angles) {
			step(ground, prone, stick(angle));
		}
		check((prone.player.velocity[0] == 0) != (prone.player.velocity[1] == 0), "crawls one way");
		return prone.player.velocity[0] != 0;
	};
	check(across({36}) && !across({41}) && across({-36}) && !across({-41}), "crawls aside");
	check(!across({80, 41}) && across({80, 36}) && across({10, 49}) && !across({10, 53}) && across({10, -49}), "goes on crawling its way");
	State prone = start(ground, {0, 0, 0}, 0, Stance::Prone);
	steps(ground, prone, {.stickX = 0, .strafe = true}, 2);
	check(close(prone.player.velocity[0], -5.5f * 102.0f / 103), "crawls to the left");
}

void testStance() {
	const Ground ground(std::vector{plane(0)});
	State state = start(ground, {0, 0, 0}, 0);
	step(ground, state, {.stance = true});
	check(state.player.stance == Stance::Standing && state.player.next == Stance::Crouching && close(state.player.change, 0.797f), "a change begins");
	steps(ground, state, {.stance = true}, 60);
	check(state.player.stance == Stance::Crouching && state.player.change == 0, "held, it changes once");
	step(ground, state, {});
	step(ground, state, {.stance = true});
	steps(ground, state, {}, 30);
	step(ground, state, {.stance = true});
	check(state.player.next == Stance::Prone && close(state.player.change, 0.820f - 31.0f / 60), "not changed while changing");
	steps(ground, state, {}, 60);
	check(state.player.stance == Stance::Prone, "prone");
	step(ground, state, kForward);
	check(close(state.player.velocity[1], -11 * 102.0f / 103), "crawling is at once");
	step(ground, state, {});
	step(ground, state, {.stance = true});
	check(close(state.player.change, 0.918f), "and getting up");
	step(ground, state, kForward);
	check(state.player.velocity == std::array<float, 2>{}, "does not go while changing");
	steps(ground, state, {}, 60);
	check(state.player.stance == Stance::Standing, "up again");
	state.player.grounded = false;
	step(ground, state, {.stance = true});
	check(state.player.change == 0, "not in the air");
}

void testLook() {
	const Ground ground(std::vector{plane(0)});
	State state = start(ground, {0, 0, 0}, 0);
	check(close(state.player.pitch, rules::kPitchRest), "pitch at rest");
	step(ground, state, {.stickY = 0, .freeLook = true});
	check(state.player.freeLook && close(state.player.pitch, rules::kPitchRest + 102.0f / 103 / 60 * 60 * 0.0174533f) && state.player.velocity == std::array<float, 2>{}, "looks up and does not go");
	steps(ground, state, {.stickY = 0, .freeLook = true}, 200);
	check(close(state.player.pitch, rules::kPitchHigh), "up to a limit");
	steps(ground, state, {.stickY = 255}, 400);
	check(close(state.player.pitch, rules::kPitchLow), "down to a limit");
	step(ground, state, {.freeLook = true});
	check(!state.player.freeLook && close(state.player.pitch, rules::kPitchRest), "back");
}

void testGround() {
	// Straight up a slope, the way along x is slower by the square of how much its normal is up.
	const float slope = 0.5f, ny = 1 / std::sqrt(1 + slope * slope);
	const Ground hill(std::vector{plane(0, slope)});
	const auto moved = [&](float yaw, const Ground &ground) {
		State state = start(ground, {0, 10, 0}, yaw);
		state.player.velocity = {0, -60};
		const Vector before = state.player.position;
		step(ground, state, kForward);
		return Vector{state.player.position[0] - before[0], state.player.position[1] - before[1], state.player.position[2] - before[2]};
	};
	const float speed = moved(0, Ground(std::vector{plane(0)}))[2];
	const Vector up = moved(kAlongX, hill), down = moved(-kAlongX, hill), across = moved(0, hill);
	check(close(up[0], speed * ny * ny) && close(up[1], up[0] * slope), "up a slope");
	check(close(down[0], -speed) && close(down[1], -speed * slope), "down a slope");
	check(close(across[2], speed) && close(across[1], 0), "across a slope");

	// In water, deeper and deeper.
	for (const auto &[depth, part] : {std::pair{2.0f, 0.9f}, std::pair{6.0f, 0.7f}, std::pair{40.0f, 0.3f}}) {
		const Ground pond(std::vector{plane(0), plane(depth, 0, kBig, rules::kWater)});
		State wet = start(pond, {0, 0, 0}, 0);
		steps(pond, wet, kForward, 120);
		check(close(wet.player.velocity[1], -65 * 102.0f / 103 * part, 0.01f) && close(wet.player.position[1], 0), "in water");
	}

	// The limit of what can be stood on.
	for (const auto &[steep, stays] : {std::pair{0.7666f, true}, std::pair{0.7648f, false}}) {
		const Ground side(std::vector{plane(0, std::sqrt(1 - steep * steep) / steep)});
		State state = start(side, {0, 6 * (1 / steep - 1), 0}, 0);
		const Vector before = state.player.position;
		steps(side, state, {}, 30);
		check((state.player.position == before) == stays && (stays || (state.player.position[0] < -5 && state.player.grounded)), "how steep is too steep");
		steps(side, state, {}, 200);
		check(stays || state.player.slide == rules::kSlide, "no faster than that");
	}
	// Up a ramp that is too steep: along it, but not up.
	std::vector<CollisionPolygon> ramp{plane(0)};
	ramp.push_back({{{50, 0, -kBig}, {150, 130, -kBig}, {150, 130, kBig}, {50, 0, kBig}}, kPlain});
	const Ground steep(ramp);
	State state = start(steep, {0, 0, 0}, kAlongX);
	steps(steep, state, kForward, 180);
	check(state.player.position[1] < 1 && state.player.position[0] > 30 && state.player.position[0] < 60, "not up what is too steep");
	state = start(steep, {0, 0, 0}, kAlongX / 2);
	steps(steep, state, kForward, 180);
	check(state.player.position[1] < 1 && state.player.position[2] > 80, "along what is too steep");

	// Down a valley with a floor that falls away, held against its steep side: goes on, and stays on the floor.
	std::vector<CollisionPolygon> valley{plane(0, -0.05f)};
	valley.push_back({{{-kBig, 50, 20}, {kBig, -50, 20}, {kBig, 50, 90}, {-kBig, 150, 90}}, kPlain});
	const Ground side(valley);
	state = start(side, {0, 1, 0}, kAlongX / 2);
	steps(side, state, kForward, 240);
	check(state.player.position[0] > 100 && state.player.grounded && state.player.position[2] < 25 && close(state.player.position[1], state.player.position[0] * -0.05f, 0.2f), "along a steep side, downhill");
	// Where two steep sides meet it ends, without shaking.
	valley.push_back({{{200, -20, -kBig}, {270, 100, -kBig}, {270, 100, kBig}, {200, -20, kBig}}, kPlain});
	const Ground wedge(valley);
	steps(wedge, state, kForward, 240);
	const Vector in = state.player.position;
	steps(wedge, state, kForward, 60);
	check(std::hypot(state.player.position[0] - in[0], state.player.position[2] - in[2]) < 0.5f && in[0] > 150 && in[1] < 5 && state.player.grounded, "into a steep corner");

	// No step throws anyone about, nor does one end in what is too steep. The farthest that one goes, and the highest it gets.
	const auto farthest = [](const Ground &on, State walker, int count) {
		float most = 0, high = -1000;
		bool slid = false;
		for (int i = 0; i < count; ++i) {
			const Vector from = walker.player.position;
			step(on, walker, kForward);
			most = std::max(most, std::hypot(walker.player.position[0] - from[0], walker.player.position[2] - from[2]));
			high = std::max(high, walker.player.position[1]);
			slid = slid || walker.player.slide > 0;
		}
		return std::tuple{most, high, slid};
	};
	{
		// Straight at it and along it, it is never stood on.
		const auto [most, high, slid] = farthest(steep, start(steep, {0, 0, 0}, kAlongX / 2), 240);
		check(most < 1.6f && high < 0.1f && !slid, "along what is too steep without sliding");
	}
	{
		// Between a wall and a steep side that come together.
		std::vector<CollisionPolygon> narrow{plane(0), wall(0, 0, 100)};
		narrow.push_back({{{-40, 0, -100}, {-2, 0, 300}, {-102, 130, 300}, {-140, 130, -100}}, kPlain});
		const Ground corridor(narrow);
		const auto [most, high, slid] = farthest(corridor, start(corridor, {-18, 0, -90}, 0), 600);
		check(most < 1.6f && high < 2 && !slid, "where a wall and a steep side come together");
	}
	for (const float low : {1.0f, 3.0f, 5.0f, 6.0f}) {
		// A steep slab in the air.
		std::vector<CollisionPolygon> slab{plane(0)};
		slab.push_back({{{50, low, -kBig}, {150, low + 90, -kBig}, {150, low + 90, kBig}, {50, low, kBig}}, kPlain});
		const Ground hanging(slab);
		for (const float yaw : {kAlongX, kAlongX / 2}) {
			const float most = std::get<0>(farthest(hanging, start(hanging, {0, 0, 0}, yaw), 240));
			check(most < 3.5f, "at a slab at " + std::to_string(low));
		}
	}
	{
		// A path with a steep side that goes on down, far, under it.
		std::vector<CollisionPolygon> path{{{{-20, 0, -kBig}, {20, 0, -kBig}, {20, 0, kBig}, {-20, 0, kBig}}, kPlain}, plane(-300)};
		path.push_back({{{20, -30, -kBig}, {20, 0, -kBig}, {120, 130, -kBig}, {120, 100, -kBig}}, kPlain});
		path.push_back({{{20, 0, -kBig}, {120, 130, -kBig}, {120, 130, kBig}, {20, 0, kBig}}, kPlain});
		const Ground cliff(path);
		const auto [most, high, slid] = farthest(cliff, start(cliff, {0, 0, 0}, kAlongX / 2), 300);
		State along = start(cliff, {0, 0, 0}, kAlongX / 2);
		steps(cliff, along, kForward, 300);
		check(most < 1.6f && high < 1 && !slid && along.player.position[2] > 150, "at a steep side over a drop");
	}

	// Steps that can be climbed and one that cannot.
	for (const float height : {1.0f, 4.0f, 6.4f}) {
		const Ground ground(ledge(50, height));
		state = start(ground, {0, 0, 0}, kAlongX);
		steps(ground, state, kForward, 120);
		check(close(state.player.position[1], height, 0.01f) && state.player.position[0] > 80, "up a step");
		state = start(ground, {100, height, 0}, -kAlongX);
		steps(ground, state, kForward, 120);
		check(close(state.player.position[1], 0, 0.01f) && state.player.position[0] < 30 && state.player.grounded, "down a step");
	}
	const Ground high(ledge(50, 14));
	state = start(high, {0, 0, 0}, kAlongX);
	steps(high, state, kForward, 120);
	check(close(state.player.position[0], 50 - 6.3f, 0.02f) && state.player.position[1] == 0, "a wall stops at its distance");
	state = start(high, {0, 0, 0}, kAlongX / 2);
	steps(high, state, kForward, 180);
	check(close(state.player.position[0], 50 - 6.3f, 0.02f) && state.player.position[2] > 60, "along a wall");
	// Into a corner of two walls.
	std::vector<CollisionPolygon> room{plane(0), wall(50, 0, 40)};
	room.push_back({{{-kBig, 0, 30}, {kBig, 0, 30}, {kBig, 40, 30}, {-kBig, 40, 30}}, kPlain});
	const Ground corner(room);
	state = start(corner, {0, 0, 0}, kAlongX / 2);
	steps(corner, state, kForward, 240);
	check(close(state.player.position[0], 43.7f, 0.05f) && close(state.player.position[2], 23.7f, 0.05f), "into a corner");
}

void testFall() {
	const Ground ground(std::vector{plane(0)});
	State state;
	state.player.position = {0, 100, 0};
	step(ground, state, {});
	check(!state.player.grounded && close(state.player.fall, -235.0f / 60) && close(state.player.position[1], 100 - 235.0f / 3600), "falls");
	steps(ground, state, {}, 53);
	check(!state.player.grounded, "still falls");
	steps(ground, state, {}, 10);
	check(state.player.grounded && state.player.position[1] == 0 && state.player.fall == 0, "lands");
	// Off a ledge, keeping the speed.
	const Ground high(ledge(50, 60));
	state = start(high, {100, 60, 0}, -kAlongX);
	steps(high, state, kForward, 60);
	check(!state.player.grounded && state.player.position[1] < 60 && state.player.velocity[1] < -60, "off a ledge");
	steps(high, state, {}, 60);
	check(state.player.grounded && close(state.player.position[1], 0) && state.player.position[0] < 45, "down from a ledge");
	// Fast enough to pass a floor in one step.
	state = {};
	state.player.position = {0, 5, 0};
	state.player.fall = -5000;
	step(ground, state, {});
	check(state.player.grounded && state.player.position[1] == 0, "not through a floor");
	// Over nothing.
	const Ground small(std::vector{plane(0, 0, 10)});
	state = start(small, {500, 0, 0}, 0);
	steps(small, state, kForward, 20000);
	check(!state.player.grounded && std::isfinite(state.player.position[1]) && load(save(state, {}), {}).has_value(), "over nothing it falls, but not out of numbers");
}

std::vector<CollisionPolygon> rough(unsigned seed) {
	std::mt19937 random(seed);
	const auto number = [&](float low, float high) { return low + (high - low) * static_cast<float>(random() % 10000) / 10000; };
	std::vector<CollisionPolygon> out{plane(0, 0.02f)};
	for (int i = 0; i < 400; ++i) {
		const Vector at{number(-300, 300), number(-20, 40), number(-300, 300)};
		CollisionPolygon polygon{{}, static_cast<std::uint32_t>(random() % 24)};
		for (int k = 0; k < 4; ++k) {
			polygon.corners.push_back({at[0] + number(-40, 40), at[1] + number(-15, 15), at[2] + number(-40, 40)});
		}
		out.push_back(polygon);
	}
	return out;
}

Input randomInput(std::mt19937 &random) {
	return {.stickX = static_cast<std::uint8_t>(random()), .stickY = static_cast<std::uint8_t>(random() % 3 == 0 ? random() : 0), .strafe = random() % 4 == 0,
			.lock = random() % 8 == 0, .stance = random() % 32 == 0, .freeLook = random() % 64 == 0};
}

void testRepeats() {
	for (unsigned seed = 1; seed <= 8; ++seed) {
		const Ground ground(rough(seed));
		State a = start(ground, {0, 60, 0}, 0), b = a;
		std::mt19937 random(seed);
		const Origin origin{"disc", "level"};
		for (int i = 0; i < 1500; ++i) {
			const Input input = randomInput(random);
			step(ground, a, input);
			step(ground, b, input);
			// Through a save and back it goes on the same.
			if (i % 50 == 0) {
				const auto loaded = load(save(b, origin), origin);
				check(loaded.has_value(), "a state of a walk loads");
				b = loaded.value_or(State{});
			}
			if (!(a == b)) {
				check(false, "the same state and input give the same state, also through a save");
				break;
			}
			const Player &p = a.player;
			if (!std::isfinite(p.position[0] + p.position[1] + p.position[2]) || std::hypot(p.velocity[0], p.velocity[1]) > 66) {
				check(false, "a walk over rough ground stays sensible");
				break;
			}
		}
	}
}

void testSave() {
	const Origin origin{"UCUS-00000", "LEVEL/FILE.ZDB"};
	State state;
	state.tick = 0x123456789ABCDEF0;
	state.player = {{1, 2, 3}, {4, 5}, 6, 0.7f, 0.8f, Stance::Crouching, Stance::Prone, 0.9f, true, 10, true, true, true, true, true};
	const auto bytes = save(state, origin);
	const auto back = load(bytes, origin);
	check(back && *back == state, back ? "saved and loaded" : back.error());

	// Every field is saved: changing one changes the bytes, and it comes back changed.
	const std::vector<std::function<void(State &)>> changes{
		[](State &s) { ++s.tick; }, [](State &s) { ++s.player.position[0]; }, [](State &s) { ++s.player.position[1]; }, [](State &s) { ++s.player.position[2]; },
		[](State &s) { ++s.player.velocity[0]; }, [](State &s) { ++s.player.velocity[1]; }, [](State &s) { ++s.player.fall; }, [](State &s) { ++s.player.yaw; },
		[](State &s) { ++s.player.pitch; }, [](State &s) { s.player.stance = Stance::Standing; }, [](State &s) { s.player.next = Stance::Standing; },
		[](State &s) { ++s.player.change; }, [](State &s) { s.player.grounded = false; }, [](State &s) { ++s.player.slide; }, [](State &s) { s.player.backing = false; }, [](State &s) { s.player.across = false; },
		[](State &s) { s.player.freeLook = false; },
		[](State &s) { s.player.heldStance = false; }, [](State &s) { s.player.heldFreeLook = false; }};
	for (std::size_t i = 0; i < changes.size(); ++i) {
		State other = state;
		changes[i](other);
		const auto loaded = load(save(other, origin), origin);
		check(!(other == state) && loaded && *loaded == other, "field " + std::to_string(i) + " is saved");
	}

	const auto refused = [&](std::vector<std::byte> bad, const std::string &why, const std::string &what, const Origin &of) {
		const auto result = load(bad, of);
		check(!result && result.error().contains(why), what + (result ? " (loaded)" : ": " + result.error()));
	};
	refused(bytes, "of disc UCUS-00000", "another disc", {"UCUS-11111", origin.level});
	refused(bytes, "LEVEL/FILE.ZDB, not of", "another level", {origin.disc, "OTHER"});
	auto bad = bytes;
	bad[0] = std::byte{0};
	refused(bad, "not a saved state", "another file", origin);
	bad = bytes;
	bad[4] = std::byte{kSaveVersion + 1};
	refused(bad, "version", "another version", origin);
	for (std::size_t i = 8; i < bytes.size(); ++i) {
		bad = bytes;
		bad[i] ^= std::byte{1};
		refused(bad, "damaged", "a byte changed", origin);
	}
	for (std::size_t size = 0; size < bytes.size(); ++size) {
		check(!load(std::span(bytes).first(size), origin), "cut off");
	}
	// Whole, but with what no state can have.
	const auto insane = [&](const std::function<void(State &)> &change, const std::string &what) {
		State other = state;
		change(other);
		refused(save(other, origin), "damaged", what, origin);
	};
	insane([](State &s) { s.player.yaw = std::numeric_limits<float>::quiet_NaN(); }, "no number");
	insane([](State &s) { s.player.position[1] = std::numeric_limits<float>::infinity(); }, "endless");
	insane([](State &s) { s.player.position[1] = 2e6f; }, "too far");
	insane([](State &s) { s.player.stance = static_cast<Stance>(3); }, "a stance that is none");
	// Whole, but not a state: cut off, longer, and a truth that is neither.
	const auto sealed = [](std::vector<std::byte> inside) {
		const auto crc = crc32_z(0, reinterpret_cast<const Bytef *>(inside.data()), inside.size());
		for (std::size_t i = 0; i < 4; ++i) {
			inside.push_back(static_cast<std::byte>(crc >> (8 * i)));
		}
		return inside;
	};
	const std::vector<std::byte> inside(bytes.begin(), bytes.end() - 4);
	check(sealed(inside) == bytes, "the test seals as the program does");
	for (std::size_t size = 8; size < inside.size(); ++size) {
		refused(sealed({inside.begin(), inside.begin() + static_cast<std::ptrdiff_t>(size)}), "damaged", "cut off and sealed", origin);
	}
	bad = inside;
	bad.push_back(std::byte{0});
	refused(sealed(bad), "damaged", "longer", origin);
	bad = inside;
	bad.back() = std::byte{2};
	refused(sealed(bad), "damaged", "neither true nor false", origin);
	bad = inside;
	bad[8] = bad[9] = bad[10] = bad[11] = std::byte{0xFF};
	refused(sealed(bad), "damaged", "a name longer than anything", origin);
	refused(save(state, {std::string(300, 'x'), ""}), "damaged", "a long name", {std::string(300, 'x'), ""});
	std::mt19937 random(3);
	for (int n = 0; n < 20000; ++n) {
		std::vector<std::byte> noise(random() % 120);
		std::ranges::generate(noise, [&] { return static_cast<std::byte>(random()); });
		std::copy_n(bytes.begin(), std::min<std::size_t>(noise.size(), 8), noise.begin());
		check(!load(noise, origin), "noise");
	}
}

}  // namespace

int main() {
	testSupport();
	testClear();
	testStick();
	testTurn();
	testWalk();
	testWays();
	testStance();
	testLook();
	testGround();
	testFall();
	testRepeats();
	testSave();
	return failures == 0 ? 0 : 1;
}
