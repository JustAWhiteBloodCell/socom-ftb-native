#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <numbers>
#include <random>
#include <set>
#include <string>

#include <zlib.h>

#include "formats/names.h"
#include "sim/people.h"
#include "sim/rules.h"
#include "sim/save.h"

using namespace socom;
using namespace socom::sim;
using formats::CollisionPolygon;

namespace {

const Rules kRules = rules::all();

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

// With its front the other way.
CollisionPolygon back(CollisionPolygon polygon) {
	std::ranges::reverse(polygon.corners);
	return polygon;
}

// With its front up.
CollisionPolygon up(CollisionPolygon polygon) {
	const auto &c = polygon.corners;
	const float y = (c[1][2] - c[0][2]) * (c[2][0] - c[0][0]) - (c[1][0] - c[0][0]) * (c[2][2] - c[0][2]);
	return y < 0 ? back(polygon) : polygon;
}

// y = height + slope * x, over a square of x and z.
CollisionPolygon plane(float height, float slope = 0, float size = kBig, std::uint32_t material = kPlain) {
	const auto at = [&](float x, float z) { return Vector{x, height + slope * x, z}; };
	return up({{at(-size, -size), at(size, -size), at(size, size), at(-size, size)}, material});
}

// Upright, across z, from a height to another, facing lower x.
CollisionPolygon wall(float x, float low, float high) { return {{{x, low, -kBig}, {x, low, kBig}, {x, high, kBig}, {x, high, -kBig}}, kPlain}; }

// A step up to a height for x over a place.
std::vector<CollisionPolygon> ledge(float x, float height) {
	return {plane(0), wall(x, 0, height), up({{{x, height, -kBig}, {kBig, height, -kBig}, {kBig, height, kBig}, {x, height, kBig}}, kPlain})};
}

// Going up by a slope for x over a place.
CollisionPolygon ramp(float x, float slope, float from = 0, float length = kBig) {
	return up({{{x, from, -kBig}, {x + length, from + slope * length, -kBig}, {x + length, from + slope * length, kBig}, {x, from, kBig}}, kPlain});
}
float slopeOf(float ny) { return std::sqrt(1 - ny * ny) / ny; }

constexpr float kAlongX = 1.5707963f;  // yaw that looks along +x
constexpr Input kForward{.stickY = 0};

void steps(const Ground &ground, State &state, const Input &input, int count) {
	for (int i = 0; i < count; ++i) {
		step(ground, kRules, state, input);
	}
}

void testTurned() {
	// A door from the hinge at 0 to 20 along x; its y is up. A right-handed quarter takes x to -z.
	const formats::CollisionPolygon door{{{20, 0, 0}, {0, 0, 0}, {0, 100, 0}, {20, 100, 0}}, 12, 7};
	Ground ground(std::vector{plane(0), door});
	const auto across = [&] { return ground.open({10, 10, 5}, {10, 10, -5}) < 1 || ground.open({10, 10, -5}, {10, 10, 5}) < 1; };
	const auto aside = [&] { return ground.open({5, 10, -10}, {-5, 10, -10}) < 1 || ground.open({-5, 10, -10}, {5, 10, -10}) < 1; };
	check(across() && !aside(), "closed");
	const Ground::Turn open{7, {0, 0, 0}, {0, 1, 0}, 1.5707963f, {}};
	ground.turn({open});
	check(!across() && aside(), "open");
	Ground other(std::vector{plane(0), door});
	for (int i = 0; i < 10; ++i) {
		other.turn({{7, {0, 0, 0}, {0, 1, 0}, 0.1f * static_cast<float>(i), {}}});
	}
	other.turn({open});
	const auto one = ground.struck({5, 10, -10}, {-5, 10, -10}), two = other.struck({5, 10, -10}, {-5, 10, -10});
	check(one.has_value() == two.has_value() && (!one || (one->part == two->part && one->normal == two->normal)), "the same whatever was before");
	ground.turn({});
	check(across() && !aside(), "closed again");
	ground.turn({{9, {}, {0, 1, 0}, 1, {}}});
	check(across(), "another node");
	ground.turn({{7, {0, 0, 0}, {0, 1, 0}, 0, {0, 0, 30}}});
	check(!across() && (ground.open({10, 10, 35}, {10, 10, 25}) < 1 || ground.open({10, 10, 25}, {10, 10, 35}) < 1), "shifted");
	const Vector p = Ground::turned({1, {1, 0, 0}, {0, 1, 0}, 1.5707963f, {}}, {1, 3, 1});
	check(close(p[0], 2, 1e-4f) && close(p[1], 3, 1e-4f) && close(p[2], 0, 1e-4f), "z to x");
}

void testWithout() {
	std::vector<formats::CollisionPolygon> polygons{plane(0), plane(50), wall(0, 0, 20)};
	polygons[1].below = 7;
	polygons[2].below = 8;
	Ground ground(polygons);
	const auto high = [&] { return ground.support(40, 40, 100)->feet; };
	const Vector from{0, 10, 30}, to{0, 10, -30};
	const bool walled = ground.open(from, to) < 1;
	check(close(high(), 50, 0.1f), "a floor of a node");
	ground.without({7});
	check(close(high(), 0, 0.1f) && (ground.open(from, to) < 1) == walled, "is gone, and nothing else");
	ground.without({7, 8});
	check(ground.open(from, to) >= 1, "both");
	ground.without({});
	check(close(high(), 50, 0.1f) && (ground.open(from, to) < 1) == walled, "and there again");
	ground.without({0});
	check(close(high(), 50, 0.1f) && ground.support(40, 40, 10).has_value(), "what is of no node stays");
}

void testSupport() {
	const Ground flat(std::vector{plane(5)});
	const auto plain = flat.support(1, 2, 100);
	check(plain && close(plain->feet, 5) && plain->face && close(plain->normal[1], 1), "on a plane");
	check(!Ground(std::vector{back(plane(5))}).support(1, 2, 100), "not on the back of one");
	check(Ground(std::vector{plane(0, slopeOf(0.644f))}).support(0, 0, 100) && !Ground(std::vector{plane(0, slopeOf(0.642f))}).support(0, 0, 100), "how steep a face still holds");
	for (const float slope : {0.2f, 0.7f, 1.1f}) {
		const float ny = 1 / std::sqrt(1 + slope * slope);
		const Ground ground(std::vector{plane(0, slope)});
		const auto on = ground.support(50, 3, 1000);
		check(on && close(on->feet, slope * 50 + 6 * (1 / ny - 1), 0.02f) && close(on->normal[1], ny) && on->normal[0] < 0, "on a slope");
	}
	const Ground two(std::vector{plane(0), plane(50)}), turned(std::vector{plane(50), plane(0)});
	check(close(turned.support(0, 0, 60)->feet, 50), "the highest, whatever the order");
	const Ground top(std::vector{wall(0, 0, 20), plane(0)});
	check(close(top.support(0, 0, 60)->feet, 0), "not on the edge of a wall");
	check(close(two.support(0, 0, 60)->feet, 50) && close(two.support(0, 0, 49)->feet, 0) && !two.support(0, 0, -1), "the highest that is low enough");
	check(!two.support(kBig + 7, 0, 60) && two.support(kBig + 5, 0, 60), "past an edge");
	// Over an edge: a circle around it.
	const auto edge = two.support(kBig + 3, 0, 60);
	check(edge && close(edge->feet, 50 + std::sqrt(27.0f) - 6, 0.02f) && !edge->face && close(edge->normal[0], 0.5f), "on an edge");
	const auto corner = two.support(kBig + 3, kBig + 4, 60);
	check(corner && close(corner->feet, 50 + std::sqrt(11.0f) - 6, 0.02f) && !corner->face, "on a corner");
	// An edge that goes up under the sphere: against many points of it.
	const Ground ridge(std::vector{up({{{-20, 0, 0}, {20, 30, 0}, {-20, 0, 100}}, kPlain})});
	float most = -100;
	for (int i = 0; i <= 4000; ++i) {
		const float t = static_cast<float>(i) / 4000, x = -20 + 40 * t, y = 30 * t, d = (3 - x) * (3 - x) + 4;
		most = d < 36 ? std::max(most, y + std::sqrt(36 - d) - 6) : most;
	}
	check(ridge.support(3, -2, 100) && close(ridge.support(3, -2, 100)->feet, most, 0.02f), "on an edge that goes up");
	// The top of a face of ny 0.7, 5 over a floor: beside it the sphere would rest 4.2 up on its edge, but stands on the floor.
	const Ground steep(std::vector{plane(0), up({{{-50, 5, 0}, {0, -97.02f, 100}, {50, 5, 0}}, kPlain})});
	const auto below = steep.support(0, -3, 60);
	check(below && close(below->feet, 0) && below->face, "not on the edge of a face too steep to stand on");
	const Ground lone(std::vector{plane(-20), up({{{-50, 5, 0}, {0, -97.02f, 100}, {50, 5, 0}}, kPlain})});
	const auto seam = lone.support(0, -3, 60);
	check(seam && close(seam->feet, 5 + std::sqrt(27.0f) - 6, 0.02f) && !seam->face, "but on it with nothing within a step below");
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
	const auto move = ground.clear({-4, 50, 3});
	check(close(move[0], -2.3f) && close(move[1], 0), "out of a wall");
	check(ground.clear({4, 50, 3}) == std::array<float, 2>{}, "not out of its back");
	check(ground.clear({-6.3f, 50, 3}) == std::array<float, 2>{}, "clear already");
	// The edges of walls, as the game's were seen to stop the player: 6 and 8 high, and hanging from 14 and 14.5.
	const auto stops = [](const Ground &at, float x) { return at.clear({x, 0, 3})[0] + x; };
	check(close(stops(Ground(std::vector{wall(0, -40, 6)}), -5.5f), -5.737f, 0.02f) && close(stops(Ground(std::vector{wall(0, -40, 8)}), -5), -6.271f, 0.02f), "by its top edge");
	check(close(stops(Ground(std::vector{wall(0, 14, 300)}), -5), -6.289f, 0.02f) && close(stops(Ground(std::vector{wall(0, 14.5f, 300)}), -5), -6.237f, 0.02f), "by its low edge");
	check(close(stops(Ground(std::vector{wall(0, 8.6f, 9)}), -5), -6.3f, 0.01f) && close(stops(Ground(std::vector{wall(0, 13, 13.2f)}), -5), -6.3f, 0.02f), "by a board at each height");
	check(stops(Ground(std::vector{wall(0, -40, 5)}), -4) == -4 && stops(Ground(std::vector{wall(0, 15, 300)}), -5) == -5, "over it, and under it");
	// Leaning ones: the plane stays 6.3 from the sphere.
	for (const float ny : {0.3f, 0.5f, 0.6f}) {
		const float x = stops(Ground(std::vector{ramp(-100 / slopeOf(ny), slopeOf(ny), -100)}), -1);
		check(close(-x * std::sqrt(1 - ny * ny) + 8.6f * ny, 6.3f, 0.01f), "out of a leaning wall");
	}
	check(stops(Ground(std::vector{ramp(-50, slopeOf(0.65f), -50)}), 5) == 5, "what holds is no wall");
	// What leans over stops the higher one, as in the game, 10.88 from where the face meets the floor.
	const CollisionPolygon leaning{{{0, 0, -kBig}, {0, 0, kBig}, {-120 * 0.3145f, 120, kBig}, {-120 * 0.3145f, 120, -kBig}}, kPlain};
	check(close(stops(Ground(std::vector{leaning}), -9), -10.88f, 0.02f), "what leans over");
	check(stops(Ground(std::vector{back(plane(14))}), -9) == -9, "a ceiling is no wall");
	check(Ground(std::vector{plane(0)}).clear({0, -3, 0}) == std::array<float, 2>{}, "a floor moves nothing aside");
	CollisionPolygon wet = wall(0, 0, 100);
	wet.material = rules::kWater;
	check(stops(Ground(std::vector{wet}), -1) == -1, "nor does water");
	CollisionPolygon through = wall(0, 0, 100);
	through.walkedThrough = true;
	check(stops(Ground(std::vector{through}), -1) == -1, "nor what is walked through");

	check(close(ground.open({-10, 50, 0}, {10, 50, 0}), 0.5f) && close(ground.open({10, 50, 0}, {-30, 50, 0}), 0.25f), "open up to a wall");
	const Ground walls(std::vector{wall(0, 0, 100), wall(5, 0, 100)});
	check(close(walls.open({-10, 50, 0}, {10, 50, 0}), 0.5f) && close(walls.open({10, 50, 0}, {-10, 50, 0}), 0.25f), "open up to the nearest wall");
	check(ground.open({-10, 150, 0}, {10, 150, 0}) == 1 && ground.open({-10, 50, 0}, {-1, 50, 0}) == 1 && ground.open({1, 50, 0}, {10, 50, 0}) == 1, "open");
	check(Ground(std::vector{plane(0, 0, kBig, rules::kWater)}).open({0, 5, 0}, {0, -5, 0}) == 1, "open through water");
}

// The simulation goes by the rules it is given, not by fixed numbers.
void testRules() {
	check(rules::fits(kRules), "the second disc's rules: no step is longer than the body");
	Rules fast = kRules;
	fast.speeds[0].forward *= 2;
	Player p;
	check(close(wanted(fast, p, kForward)[1], 2 * wanted(kRules, p, kForward)[1]), "a faster run");
	fast.speeds[0].forward = 1000;
	check(!rules::fits(fast), "too fast to fit");
	Rules slow = kRules;
	slow.stanceChange[0] = 2;
	const Ground ground(std::vector{plane(0, 0, kBig)});
	State state = start(ground, {0, 0, 0}, 0);
	step(ground, slow, state, {.stance = true});
	check(close(state.player.change, 2), "a stance changes as long as the rules say");
	Rules turning = kRules;
	turning.turn[0] *= 2;
	check(close(turnRate(turning, Stance::Standing, 0.5f, 0), 2 * turnRate(kRules, Stance::Standing, 0.5f, 0)), "turns as fast as the rules say");
}

void testBeginMission() {
	const Ground ground(std::vector{plane(0, 0, kBig)});
	const State begun = beginMission(ground, {0, 3, 0}, kAlongX);
	check(begun.player.stance == Stance::Crouching && begun.player.next == Stance::Crouching && begun.player.change == 0, "a mission begins crouched, not changing");
	check(begun.player.grounded && close(begun.player.position[1], 0) && close(begun.player.yaw, kAlongX), "on the ground, facing the given way");
}

void testStick() {
	check(deflection(128) == 0 && deflection(128 + 25) == 0 && deflection(128 - 25) == 0, "dead zone");
	check(close(deflection(0), -102.0f / 103) && close(deflection(255), 102.0f / 103) && close(deflection(154), 1.0f / 103), "deflection");
	Player p;
	check(close(wanted(kRules, p, kForward)[1], -65 * 102.0f / 103) && wanted(kRules, p, kForward)[0] == 0, "forward");
	check(close(wanted(kRules, p, {.stickY = 255})[1], 37 * 102.0f / 103), "back");
	check(close(wanted(kRules, p, {.stickY = 0, .lock = true})[1], -65 * 0.6f * 102.0f / 103) && close(wanted(kRules, p, {.stickY = 255, .lock = true})[1], 37 * 0.6f * 102.0f / 103) &&
			  close(wanted(kRules, p, {.stickX = 0, .strafe = true, .lock = true})[0], -65 * 0.6f * 102.0f / 103), "locked");
	check(wanted(kRules, p, {.stickX = 255}) == std::array<float, 2>{} && close(wanted(kRules, p, {.stickX = 255, .strafe = true})[0], 65 * 102.0f / 103), "aside");
	{
		Player laden = p;
		laden.burden = 0.96f;
		check(close(wanted(kRules, laden, kForward)[1], -65 * 0.96f * 102.0f / 103), "what is carried slows the top speed");
	}
	const auto both = wanted(kRules, p, {.stickX = 0, .stickY = 0, .strafe = true});
	check(close(both[0], -45.96f, 0.01f) && close(both[1], -45.96f, 0.01f), "both ways are no faster");
	check(wanted(kRules, p, {.stickY = 128 + 28}) == std::array<float, 2>{} && wanted(kRules, p, {.stickY = 128 + 29})[1] > 0, "the least that moves");
	// As the game was seen to go, back and aside.
	const auto bent = wanted(kRules, p, {.stickX = 216, .stickY = 189, .strafe = true}), steep = wanted(kRules, p, {.stickX = 128 + 127, .stickY = 255, .strafe = true});
	check(close(bent[0], 34.097f, 0.002f) && close(bent[1], 19.484f, 0.002f), "back and aside");
	check(close(steep[0], 36.0624f, 0.001f) && close(steep[1], 36.0624f, 0.001f), "back and aside alike");
	p.stance = Stance::Prone;
	check(close(wanted(kRules, p, kForward)[1], -11 * 102.0f / 103) && wanted(kRules, p, {.stickX = 255, .strafe = true}) == std::array<float, 2>{}, "prone");
	const auto ahead = wanted(kRules, p, {.stickX = 189, .stickY = 40, .strafe = true});
	p.across = true;
	const auto across = wanted(kRules, p, {.stickX = 221, .stickY = 78, .strafe = true});
	check(ahead[0] == 0 && close(ahead[1], -5.616f, 0.002f) && close(across[0], 4.445f, 0.002f) && across[1] == 0, "crawls one way at a time");
	check(close(wanted(kRules, p, {.stickX = 255, .strafe = true})[0], 5.5f * 102.0f / 103), "crawls aside");
	p.change = 0.1f;
	check(wanted(kRules, p, kForward) == std::array<float, 2>{}, "not while changing stance");
}

void testTurn() {
	const float full = 102.0f / 103;
	check(close(turnRate(kRules, Stance::Standing, full, 0), -3.7747f, 0.005f) && close(turnRate(kRules, Stance::Standing, -full, 0), 3.7747f, 0.005f), "turning");
	check(close(turnRate(kRules, Stance::Crouching, full, 0), -3.7747f * 0.75f, 0.005f) && close(turnRate(kRules, Stance::Prone, full, 0), -3.7747f / 2, 0.005f), "turning by stance");
	check(close(turnRate(kRules, Stance::Standing, full, full), -1.5137f, 0.06f) && close(turnRate(kRules, Stance::Standing, 71.0f / 103, 1), -0.6322f), "turning while running");
	check(close(turnRate(kRules, Stance::Standing, 71.0f / 103, 0.5f), -0.6842f) && close(turnRate(kRules, Stance::Prone, 71.0f / 103, 1), -0.3161f), "turning while going slowly, and prone");
	check(close(turnRate(kRules, Stance::Crouching, 71.0f / 103, 1), -0.6322f), "the same crouching");
	check(close(turnRate(kRules, Stance::Crouching, 71.0f / 103, 0.5f), -0.5132f) && close(turnRate(kRules, Stance::Crouching, 102.0f / 103, 0.5f), -1.7853f),
		  "going slowly crouching, by crouching's share of the still rate");
	Rules capped = kRules;
	capped.stillMost = 1;
	check(close(turnRate(capped, Stance::Crouching, 1, 0), -1) && close(turnRate(capped, Stance::Standing, 1, 0), -4.0f / 3) &&
			  turnRate(capped, Stance::Crouching, 0.3f, 0) == turnRate(kRules, Stance::Crouching, 0.3f, 0),
		  "a cap on turning in place, by stance");
	check(close(turnRate(kRules, Stance::Standing, 35.5f / 103, 1), -(0.2492f + (0.3481f - 0.2492f) * 3.5f / 13)), "between points");
	check(close(turnRate(kRules, Stance::Standing, 71.0f / 103, 0.25f), -(1.0680f + 0.6842f) / 2, 0.002f) && close(turnRate(kRules, Stance::Standing, 71.0f / 103, 0.75f), -(0.6322f + 0.6842f) / 2), "between speeds");
	check(close(turnRate(kRules, Stance::Prone, 71.0f / 103, 0.5f), -0.3421f) && close(turnRate(kRules, Stance::Standing, 1, 1), -1.5137f), "prone and going slowly, and a stick past its end");
	check(turnRate(kRules, Stance::Standing, 0, 1) == 0 && turnRate(kRules, Stance::Standing, 0, 0) == 0, "not turning");
}

void testWalk() {
	const Ground ground(std::vector{plane(0)});
	State state = start(ground, {0, 3, 0}, kAlongX);
	check(state.player.grounded && close(state.player.position[1], 0), "starts on the ground");
	step(ground, kRules, state, kForward);
	// From rest: 5 r + 500 / r.
	check(close(state.player.velocity[1], -(5 * 64.369f + 500 / 64.369f) / 60, 0.01f), "the first gain");
	const float v = state.player.velocity[1], r = 64.369f + v;
	step(ground, kRules, state, kForward);
	check(close(state.player.velocity[1], v - (5 * r + 1000 / r) / 60, 0.01f), "the gain when going");
	steps(ground, state, kForward, 58);
	check(close(state.player.velocity[1], -64.369f, 0.01f) && state.player.velocity[0] == 0 && state.tick == 60, "top speed");
	check(state.player.position[0] > 40 && close(state.player.position[2], 0, 0.01f), "forward is along x");
	// Turned round: only 5 r while it still goes the old way.
	step(ground, kRules, state, {.stickY = 255});
	check(close(state.player.velocity[1], -64.369f + 5 * (64.369f + 36.641f) / 60, 0.01f), "braking");
	step(ground, kRules, state, {});
	check(state.player.velocity == std::array<float, 2>{}, "stops at once");
	const Vector there = state.player.position;
	steps(ground, state, {}, 10);
	check(state.player.position == there, "stays");

	state = start(ground, {0, 0, 0}, 0);
	steps(ground, state, {.stickX = 255, .strafe = true}, 60);
	check(close(state.player.position[2], 0, 0.01f) && state.player.position[0] < -40 && state.player.yaw == 0, "right of +z is -x, without turning");
	state = start(ground, {0, 0, 0}, 0);
	step(ground, kRules, state, {.stickX = 255});
	check(close(state.player.yaw, 6.2831853f - 3.7747f / 60, 0.001f) && state.player.position[0] == 0, "turns right, on the spot");
	step(ground, kRules, state, {.stickX = 0});
	check(close(std::remainder(state.player.yaw, 6.2831853f), 0, 0.001f) && state.player.yaw >= 0, "and left");
	state = start(ground, {0, 0, 0}, 0);
	step(ground, kRules, state, {.stickX = 255, .stickY = 0, .strafe = true});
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
			step(ground, kRules, state, stick(angle));
		}
		return state.player.backing;
	};
	check(!backing({34}) && backing({37}) && backing({146 - 3}) && !backing({146}), "backing starts");
	check(backing({37, 12}) && !backing({37, 8}) && !backing({37, 8, 12}) && !backing({37, -45, 12}), "backing ends");
	State rest = start(ground, {0, 0, 0}, 0);
	step(ground, kRules, rest, stick(50));
	step(ground, kRules, rest, {});
	step(ground, kRules, rest, stick(30));
	check(rest.player.backing, "backing lasts through a rest");

	// The velocity aside, in the step in which it starts and the next: what it would be, times a part.
	State state = start(ground, {0, 0, 0}, 0);
	const Input equal{.stickX = 255, .stickY = 255, .strafe = true};
	step(ground, kRules, state, equal);
	check(close(state.player.velocity[0] / state.player.velocity[1], 1 - 28.0f / 65 * 10 / 55), "starts to back");
	const std::array<float, 2> v = state.player.velocity, e{36.0624f - v[0], 36.0624f - v[1]};
	const float much = std::hypot(e[0], e[1]), alike = (v[0] + v[1]) / std::hypot(v[0], v[1]) / std::sqrt(2.0f);
	const float gain = (5 * much + 1000 / much * (1 + alike) / 2) / 60;
	step(ground, kRules, state, equal);
	check(close(state.player.velocity[0], (v[0] + e[0] / much * gain) * (1 - 28.0f / 65 * 35 / 80)) && close(state.player.velocity[1], v[1] + e[1] / much * gain), "goes on backing");
	state = start(ground, {0, 0, 0}, 0);
	steps(ground, state, stick(20), 90);
	check(close(state.player.velocity[0], wanted(kRules, state.player, stick(20))[0]), "stepping aside and a little back");

	const auto across = [&](std::initializer_list<float> angles) {
		State prone = start(ground, {0, 0, 0}, 0, Stance::Prone);
		for (const float angle : angles) {
			step(ground, kRules, prone, stick(angle));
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
	step(ground, kRules, state, {.stance = true});
	check(state.player.stance == Stance::Standing && state.player.next == Stance::Crouching && close(state.player.change, 0.797f), "a change begins");
	steps(ground, state, {.stance = true}, 60);
	check(state.player.stance == Stance::Crouching && state.player.change == 0, "held, it changes once");
	step(ground, kRules, state, {});
	step(ground, kRules, state, {.stance = true});
	steps(ground, state, {}, 30);
	step(ground, kRules, state, {.stance = true});
	check(state.player.next == Stance::Prone && close(state.player.change, 0.820f - 31.0f / 60), "not changed while changing");
	steps(ground, state, {}, 60);
	check(state.player.stance == Stance::Prone, "prone");
	step(ground, kRules, state, kForward);
	check(close(state.player.velocity[1], -11 * 102.0f / 103), "crawling is at once");
	step(ground, kRules, state, {});
	step(ground, kRules, state, {.stance = true});
	check(close(state.player.change, 0.918f), "and getting up");
	step(ground, kRules, state, kForward);
	check(state.player.velocity == std::array<float, 2>{}, "does not go while changing");
	steps(ground, state, {}, 60);
	check(state.player.stance == Stance::Standing, "up again");
	state.player.grounded = false;
	step(ground, kRules, state, {.stance = true});
	check(state.player.change == 0, "not in the air");
}

void testLook() {
	const Ground ground(std::vector{plane(0)});
	State state = start(ground, {0, 0, 0}, 0);
	check(close(state.player.pitch, rules::kPitchRest), "pitch at rest");
	step(ground, kRules, state, {.stickY = 0, .freeLook = true});
	check(state.player.freeLook && close(state.player.pitch, rules::kPitchRest + 102.0f / 103 / 60 * 60 * 0.0174533f) && state.player.velocity == std::array<float, 2>{}, "looks up and does not go");
	steps(ground, state, {.stickY = 0, .freeLook = true}, 200);
	check(close(state.player.pitch, rules::kPitchHigh), "up to a limit");
	steps(ground, state, {.stickY = 255}, 400);
	check(close(state.player.pitch, rules::kPitchLow), "down to a limit");
	step(ground, kRules, state, {.freeLook = true});
	check(!state.player.freeLook && close(state.player.pitch, rules::kPitchRest), "back");
}

void testTwoSticks() {
	const Ground ground(std::vector{plane(0)});
	constexpr float kDegree = 0.0174533f;
	State state = start(ground, {0, 0, 0}, 0);
	step(ground, kRules, state, {.twoSticks = true, .lookX = -3000, .lookY = 1000});
	check(close(state.player.yaw, 30 * kDegree) && close(state.player.pitch, rules::kPitchRest + 10 * kDegree) && state.player.velocity == std::array<float, 2>{}, "looks at once, to the left and up");
	step(ground, kRules, state, {.twoSticks = true, .lookX = 4000});
	check(close(state.player.yaw, 350 * kDegree), "and to the right");
	steps(ground, state, {.twoSticks = true, .lookY = INT16_MAX}, 2);
	check(close(state.player.pitch, rules::kPitchHigh), "up to a limit");
	steps(ground, state, {.twoSticks = true, .lookY = INT16_MIN}, 2);
	check(close(state.player.pitch, rules::kPitchLow), "down to a limit");

	// The stick goes as with the button for it on a PSP, and does not turn.
	State two = start(ground, {0, 0, 0}, 1), one = two;
	steps(ground, two, {.stickX = 216, .stickY = 20, .twoSticks = true}, 60);
	steps(ground, one, {.stickX = 216, .stickY = 20, .strafe = true}, 60);
	check(two.player.position == one.player.position && two.player.yaw == one.player.yaw && two.player.position != Vector{}, "goes both ways as a PSP's does");
	// Both at once, whatever was looked around with before.
	two.player.freeLook = true;
	const Vector before = two.player.position;
	steps(ground, two, {.stickY = 0, .twoSticks = true, .lookX = 100, .lookY = 50}, 30);
	check(two.player.position != before && close(two.player.yaw, 1 - 30 * kDegree) && close(two.player.pitch, rules::kPitchRest + 15 * kDegree), "goes and looks");
	step(ground, kRules, two, {.freeLook = true, .twoSticks = true});
	check(two.player.freeLook && close(two.player.pitch, rules::kPitchRest + 15 * kDegree), "the button to look around is not needed");

	two.player.acting = Act::Use;
	const Player still = two.player;
	step(ground, kRules, two, {.stickX = 0, .twoSticks = true, .lookX = 500, .lookY = 500});
	check(two.player.yaw == still.yaw && two.player.pitch == still.pitch && two.player.position == still.position, "not while something is done by hand");
	two.player.acting = Act::None;
	two.player.binoculars = true;
	two.player.velocity = {};
	const Vector there = two.player.position;
	step(ground, kRules, two, {.stickX = 0, .stickY = 0, .twoSticks = true, .lookX = 500});
	check(two.player.position == there && two.player.yaw != still.yaw, "with binoculars they only look");
	{
		Input in, out;
		in.zoomIn = out.zoomOut = true;
		const auto press = [&](const Input &what, int times) {
			for (int i = 0; i < times; ++i) {
				step(ground, kRules, two, what);
				step(ground, kRules, two, what);
				step(ground, kRules, two, {});
			}
			return two.player.zoom;
		};
		check(press(in, 1) == 1 && press(in, 9) == rules::kZooms.size() - 1 && press(out, 1) == 2 && press(out, 9) == 0, "they zoom by steps");
		press(in, 2);
		State away = two;
		away.player.binoculars = false;
		step(ground, kRules, away, in);
		check(away.player.zoom == 0, "and not when they are away");
	}

	// Through a scope.
	for (const auto &[times, lock] : {std::pair{1.5f, false}, {3.0f, false}, {3.0f, true}}) {
		State scoped = start(ground, {0, 0, 0}, 0, Stance::Crouching);
		scoped.player.scope = 2;
		scoped.player.nearer = times;
		const Player first = scoped.player;
		for (int i = 0; i < 60; ++i) {
			step(ground, kRules, scoped, {.stickX = 255, .lock = lock});
		}
		check(close(std::remainder(scoped.player.yaw - first.yaw, 6.2831853f), -70.4f * kDegree / times * (lock ? 0.2f : 1), 0.012f) && scoped.player.position[0] == first.position[0] && scoped.player.position[2] == first.position[2], "turns slower the nearer it is, and goes nowhere: " + std::to_string(std::remainder(scoped.player.yaw - first.yaw, 6.2831853f) / kDegree) + " " + std::to_string(scoped.player.position[0]) + " " + std::to_string(scoped.player.position[2]));
		for (int i = 0; i < 60; ++i) {
			step(ground, kRules, scoped, {.stickY = 0, .lock = lock});
		}
		check(close(scoped.player.pitch - first.pitch, 26 * kDegree / times * (lock ? 0.2f : 1), 0.005f), "looks up slower too: " + std::to_string((scoped.player.pitch - first.pitch) / kDegree));
		const Player prior = scoped.player;
		step(ground, kRules, scoped, {.stickX = 0, .stickY = 0, .lock = lock, .twoSticks = true, .lookX = 500, .lookY = 500});
		check(close(std::remainder(scoped.player.yaw - prior.yaw, 6.2831853f), -5 * kDegree * (lock ? 0.2f : 1)) && close(scoped.player.pitch - prior.pitch, 5 * kDegree * (lock ? 0.2f : 1)) && scoped.player.position[0] == prior.position[0], "and by the other stick as it says");
	}
	{
		State first = start(ground, {0, 0, 0}, 0);
		first.player.scope = 1;
		first.player.nearer = rules::kFirstStep;
		for (int i = 0; i < 30; ++i) {
			step(ground, kRules, first, {.stickY = 0});
		}
		check(first.player.position[2] > 5, "by the first step one goes as usual");
	}

	// With one stick, what is new counts for nothing.
	State plain = start(ground, {0, 0, 0}, 0), same = plain;
	steps(ground, plain, {.stickX = 220, .stickY = 10}, 30);
	steps(ground, same, {.stickX = 220, .stickY = 10, .lookX = 900, .lookY = -900}, 30);
	check(plain == same, "one stick as before");
}

void testGround() {
	// Straight up a slope, the way along x is slower by the square of how much its normal is up.
	const float slope = 0.5f, ny = 1 / std::sqrt(1 + slope * slope);
	const Ground hill(std::vector{plane(0, slope)});
	const auto moved = [&](float yaw, const Ground &ground) {
		State state = start(ground, {0, 10, 0}, yaw);
		state.player.velocity = {0, -60};
		const Vector before = state.player.position;
		step(ground, kRules, state, kForward);
		return Vector{state.player.position[0] - before[0], state.player.position[1] - before[1], state.player.position[2] - before[2]};
	};
	const float speed = moved(0, Ground(std::vector{plane(0)}))[2];
	const Vector uphill = moved(kAlongX, hill), downhill = moved(-kAlongX, hill), level = moved(0, hill);
	check(close(uphill[0], speed * ny, 0.01f) && close(uphill[1], uphill[0] * slope), "up a slope");
	check(close(downhill[0], -speed * ny) && close(downhill[1], downhill[0] * slope), "down a slope");
	check(close(level[2], speed) && close(level[1], 0), "across a slope");

	// In water, deeper and deeper.
	for (const auto &[depth, part] : {std::pair{2.0f, 0.9f}, std::pair{6.0f, 0.7f}, std::pair{40.0f, 0.3f}}) {
		const Ground pond(std::vector{plane(0), plane(depth, 0, kBig, rules::kWater)});
		State wet = start(pond, {0, 0, 0}, 0);
		steps(pond, wet, kForward, 120);
		check(close(wet.player.velocity[1], -65 * 102.0f / 103 * part, 0.01f) && close(wet.player.position[1], 0), "in water");
	}

	// What slows going up tilts by a right angle a second: from the flat to a ramp, as the game's speed did. Then it stays.
	for (const auto &[steep, top] : {std::pair{0.9f, 52.139f}, std::pair{0.78f, 39.162f}}) {
		const Ground slow(std::vector{plane(0), ramp(60, slopeOf(steep))});
		State climber = start(slow, {0, 0, 0}, kAlongX);
		for (int i = 0; i < 200 && climber.player.tilt[1] == 1; ++i) {
			step(slow, kRules, climber, kForward);
		}
		steps(slow, climber, kForward, 9);
		check(close(std::acos(climber.player.tilt[1]), 10 * 1.5707963f / 60, 0.002f), "tilts");
		check(close(climber.player.velocity[1], -65 * 102.0f / 103 * climber.player.tilt[1] * climber.player.tilt[1], 0.01f), "speed by the tilt");
		steps(slow, climber, kForward, 90);
		check(close(climber.player.velocity[1], -top, 0.01f), "up a ramp");
		// The part of it that goes up counts: 50 degrees from straight up.
		climber.player.yaw = kAlongX - 50 / 57.29578f;
		steps(slow, climber, kForward, 30);
		check(steep != 0.9f || close(climber.player.velocity[1], -59.316f, 0.01f), "up a ramp at an angle");
		climber.player.yaw = -kAlongX;
		steps(slow, climber, kForward, 10);
		check(close(climber.player.velocity[1], -65 * 102.0f / 103, 0.01f), "not down it");
	}

	// The limit of what can be stood on.
	for (const auto &[steep, stays] : {std::pair{0.7666f, true}, std::pair{0.7648f, false}}) {
		const Ground side(std::vector{plane(0, std::sqrt(1 - steep * steep) / steep)});
		State state = start(side, {0, 6 * (1 / steep - 1), 0}, 0);
		const Vector before = state.player.position;
		steps(side, state, {}, 30);
		check((state.player.position == before) == stays && (stays || (state.player.position[0] < -0.5f && state.player.grounded)), "how steep is too steep");
		steps(side, state, {}, 400);
		check(stays || state.player.slide > 20, "faster and faster");
	}
	{
		// How fast, and what the stick still does: across all of it, down along the slope, up less and less.
		const Ground side(std::vector{plane(0, slopeOf(0.75f))});
		const auto after = [&](const Input &input, int count) {
			State slider = start(side, {0, 2, 0}, kAlongX);
			steps(side, slider, input, count);
			const Vector from = slider.player.position;
			step(side, kRules, slider, input);
			return Vector{(slider.player.position[0] - from[0]) * 60, (slider.player.position[2] - from[2]) * 60, slider.player.slide};
		};
		const float gain = 235 * (std::sqrt(1 - 0.5625f) - 0.8f * 0.75f);
		const Vector still = after({}, 60);
		check(close(still[2], gain * 61 / 60, 0.02f) && close(still[0], -still[2] * 0.75f, 0.02f) && close(still[1], 0), "slides");
		const Vector across = after({.stickX = 255, .strafe = true}, 60);
		check(close(across[1], 65 * 102.0f / 103, 0.02f) && close(across[0], still[0], 0.05f), "across");
		const Vector down = after({.stickY = 255}, 60);
		check(close(down[0], still[0] - 37 * 102.0f / 103 * 0.75f, 0.02f), "down");
		const Vector against = after(kForward, 60);
		check(close(against[0], still[0] + 50 / (1 + still[2] - gain / 60) * 0.75f, 0.1f), "against it");
		const Ground smooth(std::vector{plane(0, slopeOf(0.66f))});
		State slider = start(smooth, {900, 3, 0}, 0);
		slider.player.position[1] = 900 * slopeOf(0.66f) + 6 * (1 / 0.66f - 1);
		slider.player.grounded = true;
		steps(smooth, slider, {}, 30);
		check(close(slider.player.slide, 235 * std::sqrt(1 - 0.66f * 0.66f) / 2, 0.1f), "without friction");
		steps(smooth, slider, {}, 60);
		check(slider.player.slide == rules::kSlide, "no faster than that");
		// Fireteam Bravo 1's has friction there too.
		Rules firstGame = rules::all();
		firstGame.frictionless = 0;
		State rough = start(smooth, {900, 3, 0}, 0);
		rough.player.position[1] = 900 * slopeOf(0.66f) + 6 * (1 / 0.66f - 1);
		rough.player.grounded = true;
		for (int i = 0; i < 30; ++i) {
			step(smooth, firstGame, rough, {});
		}
		check(close(rough.player.slide, 235 * (std::sqrt(1 - 0.66f * 0.66f) - 0.8f * 0.66f) / 2, 0.1f), "or with friction, as a game has it: " + std::to_string(rough.player.slide));
		// Fireteam Bravo 1's slides with the feet on the face's plane, even under what holds a body, where Fireteam Bravo 2's falls.
		firstGame.feetOnFace = true;
		const float m = 0.6f;
		const Ground steeper(std::vector{plane(0, slopeOf(m))});
		for (const bool first : {true, false}) {
			State on = start(steeper, {900, 3, 0}, 0);
			on.player.position[1] = 900 * slopeOf(m) + 6 * (1 / m - 1);
			on.player.grounded = true;
			std::vector<float> over;
			for (int i = 0; i < 30; ++i) {
				step(steeper, first ? firstGame : kRules, on, {});
				over.push_back(on.player.position[1] - on.player.position[0] * slopeOf(m));
			}
			if (first) {
				const bool onPlane = std::ranges::all_of(over, [](float o) { return std::abs(o) < 0.01f; });
				// Down it by the slide's speed times ny each step, as on what holds a body: no wall pushes it on.
				const float gone = 235 * (0.8f - 0.8f * m) / 3600 * m * (30 * 31 / 2);
				check(onPlane && on.player.grounded && close(900 - on.player.position[0], gone, 0.1f) && close(on.player.slide, 235 * (0.8f - 0.8f * m) / 2, 0.1f),
					  "the first game's feet on a face of 0.6: " + std::to_string(over.back()) + ", down " + std::to_string(900 - on.player.position[0]) + " of " + std::to_string(gone));
			} else {
				check(!on.player.grounded || over.back() > 1, "the second game's not");
			}
		}
	}
	{
		// Sliding, the speed and the slope that it is by stay as they are. Over, or fallen off, nothing is left of it.
		const Ground side(std::vector{plane(0), ramp(60, slopeOf(0.75f))});
		State slider = start(side, {0, 0, 0}, kAlongX);
		steps(side, slider, kForward, 70);
		check(slider.player.slide > 0 && slider.player.tilt[1] == 1 && close(slider.player.velocity[1], -65 * 102.0f / 103, 0.01f), "runs on while it slides");
		slider.player.position = {0, 0, 0};
		step(side, kRules, slider, {});
		check(slider.player.slide == 0, "no slide on the flat");
		slider.player.slide = 5;
		slider.player.position = {0, 50, 0};
		slider.player.grounded = false;
		step(side, kRules, slider, {});
		check(slider.player.slide == 0, "nor in the air");
		// Who is in a wall gets out.
		const Ground walled(std::vector{plane(0), wall(0, 0, 100)});
		State in = start(walled, {-1, 0, 0}, 0);
		steps(walled, in, kForward, 4);
		check(close(in.player.position[0], -6.3f, 0.01f), "out of a wall");
		// A floor far over the head is not got up on.
		const Ground storeys(std::vector{plane(0), plane(40)});
		State under = start(storeys, {0, 0, 0}, 0);
		steps(storeys, under, kForward, 10);
		check(under.player.position[1] == 0, "stays on its storey");
	}
	// At a ramp too steep to hold: along it, but not up.
	const Ground steep(std::vector{plane(0), ramp(50, 1.3f, 0, 100)});
	State state = start(steep, {0, 0, 0}, kAlongX);
	steps(steep, state, kForward, 180);
	check(state.player.position[1] < 1 && state.player.position[0] > 30 && state.player.position[0] < 60, "not up what is too steep");
	state = start(steep, {0, 0, 0}, kAlongX / 2);
	steps(steep, state, kForward, 180);
	check(state.player.position[1] < 1 && state.player.position[2] > 80, "along what is too steep");

	// Down a valley with a floor that falls away, held against its steep side: goes on, and stays on the floor.
	std::vector<CollisionPolygon> valley{plane(0, -0.05f)};
	valley.push_back(up({{{-kBig, 50, 20}, {kBig, -50, 20}, {kBig, 50, 90}, {-kBig, 150, 90}}, kPlain}));
	const Ground side(valley);
	state = start(side, {0, 1, 0}, kAlongX / 2);
	steps(side, state, kForward, 240);
	check(state.player.position[0] > 100 && state.player.grounded && state.player.position[2] < 25 && close(state.player.position[1], state.player.position[0] * -0.05f, 0.2f), "along a steep side, downhill");
	// Where two steep sides meet it ends, without shaking.
	valley.push_back(ramp(200, 1.7f, -20, 70));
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
			step(on, kRules, walker, kForward);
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
		narrow.push_back(up({{{-40, 0, -100}, {-2, 0, 300}, {-102, 130, 300}, {-140, 130, -100}}, kPlain}));
		const Ground corridor(narrow);
		const auto [most, high, slid] = farthest(corridor, start(corridor, {-18, 0, -90}, 0), 600);
		check(most < 1.6f && high < 2 && !slid, "where a wall and a steep side come together");
	}
	for (const float low : {1.0f, 3.0f, 5.0f, 6.0f}) {
		// A steep slab in the air.
		std::vector<CollisionPolygon> slab{plane(0)};
		slab.push_back(ramp(50, 0.9f, low, 100));
		const Ground hanging(slab);
		for (const float yaw : {kAlongX, kAlongX / 2}) {
			const float most = std::get<0>(farthest(hanging, start(hanging, {0, 0, 0}, yaw), 240));
			check(most < 3.5f, "at a slab at " + std::to_string(low));
		}
	}
	{
		// A path with a steep side over a drop.
		std::vector<CollisionPolygon> path{up({{{-20, 0, -kBig}, {20, 0, -kBig}, {20, 0, kBig}, {-20, 0, kBig}}, kPlain}), plane(-300), ramp(20, 1.3f, 0, 100)};
		const Ground cliff(path);
		const auto [most, high, slid] = farthest(cliff, start(cliff, {0, 0, 0}, kAlongX / 2), 300);
		State along = start(cliff, {0, 0, 0}, kAlongX / 2);
		steps(cliff, along, kForward, 300);
		check(most < 1.6f && high < 1 && !slid && along.player.position[2] > 150, "at a steep side over a drop");
	}

	// Steps that can be climbed and one that cannot.
	for (const float height : {1.0f, 4.0f, 5.0f}) {
		const Ground ground(ledge(50, height));
		state = start(ground, {0, 0, 0}, kAlongX);
		steps(ground, state, kForward, 120);
		check(close(state.player.position[1], height, 0.01f) && state.player.position[0] > 80, "up a step");
		state = start(ground, {100, height, 0}, -kAlongX);
		steps(ground, state, kForward, 120);
		check(close(state.player.position[1], 0, 0.01f) && state.player.position[0] < 30 && state.player.grounded, "down a step");
	}
	// The game's player rocks on the edge of a step of 6 and does not get up (docs/re/gameplay-collision.md).
	{
		const Ground ground(ledge(50, 6));
		state = start(ground, {0, 0, 0}, kAlongX);
		steps(ground, state, kForward, 120);
		check(state.player.position[1] < 5.5f && state.player.position[0] < 50, "not up a step of 6: " + std::to_string(state.player.position[1]));
	}
	for (const float height : {7.0f, 9.0f}) {
		const Ground ground(ledge(50, height));
		state = start(ground, {0, 0, 0}, kAlongX);
		steps(ground, state, kForward, 120);
		check(state.player.position[1] == 0 && state.player.position[0] < 45, "not up a high step");
	}
	const Ground high(ledge(50, 14));
	state = start(high, {0, 0, 0}, kAlongX);
	steps(high, state, kForward, 120);
	check(close(state.player.position[0], 50 - 6.3f, 0.02f) && state.player.position[1] == 0, "a wall stops at its distance");
	state = start(high, {0, 0, 0}, kAlongX / 2);
	steps(high, state, kForward, 180);
	check(close(state.player.position[0], 50 - 6.3f, 0.02f) && state.player.position[2] > 60, "along a wall");
	// Under 0.1 of a step left along the wall stops the player (re/gameplay-collision.md, "Along a wall").
	for (const auto &[degrees, along] : {std::pair{4.0f, false}, {-4.0f, false}, {8.0f, true}}) {
		state = start(high, {0, 0, 0}, kAlongX - degrees * std::numbers::pi_v<float> / 180);
		steps(high, state, kForward, 120);
		const float z = state.player.position[2];
		steps(high, state, kForward, 60);
		const float gone = std::abs(state.player.position[2] - z);
		check(close(state.player.position[0], 50 - 6.3f, 0.05f) && (along ? gone > 8 : gone == 0), "along a wall at " + std::to_string(degrees) + " degrees: " + std::to_string(gone));
	}
	{
		Rules firstGame = kRules;
		firstGame.wall = 6.2f;
		state = start(high, {0, 0, 0}, kAlongX);
		for (int i = 0; i < 120; ++i) {
			step(high, firstGame, state, kForward);
		}
		check(close(state.player.position[0], 50 - 6.2f, 0.02f), "a wall stops at the game's distance: " + std::to_string(state.player.position[0]));
	}
	// A wall that bends 5 degrees towards the player, as MOROCCO_CONVOY's at (4316.9, 4783): along the first part the step is
	// whole until the bend is within the look ahead, then shorter by the skin, and it stops 6.3 from the second part.
	{
		const float bend = 5 * std::numbers::pi_v<float> / 180, at = 60;
		const Vector u{-std::sin(bend), 0, std::cos(bend)};
		const auto upright = [](Vector a, Vector b) { return CollisionPolygon{{{a[0], 0, a[2]}, {b[0], 0, b[2]}, {b[0], 40, b[2]}, {a[0], 40, a[2]}}, kPlain}; };
		const Ground bent(std::vector{plane(0), upright({50, 0, -kBig}, {50, 0, at}), upright({50, 0, at}, {50 + u[0] * 300, 0, at + u[2] * 300})});
		state = start(bent, {0, 0, 0}, kAlongX - 8.8f * std::numbers::pi_v<float> / 180);
		std::vector<float> lengths;
		for (int i = 0; i < 600; ++i) {
			const Vector was = state.player.position;
			steps(bent, state, kForward, 1);
			lengths.push_back(std::hypot(state.player.position[0] - was[0], state.player.position[2] - was[2]));
		}
		const float whole = lengths[200];
		const auto near = [&](float length) { return std::ranges::count_if(lengths, [&](float l) { return close(l, length, 0.003f); }); };
		const Vector &p = state.player.position;
		const float fromBend = (p[0] - 50) * -std::cos(bend) + (p[2] - at) * -std::sin(bend);
		check(near(whole) > 100 && near(whole - 0.1f) > 50 && lengths.back() == 0, "along a bending wall, then shorter by the skin: " + std::to_string(near(whole)) + " and " + std::to_string(near(whole - 0.1f)));
		check(close(fromBend, 6.3f, 0.01f) && close(50 - p[0], 6.3f, 0.05f) && p[2] < at, "stops at the bend: " + std::to_string(fromBend) + ", " + std::to_string(50 - p[0]));
	}
	// Anyone's walk by slideAlong, at their own distance from walls: here 2.
	{
		const Ground ground(ledge(50, 14));
		Vector body{40, 0, 0};
		for (int i = 0; i < 30; ++i) {
			body = slideAlong(ground, body, {1, 0}, 2);
		}
		check(close(body[0], 48, 0.01f) && body[2] == 0, "slideAlong stops at its distance");
		const Vector before = body;
		body = slideAlong(ground, body, {1, 0.05f}, 2);
		check(body == before, "and goes no way along a wall that leaves under 0.1");
		body = slideAlong(ground, body, {1, 0.5f}, 2);
		check(close(body[0], 48, 0.01f) && close(body[2], 0.5f, 0.01f), "and along it with the rest: " + std::to_string(body[2]));
		// From behind a wall the body goes through it, and on in front of it.
		Vector back{51, 0, 0};
		for (int i = 0; i < 6; ++i) {
			back = slideAlong(ground, back, {-1, 0}, 2);
		}
		check(close(back[0], 45, 0.01f), "through a wall from behind, and not pushed by it: " + std::to_string(back[0]));
	}
	// The game's teammate at a wall, by probeWall: it stops at the last place whose probe did not reach the wall, from 4.9 to 4.9 and
	// a step times the cosine of its way to the wall's normal from it, and goes on with the part of the step along the wall.
	{
		const Ground ground(ledge(50, 14));
		const auto walk = [&](float from, float degrees, int steps) {
			const float a = degrees * std::numbers::pi_v<float> / 180;
			Vector body{from, 0, 0};
			std::array<float, 2> last{};
			for (int i = 0; i < steps; ++i) {
				last = probeWall(ground, body, {std::cos(a), std::sin(a)});
				body = {body[0] + last[0], 0, body[2] + last[1]};
			}
			return std::pair{body, last};
		};
		const auto [ahead, stopped] = walk(40, 0, 30);
		const auto [later, alsoStopped] = walk(40.5f, 0, 30);
		check(close(ahead[0], 45, 0.001f) && close(later[0], 44.5f, 0.001f) && stopped[0] == 0 && alsoStopped[0] == 0,
			  "head on it stops where its probe first meets the wall, 5 or 5.5 from it by where it began: " + std::to_string(ahead[0]) + ", " + std::to_string(later[0]));
		const auto [slanted, along] = walk(40, 45, 30);
		const float half = std::numbers::sqrt2_v<float> / 2;
		check(50 - slanted[0] >= 4.9f * half && 50 - slanted[0] < 5.9f * half && close(along[1], half, 0.001f) && along[0] == 0,
			  "at 45 degrees from 3.46 to 4.17 from it, going on along it: " + std::to_string(50 - slanted[0]));
		const auto [shallow, crept] = walk(40, 10, 30);
		check(close(crept[1], std::sin(10 * std::numbers::pi_v<float> / 180), 0.001f) && crept[0] == 0, "at 10 degrees only the sine of the step is left");
		check(probeWall(ground, {40, 0, 0}, {1, 0}) == std::array<float, 2>{1, 0} && probeWall(ground, {40, 0, 0}, {}) == std::array<float, 2>{}, "away from walls the step is whole");
		check(probeWall(ground, {46, 0, 0}, {-1, 0}) == std::array<float, 2>{-1, 0}, "and away from a wall");
		check(probeWall(ground, {52, 0, 0}, {-1, 0}) == std::array<float, 2>{-1, 0}, "and through one from behind");
		const Ground low(ledge(50, 5));
		check(probeWall(low, {46, 0, 0}, {1, 0}) == std::array<float, 2>{1, 0}, "what is under the probe does not stop it");
	}
	// Into a corner of two walls.
	std::vector<CollisionPolygon> room{plane(0), wall(50, 0, 40)};
	room.push_back({{{-kBig, 0, 30}, {-kBig, 40, 30}, {kBig, 40, 30}, {kBig, 0, 30}}, kPlain});
	const Ground corner(room);
	state = start(corner, {0, 0, 0}, kAlongX / 2);
	steps(corner, state, kForward, 240);
	check(close(state.player.position[0], 43.7f, 0.05f) && close(state.player.position[2], 23.7f, 0.05f), "into a corner");
}

void testFall() {
	const Ground ground(std::vector{plane(0)});
	State state;
	state.player.position = {0, 100, 0};
	step(ground, kRules, state, {});
	check(!state.player.grounded && close(state.player.fall, -235.0f / 60) && close(state.player.position[1], 100 - 235.0f / 3600), "falls");
	steps(ground, state, {}, 53);
	check(!state.player.grounded, "still falls");
	steps(ground, state, {}, 10);
	check(state.player.grounded && state.player.position[1] == 0 && state.player.fall == 0, "lands");
	check(std::abs(state.player.health - 0.31f) < 0.04f, "hurt by a fall of 100: " + std::to_string(state.player.health));
	for (const auto &[high, left] : {std::pair{30.0f, 1.0f}, {60.0f, 1.0f}, {80.0f, 0.64f}, {120.0f, 0.0f}, {300.0f, 0.0f}}) {
		state = {};
		state.player.position = {0, high, 0};
		steps(ground, state, {}, 200);
		check(state.player.grounded && std::abs(state.player.health - left) < 0.04f, "a fall of " + std::to_string(high) + ": " + std::to_string(state.player.health));
	}
	// Off a ledge, keeping the speed.
	const Ground high(ledge(50, 60));
	state = start(high, {100, 60, 0}, -kAlongX);
	steps(high, state, kForward, 66);
	check(!state.player.grounded && state.player.position[1] < 60 && state.player.velocity[1] < -60, "off a ledge");
	steps(high, state, {}, 60);
	check(state.player.grounded && close(state.player.position[1], 0) && state.player.position[0] < 45, "down from a ledge");
	// Fast enough to pass a floor in one step.
	state = {};
	state.player.position = {0, 5, 0};
	state.player.fall = -5000;
	step(ground, kRules, state, {});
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
			.lock = random() % 8 == 0, .stance = random() % 32 == 0, .freeLook = random() % 64 == 0,
			.twoSticks = random() % 2 == 0, .lookX = static_cast<std::int16_t>(random()), .lookY = static_cast<std::int16_t>(random())};
}

void testRepeats() {
	for (unsigned seed = 1; seed <= 8; ++seed) {
		const Ground ground(rough(seed));
		State a = start(ground, {0, 60, 0}, 0), b = a;
		std::mt19937 random(seed);
		const Origin origin{"disc", "level"};
		for (int i = 0; i < 1500; ++i) {
			const Input input = randomInput(random);
			step(ground, kRules, a, input);
			step(ground, kRules, b, input);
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

// Two floors, 0 and 100, and a hill that is all 40 high far away.
void testPeople() {
	using formats::Mission;
	using What = Mission::Slot::What;
	const Ground ground(std::vector{plane(0), plane(100)});
	formats::Regions regions;
	regions.maps = {{{-500, -50, -300}, {500, 200, 300}}};
	regions.regions = {{"one", 0, 0, {0, 0}, {9, 9}}, {"two", 64, 0, {10, 20}, {9, 9}}, {"one", 128, 0, {30, 40}, {9, 9}}};
	Mission mission;
	mission.kinds = {{11}, {21, 22}, {31}};
	mission.lineups = {{{0, {1, 0}}, {1, {2, 0}}}, {{2, {0, 3}}}};
	const std::vector<std::array<std::uint16_t, 2>> cells{{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 0}, {6, 0}, {7, 0}};
	const auto group = [&](const std::string &name, const Mission::Slot &slot) { return Mission::Group{name, cells, {slot, {What::Kind, 2, {1, 0}}, {}}, 10}; };
	mission.groups = {group("one", {What::Kind, 0, {2, 0}}), group("two", {What::Lineup, 0, {2, 0}}), group("two", {What::Lineup, 1, {1, 0}})};
	const auto people = [&](std::uint64_t seed) { return populate(mission, regions, ground, seed); };
	const auto count = [](const std::vector<Person> &all, std::uint32_t type) { return std::ranges::count(all, type, &Person::type); };

	mission.areas = {{{1, 0, 0}, {0}}};
	auto there = people(1);
	check(there.size() == 2 && there[0].type == 11 && there[0].name == formats::nameHash("one_Dyn_0") && there[1].name == formats::nameHash("one_Dyn_1"), "a group of a kind");
	check(!there.empty() && close(there[0].position[2], -300 + 405) && close(there[0].position[1], 0, 0.1f) && close(std::remainder(there[0].position[0] + 500 - 305, 10.0f), 0), "in the last region of its name, in the middle of a cell");
	check(there.size() == 2 && there[0].position != there[1].position, "each in a cell of their own");
	check(there.size() == 2 && close(std::remainder(there[0].yaw, 3.14159265f / 4), 0), "one of eight ways");
	mission.groups[0].height = 90;
	check(close(people(1)[0].position[1], 0, 0.1f), "on the highest floor below the group's height, though another is nearer above it");
	mission.groups[0].height = 99;
	check(close(people(1)[0].position[1], 100, 0.1f), "or a little above it");
	mission.groups[0].height = -20;
	check(close(people(1)[0].position[1], -20, 0.1f), "over no floor, as high as the group");
	mission.groups[0].height = 10;

	mission.areas = {{{1, 0, 0}, {1}}};
	there = people(1);
	check(there.size() == 6 && there[0].type == 11 && there[1].type > 20 && there[2].type > 20 && there[3].type == 11, "a line-up, twice");
	bool first = false, second = false, none = false, all = false;
	mission.areas = {{{1, 0, 0}, {2}}};
	for (std::uint64_t seed = 0; seed < 200; ++seed) {
		const auto some = people(seed);
		none |= some.empty();
		all |= some.size() == 3;
		check(some.size() <= 3 && count(some, 31) == static_cast<std::ptrdiff_t>(some.size()), "up to that many more");
	}
	check(none && all, "from none to all");
	mission.areas = {{{1, 0, 0}, {0, 1}}};
	for (std::uint64_t seed = 0; seed < 50; ++seed) {
		const auto some = people(seed);
		first |= some.size() == 2;
		second |= some.size() == 6;
		check(some == people(seed), "the same seed, the same people");
	}
	check(first && second, "one group of an area, either");
	bool one = false, two = false, single = false, other = false;
	mission.areas = {{{1, 0, 0}, {1}}};
	mission.tasks.resize(3);
	mission.objectives.resize(1);
	mission.objectives[0].sets = {{0, 1}};
	mission.objectives[0].amount = {1, 0};
	mission.singles = {{{0, 0, 0}, {1, 0, 2}}};
	for (std::uint64_t seed = 0; seed < 50; ++seed) {
		const auto some = people(seed);
		one |= count(some, 21) != 0;
		two |= count(some, 22) != 0;
		single |= count(some, 31) == 0;
		other |= count(some, 31) == 1;
		check(std::ranges::all_of(some, [](const Person &p) { return close(std::remainder(p.yaw, 3.14159265f / 4), 0) && std::abs(p.yaw) < 3.15f; }), "eight ways, for everyone");
	}
	check(one && two, "one type of a kind, any");
	check(single && other, "one of a set, any");
	mission.singles.clear();
	mission.areas = {{{1, 1, 5}, {0, 1}}};
	there = people(3);
	check(count(there, 31) == 1 && (there.size() == 3 || there.size() == 7), "another of them as the second slot says, and nobody for the third");
	// Where all have come from in the game: the third slot too.
	mission.groups[0].slots[2] = mission.groups[1].slots[2] = {What::Kind, 2, {1, 0}};
	mission.areas = {{{0, 0, 1}, {0, 1}}};
	check(people(3).size() == 1 && count(people(3), 31) == 1, "the third slot");

	mission.areas.clear();
	mission.objectives[0].sets = {{0, 1}, {2}};
	mission.objectives[0].amount = {2, 0};
	mission.singles = {{{0, 0, 1}, {1, 1, 1}}, {{2, 2, 2}}};
	there = people(5);
	check(there.size() == 2 && there[0].type > 20 && there[1].type == 31, "one of each set");
	check(there[1].side == sim::kEnemy, "an enemy");
	mission.groups[2].name = "gr_VIP_A01_Dyn";
	regions.regions.push_back({"gr_VIP_A01_Dyn", 64, 0, {10, 20}, {9, 9}});
	there = people(5);
	check(there.size() == 2 && there[1].side == (sim::kEnemy | 0x02000000) && there[0].side == sim::kEnemy, "the target of a VIP group also of team 25");
	mission.groups[2].name = "two";
	regions.regions.pop_back();
	mission.singles.clear();

	// Who patrols has a route.
	mission.areas = {{{1, 0, 0}, {0}}};
	mission.groups[0].name = "one";
	mission.groups[0].patrols = true;
	regions.routes = {{5, 0, {{-150, 105}, {-90, 105}}}, {6, 0, {{-195, 250}, {-100, 250}}}};
	const auto routes = [&](const formats::AiGrid &ways) {
		std::set<std::uint32_t> out;
		for (std::uint64_t seed = 0; seed < 40; ++seed) {
			for (const Person &person : populate(mission, regions, ground, seed, ways)) {
				out.insert(person.mind.route);
			}
		}
		return out;
	};
	formats::AiGrid ways;
	formats::AiGrid::Map squares;
	squares.low = {-500, -50, -300};
	squares.high = {500, 200, 300};
	squares.width = 100;
	squares.depth = 60;
	for (std::uint32_t z = 0; z < 60; ++z) {
		squares.rows.push_back({0, 100, 100 * z});
		for (std::uint32_t x = 0; x < 100; ++x) {
			squares.cells.push_back(1);
			squares.kinds.push_back(1);
		}
	}
	ways.maps = {squares};
	check(routes({}) == std::set<std::uint32_t>{kNobody}, "none without cells");
	check(routes(ways) == std::set<std::uint32_t>{0}, "the nearest");
	for (std::size_t x = 0; x < 100; ++x) {
		ways.maps[0].kinds[100 * 40 + x] = 13;
	}
	const std::set<std::uint32_t> behind = routes(ways);
	check(behind == std::set<std::uint32_t>{1} || behind == std::set<std::uint32_t>{kNobody}, "not where there is no straight way");
	mission.groups[0].routes = {5, 0, 6};
	check(routes({}) == std::set<std::uint32_t>{0, 1}, "any of those that are named");
	mission.groups[0].routes = {99, 0, 0};
	ways.maps = {squares};
	check(routes(ways) == std::set<std::uint32_t>{0}, "a name of none");
	mission.groups[0].patrols = false;
	check(routes(ways) == std::set<std::uint32_t>{kNobody}, "not those who do not");

	// Those with names of their own, after the two teams.
	mission.named.assign(4, {1, 1, "", {}, 0, kFriend});
	mission.named.push_back({500, 51, "there", {1, 2, 3}, 5, kEnemy});
	mission.named.push_back({600, 61, "", {-40, 99, 60}, 0, kFriend});
	regions.places = {{"there", 0, {70, 0, 80}, false}};
	there = people(1);
	check(there.size() >= 2 && there[there.size() - 2].name == 500 && there[there.size() - 2].type == 51 && there[there.size() - 2].position[0] == 70 && close(there[there.size() - 2].position[1], 0, 0.1f) && close(there[there.size() - 2].yaw, -3.14159f / 4), "at a place, and the way they look");
	check(there.back().side == (kFriend | 0x04000000) && there[there.size() - 2].side == kEnemy, "on their sides");
	check(there.back().name == 600 && there.back().position[2] == 60 && close(there.back().position[1], 100, 0.1f) && close(there.back().yaw, 3.14159f), "where it says");
	// A game whose teams are two (FTB1's): the third and fourth are others too.
	const std::size_t others = there.size();
	mission.team = {0, 1, 2};
	check(people(1).size() == others + 2, "after a team of two");
	mission.team = {};
	mission.named.clear();

	mission.groups[0].name = "nowhere";
	mission.areas = {{{1, 0, 0}, {0}}};
	check(people(1).empty(), "a group without a region");
	mission.groups[0].name = "one";
	mission.groups[0].cells.resize(1);
	check(people(1).size() == 1, "no more than there are cells");
	mission.groups[0].cells = cells;
	mission.kinds[0].clear();
	check(people(1).empty(), "a kind without types");
	mission.kinds[0] = {11};
	// Over nothing, as high as the group.
	const Ground empty(std::vector<CollisionPolygon>{});
	const auto afloat = standingPlace(mission.groups[0], {0, 0}, regions, empty);
	check(afloat && close((*afloat)[1], 10), "over nothing");
	// A cell right by a wall is no place to stand.
	std::vector<CollisionPolygon> walled{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	const float wx = (*afloat)[0] + 1, wz = (*afloat)[2];
	const std::array<Vector, 4> top{{{wx, 30, wz - 20}, {wx, 30, wz + 20}, {wx + 20, 30, wz + 20}, {wx + 20, 30, wz - 20}}};
	walled.push_back({{top[0], top[1], top[2], top[3]}, 12});
	for (std::size_t i = 0; i < 4; ++i) {
		const Vector &a = top[i], &b = top[(i + 1) % 4];
		walled.push_back({{a, b, {b[0], 0, b[2]}, {a[0], 0, a[2]}}, 12});
		walled.push_back({{{a[0], 0, a[2]}, {b[0], 0, b[2]}, b, a}, 12});
	}
	check(!standingPlace(mission.groups[0], {0, 0}, regions, Ground(walled)), "not right by a wall");
	walled.resize(1);
	const auto onFloor = standingPlace(mission.groups[0], {0, 0}, regions, Ground(walled));
	check(onFloor && close((*onFloor)[1], 0), "but on the floor without it");
	regions.regions.back().map = 7;
	check(people(1).empty(), "a map that is not there");
	// A great many.
	regions.regions.back().map = 0;
	mission.groups[0].slots[0].amount = {65535, 65535};
	mission.groups[0].cells.assign(5000, {0, 0});
	mission.areas.assign(3, {{1, 0, 0}, {0}});
	check(people(1).size() == kMostPeople, "no more than there can be");
}

void testNoteAwake() {
	State state;
	state.people.resize(3);
	state.people[1].asleep = false;
	state.people[2].woke = true;
	const Rules rules = rules::all();
	noteAwake(rules, state);
	check(!state.people[0].woke && state.people[1].woke && state.people[2].woke, "who is awake has been, and who has been stays so");
	state.people[1].asleep = true;
	noteAwake(rules, state);
	check(state.people[1].woke, "asleep again, they have been awake");

	// Fireteam Bravo 1's: from their second update, which comes as many frames after the first team command as they skip.
	Rules skipping = rules;
	skipping.skipsFrom = {1000, 1600, 2000};
	const auto wokeBy = [&](float away, std::uint64_t tick, std::uint64_t first) {
		State one;
		one.people.resize(1);
		one.people[0].asleep = false;
		one.people[0].position = {away, 0, 0};
		one.tick = tick;
		one.firstComm = first;
		noteAwake(skipping, one);
		return one.people[0].woke;
	};
	check(!wokeBy(0, 5, 0), "not before any team command");
	check(wokeBy(500, 10, 10) && wokeBy(1200, 11, 10) && !wokeBy(1200, 10, 10), "near at once, beyond 1000 a frame later");
	check(!wokeBy(2500, 12, 10) && wokeBy(2500, 13, 10), "beyond 2000 three frames later");
}

void testSave() {
	const Origin origin{"UCUS-00000", "LEVEL/FILE.ZDB", {1, 2, 3}, "mine"};
	State state;
	state.tick = 0x123456789ABCDEF0;
	state.player = {{1, 2, 3}, {4, 5}, 6, 0.7f, 0.8f, Stance::Crouching, Stance::Prone, 0.9f, true, 10, {0, 0.8f, 0.6f}, true, true, true, true, true, 1, true, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, true}, {11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, true}, true, Hands::Second, 12, 13, 14, true, {14, 15}, 16, 4, 3, Act::Charge, 17, 18, 19, true, true, true, 3, 2, true, Clip::Fall2, 21, Clip::Flinch1, 23, 24, {1, 2, 3, 4, 5, 6}, {7, 8, 9, 10, 11, 12}, 10, 11, 12.5f, 2, 1, 1.5f, 22, 23, {0.4f, {1, 2}, 3, true}};
	state.assist = Assist::Light;
	state.people = {{1, 2, {3, 4, 5}, 0.5f, 6, 0.5f, false, true, false, false, 12, Stance::Standing, {1, 2, 3, 4, 5, 6}, {7, 8, 9, 10, 11, 12}, Clip::Fall3, 14, Clip::Flinch2, 16, 17, 18, 19, 20, 2, {1, 2, 3}, {1, 2, 3, 4, 5, 6, {7, 8}, true, true, true, true, 6}, 0, {0.3f, {4, 5}, 6, true}}, {6, 7, {8, 9, 10}, -0.5f, 11, 1, false, false, false, false, 13, Stance::Standing, {}, {}, Clip::None, 0, Clip::None, 0, 0, 0, 0, 0, 0, {}, {}, 0, {}}};
	state.scripts.variables = {{1, 2}, {3, 4}};
	state.scripts.threads = {{0, 1, 2, 3, 0, 1, 5}};
	state.scripts.runs = 2;
	state.scripts.invalid = {9};
	state.done = 4;
	state.failure = Failure::Player;
	state.lost = 5;
	state.mateDown = 6;
	state.random = 0xFEDCBA9876543210;
	state.shots = {{{1, 2, 3}, {4, 5, 6}, 7, 8}};
	state.hidden = {5};
	state.thrown = {{1, {2, 3, 4}, {5, 6, 7}, 8, 9}};
	state.blasts = {{9, 10, 11}};
	state.charges = {{12, 13}};
	state.told = {{26, {1, 2, 3, 4}, 5, true}};
	state.saying = {{60, 61, 62, 63, true, {64, 65, 66}}};
	state.clouds = {{{27, 28, 29}, 30, 31, 32, false}};
	state.called = {2, 1.5f, {33, 34, 35}, 1, -2.5f, 3, {36, 37, 38}, false};
	state.timer = {40, 41, 2};
	state.scene = {42, 43, true};
	state.moving = {{44, 45, 46, 47, 48, 57}};
	state.fired = {{36, {37, 38, 39}}};
	state.satchels = {{21, {22, 23, 24}, 25}};
	state.mines = {{{26, 27, 28}, 29}};
	state.player.hands = Hands::Mine;
	state.handled = {14};
	state.switched = {{15, false}};
	state.turned = {{16, 17, 18, 19, 20}};
	state.fade = {58, 59, 60, true, true};
	state.placed = {{49, {50, 51, 52}, {53, 54, 55, 56}}};
	const auto bytes = save(state, origin);
	const auto back = load(bytes, origin);
	check(back && *back == state, back ? "saved and loaded" : back.error());

	// Every field is saved: changing one changes the bytes, and it comes back changed.
	const std::vector<std::function<void(State &)>> changes{
		[](State &s) { ++s.tick; }, [](State &s) { ++s.firstComm; }, [](State &s) { ++s.player.position[0]; }, [](State &s) { ++s.player.position[1]; }, [](State &s) { ++s.player.position[2]; },
		[](State &s) { ++s.player.velocity[0]; }, [](State &s) { ++s.player.velocity[1]; }, [](State &s) { ++s.player.fall; }, [](State &s) { ++s.player.home[0]; }, [](State &s) { ++s.player.home[1]; }, [](State &s) { ++s.player.home[2]; }, [](State &s) { ++s.player.homeYaw; }, [](State &s) { ++s.player.yaw; },
		[](State &s) { ++s.player.pitch; }, [](State &s) { s.player.stance = Stance::Standing; }, [](State &s) { s.player.next = Stance::Standing; },
		[](State &s) { ++s.player.change; }, [](State &s) { s.player.grounded = false; }, [](State &s) { ++s.player.slide; }, [](State &s) { ++s.player.tilt[0]; }, [](State &s) { ++s.player.tilt[1]; }, [](State &s) { ++s.player.tilt[2]; },
		[](State &s) { s.player.backing = false; }, [](State &s) { s.player.across = false; },
		[](State &s) { s.player.freeLook = false; },
		[](State &s) { s.player.heldStance = false; }, [](State &s) { s.player.heldFreeLook = false; },
		[](State &s) { s.people.pop_back(); }, [](State &s) { s.people.clear(); }, [](State &s) { s.people.push_back({}); }, [](State &s) { ++s.people[1].name; }, [](State &s) { ++s.people[1].type; },
		[](State &s) { ++s.people[0].position[0]; }, [](State &s) { ++s.people[0].position[1]; }, [](State &s) { ++s.people[0].position[2]; }, [](State &s) { ++s.people[1].yaw; },
		[](State &s) { ++s.people[0].group; }, [](State &s) { ++s.people[0].health; }, [](State &s) { s.people[0].asleep = true; }, [](State &s) { s.people[1].woke = !s.people[1].woke; }, [](State &s) { s.people[1].restrained = true; }, [](State &s) { s.people[1].surrendered = true; }, [](State &s) { ++s.people[1].side; }, [](State &s) { ++s.player.health; },
		[](State &s) { ++s.scripts.variables[3]; }, [](State &s) { s.scripts.threads[0].at = 7; }, [](State &s) { ++s.scripts.random; }, [](State &s) { ++s.done; }, [](State &s) { s.failure = Failure::Objective; }, [](State &s) { ++s.lost; }, [](State &s) { ++s.mateDown; },
		[](State &s) { ++s.player.gun.rounds; }, [](State &s) { ++s.player.gun.reserve; }, [](State &s) { ++s.player.gun.cone; }, [](State &s) { ++s.player.gun.settle; },
		[](State &s) { ++s.player.gun.wait; }, [](State &s) { ++s.player.gun.ready; }, [](State &s) { ++s.player.gun.reload; }, [](State &s) { ++s.player.gun.reloadHeld; },
		[](State &s) { ++s.player.gun.modeHeld; }, [](State &s) { ++s.player.gun.mode; }, [](State &s) { ++s.player.gun.burst; }, [](State &s) { s.player.gun.heldFire = false; }, [](State &s) { ++s.player.other.rounds; }, [](State &s) { ++s.player.other.reserve; }, [](State &s) { ++s.player.other.cone; }, [](State &s) { ++s.player.other.mode; }, [](State &s) { s.player.other.heldFire = false; },
		[](State &s) { s.player.second = false; }, [](State &s) { s.player.hands = Hands::OtherGrenade; }, [](State &s) { ++s.player.swap; }, [](State &s) { ++s.player.throwing; }, [](State &s) { ++s.player.threw; }, [](State &s) { s.player.chosen = false; },
		[](State &s) { ++s.player.grenades[0]; }, [](State &s) { ++s.player.grenades[1]; }, [](State &s) { ++s.player.medkits; }, [](State &s) { s.player.burden = 0.5f; }, [](State &s) { ++s.player.parts[5]; }, [](State &s) { ++s.player.armour[0]; },
		[](State &s) { s.thrown.clear(); }, [](State &s) { s.thrown.push_back({}); }, [](State &s) { ++s.thrown[0].sort; }, [](State &s) { ++s.thrown[0].position[1]; }, [](State &s) { ++s.thrown[0].velocity[2]; },
		[](State &s) { ++s.thrown[0].left; }, [](State &s) { ++s.thrown[0].item; }, [](State &s) { s.blasts.clear(); }, [](State &s) { ++s.blasts[0][2]; }, [](State &s) { s.player.acting = Act::Photo; }, [](State &s) { ++s.player.actingOn; }, [](State &s) { ++s.player.actingLeft; }, [](State &s) { ++s.player.tapHeld; }, [](State &s) { s.player.heldCircle = false; }, [](State &s) { s.player.binoculars = false; },
		[](State &s) { ++s.player.rockets; }, [](State &s) { ++s.player.mines; }, [](State &s) { s.mines.clear(); }, [](State &s) { ++s.mines[0].at[0]; }, [](State &s) { ++s.mines[0].at[2]; }, [](State &s) { ++s.mines[0].yaw; }, [](State &s) { s.player.hands = Hands::First; }, [](State &s) { ++s.people[0].deployed; }, [](State &s) { s.player.hands = Hands::Launcher; }, [](State &s) { s.player.flinch = Clip::BlownBack; }, [](State &s) { ++s.player.flinched; }, [](State &s) { ++s.player.reels; }, [](State &s) { ++s.people[0].act; }, [](State &s) { ++s.people[0].acted; }, [](State &s) { ++s.people[1].acts; }, [](State &s) { ++s.people[0].blows; }, [](State &s) { ++s.people[0].slide; }, [](State &s) { --s.people[1].fall; }, [](State &s) { s.hidden.clear(); }, [](State &s) { ++s.hidden[0]; }, [](State &s) { s.charges.clear(); }, [](State &s) { s.player.satchel = false; }, [](State &s) { ++s.player.dazzle; }, [](State &s) { ++s.player.zoom; }, [](State &s) { s.player.heldZoom = false; }, [](State &s) { s.player.death = Clip::BlownBack; }, [](State &s) { ++s.player.dying; }, [](State &s) { s.people[0].death = Clip::BlownBack; }, [](State &s) { ++s.people[1].dying; }, [](State &s) { s.people[0].flinch = Clip::BlownBack; }, [](State &s) { ++s.people[0].flinched; }, [](State &s) { ++s.people[0].reels; }, [](State &s) { ++s.people[0].blown[0]; }, [](State &s) { ++s.people[0].blown[1]; }, [](State &s) { ++s.people[1].blown[2]; }, [](State &s) { s.satchels.clear(); }, [](State &s) { ++s.called.strikes; }, [](State &s) { ++s.called.held; }, [](State &s) { ++s.called.place[0]; }, [](State &s) { ++s.called.place[1]; }, [](State &s) { ++s.called.place[2]; }, [](State &s) { ++s.called.drops; }, [](State &s) { ++s.called.dropHeld; }, [](State &s) { ++s.called.dropping; }, [](State &s) { ++s.called.dropAt[1]; }, [](State &s) { s.called.supplying = true; }, [](State &s) { ++s.tally.shots; }, [](State &s) { ++s.tally.hits; }, [](State &s) { ++s.tally.kills; }, [](State &s) { ++s.tally.headShots; }, [](State &s) { ++s.tally.stealthKills; }, [](State &s) { ++s.tally.commands; }, [](State &s) { ++s.tally.cqbKills; }, [](State &s) { ++s.tally.stealthCqbKills; }, [](State &s) { ++s.tally.mateShots; }, [](State &s) { ++s.tally.mateHeadShots; }, [](State &s) { ++s.tally.innocentHits; }, [](State &s) { ++s.tally.captured; }, [](State &s) { ++s.tally.noticed; }, [](State &s) { ++s.tally.blastKills; }, [](State &s) { ++s.tally.torsoKills; }, [](State &s) { ++s.tally.mateTorsoKills; }, [](State &s) { ++s.timer.left; }, [](State &s) { ++s.scene.script; }, [](State &s) { ++s.scene.steps; }, [](State &s) { s.scene.ends = false; }, [](State &s) { s.moving.clear(); }, [](State &s) { ++s.moving[0].run; }, [](State &s) { ++s.moving[0].owner; }, [](State &s) { ++s.moving[0].object; }, [](State &s) { ++s.moving[0].motion; }, [](State &s) { ++s.moving[0].steps; }, [](State &s) { ++s.moving[0].node; }, [](State &s) { ++s.timer.whole; }, [](State &s) { ++s.timer.sort; }, [](State &s) { s.scripts.threads[0].who = 5; }, [](State &s) { s.fired.clear(); }, [](State &s) { ++s.fired[0].weapon; }, [](State &s) { ++s.fired[0].place[0]; }, [](State &s) { ++s.fired[0].place[1]; }, [](State &s) { ++s.fired[0].place[2]; }, [](State &s) { s.told.clear(); }, [](State &s) { s.clouds.clear(); }, [](State &s) { ++s.clouds[0].at[0]; }, [](State &s) { ++s.clouds[0].at[1]; }, [](State &s) { ++s.clouds[0].at[2]; }, [](State &s) { ++s.clouds[0].radius; }, [](State &s) { ++s.clouds[0].since; }, [](State &s) { ++s.clouds[0].left; }, [](State &s) { s.clouds[0].smoke = true; }, [](State &s) { ++s.told[0].text; }, [](State &s) { ++s.told[0].numbers[3]; }, [](State &s) { ++s.told[0].seconds; }, [](State &s) { s.told[0].top = false; }, [](State &s) { s.saying.clear(); }, [](State &s) { ++s.saying[0].sound; }, [](State &s) { ++s.saying[0].text; },
		[](State &s) { ++s.saying[0].shown; }, [](State &s) { ++s.saying[0].left; }, [](State &s) { s.saying[0].there = false; }, [](State &s) { ++s.saying[0].at[2]; }, [](State &s) { ++s.satchels[0].node; }, [](State &s) { ++s.satchels[0].at[0]; }, [](State &s) { ++s.satchels[0].at[1]; }, [](State &s) { ++s.satchels[0].at[2]; }, [](State &s) { ++s.satchels[0].left; }, [](State &s) { ++s.people[0].mind.plants; }, [](State &s) { ++s.people[0].mind.aside; }, [](State &s) { ++s.people[0].mind.walked[0]; }, [](State &s) { ++s.people[1].mind.walked[1]; }, [](State &s) { s.people[0].mind.hasWalked = true; }, [](State &s) { ++s.people[0].mind.stuck; }, [](State &s) { ++s.people[1].mind.sidestep; }, [](State &s) { ++s.people[0].mind.sideways; }, [](State &s) { ++s.people[1].mind.tries; }, [](State &s) { ++s.people[0].mind.fire; }, [](State &s) { ++s.people[1].mind.pinned; }, [](State &s) { ++s.people[0].mind.refuge[1]; }, [](State &s) { ++s.people[0].mind.planting; }, [](State &s) { s.people[0].mind.fled = !s.people[0].mind.fled; }, [](State &s) { ++s.people[0].mind.fired; }, [](State &s) { ++s.people[0].mind.opens; }, [](State &s) { ++s.people[1].mind.opening; }, [](State &s) { s.people[0].mind.roused = true; }, [](State &s) { ++s.people[0].noted; }, [](State &s) { s.player.notedDead = !s.player.notedDead; }, [](State &s) { s.people[0].mind.bid = Bid::Going; }, [](State &s) { ++s.people[0].mind.bidTo[0]; }, [](State &s) { ++s.people[1].mind.bidTo[1]; }, [](State &s) { ++s.people[0].mind.bidSpeed; }, [](State &s) { ++s.people[1].mind.bidBy; }, [](State &s) { s.people[0].mind.held = true; }, [](State &s) { s.scripts.threads[0].again = 1; }, [](State &s) { ++s.charges[0].task; }, [](State &s) { ++s.charges[0].left; }, [](State &s) { s.handled.push_back(1); }, [](State &s) { s.turned.clear(); }, [](State &s) { ++s.turned[0].node; }, [](State &s) { ++s.turned[0].angle; }, [](State &s) { ++s.turned[0].by; }, [](State &s) { ++s.turned[0].time; }, [](State &s) { ++s.turned[0].left; }, [](State &s) { ++s.fade.color; }, [](State &s) { ++s.fade.left; }, [](State &s) { ++s.fade.whole; }, [](State &s) { s.fade.comes = false; }, [](State &s) { s.fade.clears = false; }, [](State &s) { s.placed.clear(); }, [](State &s) { ++s.placed[0].node; }, [](State &s) { ++s.placed[0].at[0]; }, [](State &s) { ++s.placed[0].at[2]; }, [](State &s) { ++s.placed[0].turn[0]; }, [](State &s) { ++s.placed[0].turn[3]; }, [](State &s) { s.switched.clear(); }, [](State &s) { ++s.switched[0].node; }, [](State &s) { s.switched[0].shown = true; }, [](State &s) { ++s.handled[0]; }, [](State &s) { ++s.player.lockedOn; }, [](State &s) { ++s.player.lockTurn; }, [](State &s) { ++s.player.lockRate; }, [](State &s) { s.assist = Assist::Off; }, [](State &s) { ++s.player.scope; }, [](State &s) { ++s.player.heldScope; }, [](State &s) { ++s.player.nearer; }, [](State &s) { ++s.player.climb; }, [](State &s) { ++s.player.climbing; }, [](State &s) { ++s.player.concealment.shown; }, [](State &s) { ++s.player.concealment.mapped[1]; }, [](State &s) { ++s.player.concealment.feet; }, [](State &s) { s.player.concealment.known = false; }, [](State &s) { ++s.people[0].concealment.shown; }, [](State &s) { ++s.people[1].concealment.mapped[0]; }, [](State &s) { s.people[1].concealment.known = true; },
		[](State &s) { ++s.people[0].parts[0]; }, [](State &s) { ++s.people[0].parts[5]; }, [](State &s) { ++s.people[1].armour[0]; }, [](State &s) { ++s.people[0].armour[5]; },
		[](State &s) { ++s.people[0].mind.watched; }, [](State &s) { ++s.people[0].mind.unseen; }, [](State &s) { ++s.people[0].mind.wait; }, [](State &s) { ++s.people[0].mind.heading; }, [](State &s) { ++s.people[0].mind.startled; },
		[](State &s) { ++s.people[0].mind.plan; }, [](State &s) { ++s.people[0].mind.goal[0]; }, [](State &s) { ++s.people[0].mind.goal[1]; }, [](State &s) { s.people[0].mind.going = false; },
		[](State &s) { s.people[0].mind.turning = false; }, [](State &s) { s.people[0].mind.alarmed = false; }, [](State &s) { s.people[0].mind.fell = false; }, [](State &s) { ++s.people[1].mind.burst; }, [](State &s) { ++s.people[0].mind.route; }, [](State &s) { ++s.people[0].mind.point; },
		[](State &s) { ++s.people[0].mind.stop; }, [](State &s) { s.people[0].mind.back = !s.people[0].mind.back; }, [](State &s) { s.people[0].mind.placed = !s.people[0].mind.placed; }, [](State &s) { ++s.people[0].mind.place[0]; },
		[](State &s) { ++s.people[0].mind.place[1]; }, [](State &s) { ++s.people[0].mind.stay; }, [](State &s) { ++s.people[0].mind.ask; }, [](State &s) { s.people[0].mind.stays = !s.people[0].mind.stays; }, [](State &s) { s.people[0].mind.freely = !s.people[0].mind.freely; }, [](State &s) { s.people[0].mind.sent = !s.people[0].mind.sent; }, [](State &s) { ++s.people[0].mind.up; }, [](State &s) { ++s.people[0].mind.speed; }, [](State &s) { s.people[0].stance = Stance::Prone; }, [](State &s) { s.people[0].mind.counted = !s.people[0].mind.counted; },
		[](State &s) { ++s.random; }, [](State &s) { s.shots.clear(); }, [](State &s) { s.shots.push_back({}); }, [](State &s) { ++s.shots[0].from[2]; },
		[](State &s) { ++s.shots[0].to[0]; }, [](State &s) { ++s.shots[0].who; }, [](State &s) { ++s.shots[0].by; }};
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
	refused(bytes, "of disc UCUS-00000", "another disc", {"UCUS-11111", origin.level, origin.overrides, origin.sets});
	refused(bytes, "LEVEL/FILE.ZDB, not of", "another level", {origin.disc, "OTHER", origin.overrides, origin.sets});
	{
		const std::vector<std::uint32_t> one{1, 2, 3, 4, 5, 6, 7, 8}, two{1, 2, 3, 4, 5, 6, 7, 9}, most(8, 0xFFFFFFFF);
		const std::string file(64, 'a');
		const auto with = [&](std::span<const std::uint32_t> items, std::optional<std::uint64_t> seed = std::nullopt) { return Origin{"X", levelOf(file, seed, items)}; };
		check(levelOf(file, std::nullopt, {}) == file, "as the mission gives them it is the file alone");
		refused(save(state, with(one)), "not of", "saved with items, loaded without", with({}));
		refused(save(state, with({})), "not of", "saved without items, loaded with", with(one));
		refused(save(state, with(one)), "not of", "saved with other items", with(two));
		refused(save(state, with(one, 5)), "not of", "made up otherwise", with(one, 6));
		check(load(save(state, with(one)), with(one)) == state && load(save(state, with(most, ~0ull)), with(most, ~0ull)) == state, "with the same items");
	}
	refused(bytes, "saved with mine; now without overrides", "without the overrides", {origin.disc, origin.level});
	refused(bytes, "saved with mine; now with theirs", "other overrides", {origin.disc, origin.level, {4}, "theirs"});
	refused(bytes, "which have changed", "the same overrides, changed", {origin.disc, origin.level, {4}, origin.sets});
	refused(save(state, {origin.disc, origin.level}), "saved without overrides; now with mine", "overrides where there were none", origin);
	auto last = origin;
	last.overrides[31] = 1;
	refused(bytes, "which have changed", "the last byte counts", last);
	check(load(bytes, {origin.disc, origin.level, origin.overrides, "renamed"}) == state, "what they are called does not count");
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
	insane([](State &s) { s.people[0].flinch = static_cast<Clip>(kClips); }, "a clip that is none");
	insane([](State &s) { s.people[1].position[2] = 2e6f; }, "someone too far");
	insane([](State &s) { s.people.resize(kMostPeople + 1); }, "too many people");
	insane([](State &s) { s.scripts.random = 0; }, "scripts that cannot be");
	insane([](State &s) { s.player.nearer = 0; }, "a scope that brings nothing nearer");
	insane([](State &s) { s.player.scope = 0; }, "nearer without a scope");
	insane([](State &s) { s.player.scope = 200; }, "a step that no scope has");
	insane([](State &s) { s.player.climb = -1; }, "a view turned down by shots");
	State crowded = state;
	crowded.people.resize(kMostPeople);
	check(load(save(crowded, origin), origin) == crowded, "as many as there can be");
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
// The last of the player's, before their health and everything else.
	const std::size_t rest = 1 + 10 + 4 + 32 + 4 + 4 + 14 + 2 * 35 + 1 + 1 + 4 + 4 + 4 + 4 + 1 + 1 + 2 + 1 + 28 + 48 + 8 + 14 + 17 + 4 + 2 * (40 + 48 + 16 + 182 + 17 + 1 + 4) + 4 + script::write(state.scripts).size() + 4 + 9 + 8 + 4 + 32 + 8 + 4 + 33 + 4 + 12 + 4 + 8 + 4 + 20 + 39 + 32 + 9 + 9 + 4 + 20 + 4 + 16 + 4 + 25 + 4 + 25 + 4 + 29 + 4 + 20 + 4 + 5 + 4 + 4 + 4 + 4 + 16 + 16 + 1 + 1 + 4;
	bad[bad.size() - rest - 1] = std::byte{2};
	refused(sealed(bad), "damaged", "neither true nor false", origin);
	bad = inside;
	bad[8] = bad[9] = bad[10] = bad[11] = std::byte{0xFF};
	refused(sealed(bad), "damaged", "a name longer than anything", origin);
	// Scripts that are longer than everything.
	bad = inside;
	const std::size_t length = bad.size() - (4 + 32 + 4 + 4 + 14 + 9 + 8 + 4 + 32 + 8 + 4 + 33 + 4 + 12 + 4 + 8 + 4 + 20 + 39 + 32 + 9 + 9 + 4 + 20 + 4 + 16 + 4 + 25 + 4 + 25 + 4 + 29 + 4 + 20 + 4 + 5 + 4 + 4 + 4 + 4 + 16 + 16) - script::write(state.scripts).size() - 4;
	bad[length + 3] = std::byte{0xFF};
	refused(sealed(bad), "damaged", "scripts longer than anything", origin);
	bad = inside;
	bad[length] = static_cast<std::byte>(std::to_integer<int>(bad[length]) - 4);
	refused(sealed(bad), "damaged", "scripts that are shorter", origin);
	bad = inside;
	const std::size_t why = length + 4 + script::write(state.scripts).size() + 4;
	check(bad[why] == std::byte{1}, "where the failure is");
	bad[why] = std::byte{4};
	refused(sealed(bad), "damaged", "a failure that there is not", origin);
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

// The camera rises as the player moves crouched, by their speed, and not standing or as the stance changes.
void testCameraHeight() {
	Player player;
	player.stance = player.next = Stance::Crouching;
	check(cameraHeight(kRules, player) == 13.25f, "crouched and still");
	player.velocity = {0, -40.4f};
	check(std::abs(cameraHeight(kRules, player) - 18.79f) < 1e-4f, "running crouched, near the standing height");
	player.velocity = {0, -16.4f};
	check(std::abs(cameraHeight(kRules, player) - (16.77f + 17.48f) / 2) < 1e-3f, "between two of the measured speeds");
	player.velocity = {0, -90};
	check(cameraHeight(kRules, player) == 18.95f, "and no higher");
	player.change = 0.1f;
	player.next = Stance::Prone;
	check(cameraHeight(kRules, player) == eyeHeight(player), "as the stance changes, as the eye");
	Player standing;
	standing.velocity = {0, -40};
	check(cameraHeight(kRules, standing) == eyeHeight(standing), "standing, as the eye");
}

// A game whose eye comes nearer by stance, by the eye's height; and FTB2, nowhere nearer.
void testEyeNearer() {
	Player player;
	player.yaw = 0;
	player.pitch = rules::kPitchRest;
	check(viewOf(kRules, player, 13.25f) == eyeOf(player, 13.25f), "FTB2 is as its eye");
	Rules nearer = kRules;
	nearer.eyeNearer = {{8.91f, 5.23f}, {13.25f, 0.18f}, {19.76f, 0}};
	const auto behind = [&](float height) { return eyeOf(player, height)[2] - viewOf(nearer, player, height)[2]; };
	check(close(behind(13.25f), -0.18f) && close(behind(8.91f), -5.23f) && close(behind(19.76f), 0), "at each height, nearer by its own");
	check(close(behind((8.91f + 13.25f) / 2), -(5.23f + 0.18f) / 2) && close(behind(5), -5.23f) && close(behind(25), 0), "between, and beyond the ends");
	check(viewOf(nearer, player, 13.25f)[1] == eyeOf(player, 13.25f)[1], "and no higher or lower");
}

// Over nothing at all the player is put back where the mission began them, at once; over ground far below they fall.
// Who stands beside a desk 5 high stands on the face under them, the floor, not on its edge in the air (O38); the player's body rests on it.
void testStand() {
	const Ground desk(std::vector{plane(0, 0, 10 * kBig), plane(5)}), high(std::vector{plane(0, 0, 10 * kBig), plane(50)});
	check(desk.support(kBig + 3, 0, 60) && !desk.support(kBig + 3, 0, 60)->face, "the sphere rests on the desk's edge");
	check(desk.stand(kBig + 3, 0, 60) && close(desk.stand(kBig + 3, 0, 60)->feet, 0) && desk.stand(kBig + 3, 0, 60)->face, "beside a desk, on the floor");
	check(desk.stand(kBig - 1, 0, 60) && close(desk.stand(kBig - 1, 0, 60)->feet, 5), "on the desk");
	check(desk.stand(kBig + 0.5f, 0, 60) && close(desk.stand(kBig + 0.5f, 0, 60)->feet, 0), "half a unit beside it, on the floor");
	check(desk.stand(kBig - 0.5f, 0, 60) && close(desk.stand(kBig - 0.5f, 0, 60)->feet, 5), "half a unit over it, on its top");
	check(high.stand(kBig + 3, 0, 60) && close(high.stand(kBig + 3, 0, 60)->feet, 0), "beside what is higher than a step, on the floor");
	check(high.stand(kBig + 3, 0, 40) && close(high.stand(kBig + 3, 0, 40)->feet, 0), "and no higher than asked");
	const Ground none(std::vector{plane(50)});
	check(none.stand(kBig + 3, 0, 60) && close(none.stand(kBig + 3, 0, 60)->feet, 50 + std::sqrt(27.0f) - 6, 0.02f), "with no face under the point, the sphere on what is near");
	check(close(standingAt(desk, {kBig + 3, 5, 0})[1], 0), "put beside a desk at its height, as the teammate at its start: on the floor");
	check(close(standingAt(desk, {kBig - 1, 2, 0})[1], 5) && close(standingAt(none, {0, -40, 0})[1], -40), "on the desk; over nothing, where put");
	const State begun = start(desk, {kBig + 3, 10, 0}, 0);
	check(close(begun.player.position[1], 5 + std::sqrt(27.0f) - 6, 0.02f), "the player begun beside it rests on its edge, as their body does: " + std::to_string(begun.player.position[1]));
}

void testOverNothing() {
	const Ground floor(std::vector{plane(0)});
	State state = start(floor, {0, 0, 0}, 1.0f);
	check(state.player.home == Vector{0, 0, 0} && state.player.homeYaw == 1.0f, "where they began");
	state.player.position = {kBig + 50, 30, 0};
	state.player.yaw = 2;
	state.player.grounded = false;
	step(floor, kRules, state, Input{});
	check(state.player.position == Vector{0, 0, 0} && state.player.yaw == 1.0f && state.player.fall == 0, "over nothing, back at once");
	state.player.position = {0, 400, 0};
	state.player.grounded = false;
	step(floor, kRules, state, Input{});
	check(state.player.position[1] < 400 && state.player.position[1] > 300, "over ground, falling");
	// Over a face of 53 degrees, too steep to hold, with nothing else below: not put back, but down it to its foot, as the game slides
	// them (VILLA, -5.5 54.1 -298.8; re/gameplay-collision.md, "Rules").
	const Ground steep(std::vector{plane(0), ramp(kBig, slopeOf(0.601f), 0, 100)});
	State slope = start(steep, {0, 0, 0}, 1.0f);
	slope.player.position = {kBig + 50, 70, 0};
	slope.player.grounded = false;
	step(steep, kRules, slope, Input{});
	check(slope.player.position[0] > kBig, "over a face too steep to hold, not put back: " + std::to_string(slope.player.position[0]));
	for (int i = 0; i < 240; ++i) {
		step(steep, kRules, slope, Input{});
	}
	check(slope.player.grounded && close(slope.player.position[1], 0, 0.1f) && slope.player.position[0] > kBig - 10,
		  "down it to its foot: " + std::to_string(slope.player.position[0] - kBig) + " " + std::to_string(slope.player.position[1]));
}

// Anyone on a face too steep to stand on: up it they soon slide back, down and across it they gather speed downhill
// (gameplay-collision.md).
void testSlideDown() {
	const float ny = 0.7f;
	const Vector n{-std::sqrt(1 - ny * ny), ny, 0};  // rises along +x
	const float walk = 64.37f / 60;
	float slide = 0, x = 0, most = 0;
	const auto first = slideDown(slide, n, {walk, 0});
	x += first[0];
	for (int i = 1; i < 120; ++i) {
		x += slideDown(slide, n, {walk, 0})[0];
		most = std::max(most, x);
	}
	check(first[0] > 0 && first[0] < walk && most < 8 && x < 0 && slide > 0, "up a steep face, then back down it: " + std::to_string(x));
	slide = 0;
	const auto across = slideDown(slide, n, {0, walk});
	check(across[0] < 0 && close(across[1], walk, 0.01f), "across a steep face, drawn down it");
	slide = 0;
	for (int i = 0; i < 2000; ++i) {
		(void)slideDown(slide, n, {});
	}
	check(slide == rules::kSlide, "no faster than the fastest slide");
	// Fireteam Bravo 2's teammate has friction on every face: on one 0.6 up it gains 235 (0.8 - 0.8 * 0.6) a second each second.
	const float m = 0.6f;
	const Vector steeper{-std::sqrt(1 - m * m), m, 0};
	float player = 0, mate = 0;
	(void)slideDown(player, steeper, {});
	(void)slideDown(mate, steeper, {}, 0);
	check(close(player, rules::kGravity * 0.8f / 60, 0.001f) && close(mate, rules::kGravity * (0.8f - rules::kFriction * m) / 60, 0.001f), "the teammate's friction on every face");
}

int main() {
	testRules();
	testOverNothing();
	testCameraHeight();
	testEyeNearer();
	testSupport();
	testBeginMission();
	testStand();
	testWithout();
	testTurned();
	testClear();
	testStick();
	testTurn();
	testWalk();
	testWays();
	testStance();
	testLook();
	testTwoSticks();
	testGround();
	testFall();
	testSlideDown();
	testRepeats();
	testNoteAwake();
	testSave();
	testPeople();
	return failures == 0 ? 0 : 1;
}
