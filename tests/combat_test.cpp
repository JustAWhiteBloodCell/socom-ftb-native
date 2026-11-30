#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

#include "sim/combat.h"
#include "sim/rules.h"
#include "sim/save.h"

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

bool close(float a, float b, float by = 1e-3f) { return std::abs(a - b) < by; }

constexpr std::uint32_t kEnemy = 5, kVillager = 6;

formats::CollisionPolygon floorOf(float size) { return {{{-size, 0, -size}, {-size, 0, size}, {size, 0, size}, {size, 0, -size}}, 12}; }
// Upright, across x, facing lower z.
formats::CollisionPolygon wall(float z, float low, float high) { return {{{500, low, z}, {-500, low, z}, {-500, high, z}, {500, high, z}}, 12}; }

Ground flat(std::vector<formats::CollisionPolygon> more = {}) {
	more.push_back(floorOf(2000));
	return Ground(more);
}

formats::Firearm rifle() {
	formats::Firearm out;
	out.name = 1;
	out.damage = 2.5f;
	out.magazines = 10;
	out.rounds = 30;
	out.modes = formats::kSingle | formats::kBurst;
	out.interval = 0.074f;
	out.farthest = 800;
	out.effective = 450;
	out.lock = 400;
	out.settle = 0.2f;
	out.cones = {{{6, 14, 10, 0.6f}, {4, 10, 10, 0.6f}, {2, 5, 10, 0.6f}}};
	return out;
}

Arsenal makeArsenal() {
	Arsenal out;
	out.weapon = rifle();
	out.damage = 35;
	out.bodies[kEnemy] = {{7, 7, 7, 140, 7, 7}, {0, 0, 0, 14, 0, 0}, true};
	out.bodies[kVillager] = {{7, 7, 7, 140, 7, 7}, {0, 0, 0, 0, 0, 0}, false};
	return out;
}

// Someone straight ahead of a player who looks along +z, under the reticle.
State scene(const Ground &ground, const Arsenal &arsenal, float away, std::uint32_t type = kEnemy, float right = 3.99f) {
	State state = start(ground, {0, 1, 0}, 0, Stance::Crouching);
	Person person;
	person.type = type;
	person.position = {-right, 0, away};
	person.asleep = false;
	state.people = {person};
	arm(arsenal, state);
	return state;
}

Input press() {
	Input input;
	input.fire = true;
	return input;
}

// Steps in which shots fell.
std::vector<int> run(const Ground &ground, const Arsenal &arsenal, State &state, const Input &input, int steps) {
	std::vector<int> out;
	for (int i = 0; i < steps; ++i) {
		step(ground, arsenal, state, input);
		if (!state.shots.empty()) {
			out.push_back(i);
		}
	}
	return out;
}

void raise(const Ground &ground, const Arsenal &arsenal, State &state) {
	run(ground, arsenal, state, press(), 3);
	run(ground, arsenal, state, {}, 3);
}

void testFiring() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	State state = scene(ground, arsenal, 100);
	check(state.player.gun.rounds == 30 && state.player.gun.reserve == 270, "full");
	check(run(ground, arsenal, state, press(), 120).empty(), "lowered, a press only raises it");
	run(ground, arsenal, state, {}, 1);
	check(run(ground, arsenal, state, press(), 120) == std::vector<int>{0, 5, 10} && state.player.gun.rounds == 27, "a burst of three, 74 ms apart");
	run(ground, arsenal, state, {}, 1);
	check(run(ground, arsenal, state, press(), 2).size() == 1 && run(ground, arsenal, state, {}, 30).empty(), "let go of, it ends");
	// 5 s later it is still up, 6 s later not.
	run(ground, arsenal, state, {}, 270);
	check(run(ground, arsenal, state, press(), 1).size() == 1, "up after 5 s");
	run(ground, arsenal, state, {}, 360);
	check(run(ground, arsenal, state, press(), 30).empty(), "down after 6 s");

	arsenal.weapon->modes = formats::kSingle | formats::kAutomatic;
	state = scene(ground, arsenal, 100);
	raise(ground, arsenal, state);
	check(run(ground, arsenal, state, press(), 60).size() == 12, "automatic");
	arsenal.weapon->modes = formats::kSingle;
	state = scene(ground, arsenal, 100);
	raise(ground, arsenal, state);
	check(run(ground, arsenal, state, press(), 60).size() == 1, "single");

	state.player.health = 0;
	run(ground, arsenal, state, {}, 1);
	check(run(ground, arsenal, state, press(), 60).empty(), "the dead do not shoot");
	arsenal.weapon.reset();
	state = scene(ground, arsenal, 100);
	check(run(ground, arsenal, state, press(), 60).empty() && state.player.gun.rounds == 0, "nor those without a weapon");
}

void testModes() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	Input left;
	left.mode = true;
	State state = scene(ground, arsenal, 100);
	const auto tap = [&](int steps) {
		run(ground, arsenal, state, left, steps);
		const std::uint8_t held = state.player.gun.mode;
		run(ground, arsenal, state, {}, 1);
		return held;
	};
	check(state.player.gun.mode == formats::kBurst, "bursts first");
	check(tap(3) == formats::kBurst && state.player.gun.mode == formats::kSingle, "another when it is let go of");
	raise(ground, arsenal, state);
	check(run(ground, arsenal, state, press(), 60).size() == 1, "one at a time");
	tap(18);
	check(state.player.gun.mode == formats::kBurst, "0.3 s is a tap");
	tap(24);
	check(state.player.gun.mode == formats::kBurst, "0.4 s is not");
	run(ground, arsenal, state, left, 100);
	run(ground, arsenal, state, {}, 1);
	check(state.player.gun.mode == formats::kBurst, "nor is longer");
	const auto order = [&](std::uint8_t modes) {
		arsenal.weapon->modes = modes;
		state = scene(ground, arsenal, 100);
		std::vector<int> out{state.player.gun.mode};
		for (int i = 0; i < 3; ++i) {
			tap(2);
			out.push_back(state.player.gun.mode);
		}
		return out;
	};
	check(order(13) == std::vector<int>{8, 4, 1, 8}, "three");
	check(order(9) == std::vector<int>{8, 1, 8, 1}, "automatic and single");
	check(order(1) == std::vector<int>{1, 1, 1, 1}, "only one");
	check(order(3) == std::vector<int>{1, 1, 1, 1} && order(0) == std::vector<int>{1, 1, 1, 1}, "what is not known is left out");
}

void testReloading() {
	const Ground ground = flat();
	const Arsenal arsenal = makeArsenal();
	State state = scene(ground, arsenal, 100);
	raise(ground, arsenal, state);
	run(ground, arsenal, state, press(), 30);
	Input reload;
	reload.reload = true;
	run(ground, arsenal, state, reload, 16);
	check(state.player.gun.rounds == 27, "a short press does not reload");
	run(ground, arsenal, state, {}, 1);
	run(ground, arsenal, state, reload, 21);
	check(state.player.gun.rounds == 30 && state.player.gun.reserve == 267, "only what is missing is taken");
	check(run(ground, arsenal, state, press(), 60).empty(), "it takes a while");
	run(ground, arsenal, state, {}, 60);
	check(run(ground, arsenal, state, press(), 2).size() == 1, "and then it fires");
	// Held on, it reloads once.
	run(ground, arsenal, state, reload, 200);
	state.player.gun.rounds = 5;
	run(ground, arsenal, state, reload, 200);
	check(state.player.gun.rounds == 5, "once for each press");

	run(ground, arsenal, state, {}, 120);
	raise(ground, arsenal, state);
	state.player.gun.rounds = 1;
	state.player.gun.reserve = 270;
	run(ground, arsenal, state, press(), 1);
	run(ground, arsenal, state, {}, 1);
	check(state.player.gun.rounds == 30 && state.player.gun.reserve == 240, "by itself after the last");
	state.player.gun.rounds = 2;
	state.player.gun.reserve = 3;
	run(ground, arsenal, state, {}, 200);
	run(ground, arsenal, state, reload, 60);
	check(state.player.gun.rounds == 5 && state.player.gun.reserve == 0, "the last ones");
	run(ground, arsenal, state, {}, 200);
	std::size_t shots = 0;
	for (int i = 0; i < 20; ++i) {
		shots += run(ground, arsenal, state, press(), 20).size();
		run(ground, arsenal, state, {}, 5);
	}
	check(shots == 5 && state.player.gun.rounds == 0, "then there is nothing to shoot");
}

// docs/re/weapons.md: what single hits took off in the game.
void testHurting() {
	const Arsenal arsenal = makeArsenal();
	const Arsenal::Body &body = arsenal.bodies.at(kEnemy);
	const auto fresh = [&] {
		Person person;
		person.parts = body.whole;
		person.armour = body.armour;
		return person;
	};
	Person one = fresh();
	hurt(body, one, kTorso, 35);
	check(close(one.health, 0.849f) && close(one.armour[kTorso], 0.14f) && close(one.parts[1], 5.943f) && close(one.parts[kHead], 7), "through armour");
	hurt(body, one, kTorso, 35);
	check(close(one.health, 0.6f, 2e-4f) && close(one.parts[4], 4.2f), "with little of it left");
	hurt(body, one, kTorso, 35);
	check(close(one.health, 0.35f, 2e-4f), "with none");
	hurt(body, one, kTorso, 35);
	hurt(body, one, kTorso, 35);
	check(one.health == 0, "dead");
	one = fresh();
	hurt(body, one, 4, 35);
	check(close(one.health, 0.8f) && one.parts[4] == 0 && close(one.armour[kTorso], 14) && close(one.parts[1], 7) && close(one.parts[5], 7), "a leg takes some of it");
	hurt(body, one, 4, 35);
	check(close(one.health, 0.55f), "once");
	one = fresh();
	hurt(body, one, kHead, 35);
	check(one.health == 0, "the head");
	one = fresh();
	one.armour[kHead] = 5;
	one.parts[kHead] = 60;
	hurt(body, one, kHead, 35);
	check(close(one.parts[kHead], 29.95f) && close(one.health, 1), "a strong one");
	one = fresh();
	one.armour[kTorso] = 100;
	hurt(body, one, kTorso, 35);
	hurt(body, one, kTorso, 35);
	hurt(body, one, kTorso, 35);
	check(close(one.health, 0.9621f) && close(one.armour[kTorso], 0.3f), "much armour");

	check(close(pointsAt(arsenal, 450), 35) && close(pointsAt(arsenal, 800), 0) && pointsAt(arsenal, 800.1f) == 0, "by distance");
	check(close(pointsAt(arsenal, 600), 35 * (1 - (600.f * 600 - 450 * 450) / (800.f * 800 - 450 * 450))), "in between");
}

void testHitting() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	for (auto &cone : arsenal.weapon->cones) {
		cone = {};
	}
	const auto shootAt = [&](const Ground &on, State &state, int pitch = 0) {
		raise(on, arsenal, state);
		state.player.pitch += static_cast<float>(pitch) * 0.0174533f;
		step(on, arsenal, state, press());
		return state.shots.empty() ? Shot{} : state.shots.front();
	};
	State state = scene(ground, arsenal, 60);
	Shot shot = shootAt(ground, state);
	check(shot.who == 0 && close(state.people[0].health, 0.849f), "under the reticle: the torso");
	check(close(shot.to[2], 60, 3.1f) && close(shot.from[2], 0, 0.1f) && close(shot.from[0], -3.99f), "from beside the player to them");
	state = scene(ground, arsenal, 60);
	shootAt(ground, state, 8);
	check(state.people[0].health == 0, "higher: the head");
	state = scene(ground, arsenal, 60);
	shootAt(ground, state, -4);
	check(close(state.people[0].health, 0.8f), "lower: a leg");
	state = scene(ground, arsenal, 60);
	shootAt(ground, state, 13);
	check(close(state.people[0].health, 1), "over them");
	state = scene(ground, arsenal, 60, kEnemy, 3.99f + 2.6f);
	check(shootAt(ground, state).who == 0, "at their edge");
	state = scene(ground, arsenal, 60, kEnemy, 3.99f + 3.3f);
	check(shootAt(ground, state).who == kNobody, "just beside it");
	state = scene(ground, arsenal, 60, kEnemy, 8);
	check(shootAt(ground, state).who == kNobody, "beside them");
	state = scene(ground, arsenal, 60);
	state.people[0].asleep = true;
	check(shootAt(ground, state).who == 0, "nobody this near sleeps");
	const Ground empty(std::vector<formats::CollisionPolygon>{});
	for (const bool asleep : {false, true}) {
		state = start(empty, {0, 0, 0}, 0, Stance::Crouching);
		state.people = {Person{}};
		state.people[0].type = kEnemy;
		state.people[0].position = {-3.99f, -17.5f, 610};
		state.people[0].asleep = asleep;
		arm(arsenal, state);
		check((shootAt(empty, state).who == 0) != asleep, "those far away who sleep are not there");
	}
	state = scene(ground, arsenal, 60);
	state.people[0].type = 77;
	check(shootAt(ground, state).who == 0 && close(state.people[0].health, 1), "nor are those hurt of whom nothing is known");

	// Level and straight down, where the way is along an axis.
	for (const float up : {0.0f, 30.0f, -30.0f}) {
		state = scene(ground, arsenal, 60);
		state.people[0].position[1] = up;
		raise(ground, arsenal, state);
		state.player.pitch = 0;
		step(ground, arsenal, state, press());
		check((state.shots.front().who == 0) == (up == 0), "level, " + std::to_string(up));
	}
	for (const float aside : {0.0f, 9.0f}) {
		state = start(empty, {0, 0, 0}, 0, Stance::Crouching);
		state.people = {Person{}};
		state.people[0].type = kEnemy;
		state.people[0].position = {-3.99f + aside, -60, 2.6f};
		arm(arsenal, state);
		raise(empty, arsenal, state);
		state.player.pitch = -rules::kHalfTurn / 2;
		step(empty, arsenal, state, press());
		check((state.shots.front().who == 0) == (aside == 0), "straight down, " + std::to_string(aside));
	}

	const Ground walled = flat({wall(40, 0, 100)});
	state = scene(walled, arsenal, 60);
	shot = shootAt(walled, state);
	check(shot.who == kNobody && close(shot.to[2], 40, 0.1f), "a wall is in the way");
	const Ground behind = flat({wall(-5, 0, 100)});
	state = scene(behind, arsenal, 60);
	check(shootAt(behind, state).who == 0, "but not one behind the player, where the eye looks through");

	// Two, one behind the other: the nearer one is hit, then the other.
	state = scene(ground, arsenal, 80);
	state.people.push_back(state.people.front());
	state.people.back().position[2] = 60;
	check(shootAt(ground, state).who == 1, "the nearer one");
	state.people[1].health = 0;
	run(ground, arsenal, state, {}, 10);
	step(ground, arsenal, state, press());
	check(!state.shots.empty() && state.shots.front().who == 0, "the dead are not in the way");
	state = scene(ground, arsenal, 810, kEnemy);
	check(shootAt(ground, state).who == kNobody, "beyond the farthest");
}

void testCone() {
	const Ground ground = flat();
	const Arsenal arsenal = makeArsenal();
	State state = scene(ground, arsenal, 100);
	check(close(state.player.gun.cone, 4.4f), "at rest");
	raise(ground, arsenal, state);
	step(ground, arsenal, state, press());
	check(close(state.player.gun.cone, 4.76f), "a shot opens it");
	run(ground, arsenal, state, press(), 10);
	check(close(state.player.gun.cone, 5.48f), "three do");
	run(ground, arsenal, state, {}, 11);
	check(close(state.player.gun.cone, 5.48f), "it stays for 0.2 s");
	run(ground, arsenal, state, {}, 3);
	check(state.player.gun.cone < 5.4f && state.player.gun.cone > 5, "then it closes");
	run(ground, arsenal, state, {}, 30);
	check(close(state.player.gun.cone, 4.4f), "to what it was");
	state.player.gun.cone = 9.9f;
	step(ground, arsenal, state, press());
	check(close(state.player.gun.cone, 10, 0.01f), "shots open it only so far");

	Input going;
	going.stickY = 0;
	state = scene(ground, arsenal, 100);
	run(ground, arsenal, state, going, 30);
	check(close(state.player.gun.cone, 9.4f, 0.06f), "going, 10 a second");
	run(ground, arsenal, state, going, 60);
	check(close(state.player.gun.cone, 11), "and more than shots do");
	state = scene(ground, arsenal, 100);
	going.lock = true;
	run(ground, arsenal, state, going, 30);
	check(close(state.player.gun.cone, 4.4f + 3, 0.04f), "slower with target lock");
	const auto turning = [&](std::uint8_t x) {
		state = scene(ground, arsenal, 100);
		Input input;
		input.stickX = x;
		run(ground, arsenal, state, input, 30);
		return state.player.gun.cone - 4.4f;
	};
	check(close(turning(255), 4.89f, 0.01f) && close(turning(204), 0) && turning(230) > 1.8f && turning(230) < 2.6f, "turning, if it is fast");
	state = scene(ground, arsenal, 100);
	state.player.stance = Stance::Standing;
	step(ground, arsenal, state, {});
	check(close(state.player.gun.cone, 6.6f), "standing");

	// Every shot is in the cone, and they are spread over it.
	Arsenal wide = arsenal;
	for (auto &cone : wide.weapon->cones) {
		cone = {8, 8, 10, 0};
	}
	const Ground empty(std::vector<formats::CollisionPolygon>{});
	state = start(empty, {0, 0, 0}, 0, Stance::Crouching);
	arm(wide, state);
	raise(empty, wide, state);
	float widest = 0, sum = 0;
	std::array<int, 4> quarters{};
	constexpr int kShots = 2000;
	for (int i = 0; i < kShots; ++i) {
		state.player.gun.rounds = 30;
		state.player.gun.wait = 0;
		step(empty, wide, state, press());
		const Vector &from = state.shots.front().from, &to = state.shots.front().to;
		const float x = to[0] - from[0], y = std::atan2(to[1] - from[1], to[2] - from[2]);
		const Vector aim{0, -std::sin(1.7f * 0.0174533f), std::cos(1.7f * 0.0174533f)};
		const Vector way{to[0] - from[0], to[1] - from[1], to[2] - from[2]};
		const auto dot = [](const Vector &a, const Vector &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
		const float off = std::acos(std::min(dot(aim, way) / std::sqrt(dot(aim, aim) * dot(way, way)), 1.0f)) / 0.0174533f;
		widest = std::max(widest, off);
		sum += off;
		++quarters[static_cast<std::size_t>(x > 0) + 2 * static_cast<std::size_t>(y > std::atan2(aim[1], aim[2]))];
		step(empty, wide, state, {});
	}
	check(widest > 4.2f && widest < 4.45f && close(sum / kShots, 2.2f, 0.1f), "within the cone, " + std::to_string(widest) + " and " + std::to_string(sum / kShots));
	check(std::ranges::all_of(quarters, [](int n) { return n > kShots / 5 && n < kShots * 3 / 10; }), "on every side");
}

void testLock() {
	const Ground ground = flat();
	const Arsenal arsenal = makeArsenal();
	Input hold;
	hold.lock = true;
	const auto turned = [&](State state, const Ground &on) {
		run(on, arsenal, state, hold, 30);
		return std::remainder(state.player.yaw, 6.2831853f);
	};
	State state = scene(ground, arsenal, 130, kEnemy, 60);
	const float off = turned(state, ground);
	check(off < -0.35f && off > -0.45f, "turns to them");
	{
		State after = state;
		run(ground, arsenal, after, hold, 30);
		const Vector eye = eyeOf(after.player, 13.25f);
		const Vector &to = after.people[0].position;
		const float right = -(to[0] - eye[0]) * std::cos(after.player.yaw) + (to[2] - eye[2]) * std::sin(after.player.yaw);
		check(std::abs(right) < 0.05f, "so that the reticle is on them");
		// They are lower, and hit all the same.
		after.people[0].position[1] = -26;
		Arsenal steady = arsenal;
		for (auto &cone : steady.weapon->cones) {
			cone = {};
		}
		const Ground empty(std::vector<formats::CollisionPolygon>{});
		after.player.gun.cone = 0;
		Input both = hold;
		both.fire = true;
		run(empty, steady, after, both, 3);
		run(empty, steady, after, hold, 3);
		step(empty, steady, after, both);
		check(after.shots.size() == 1 && after.shots[0].who == 0 && close(after.people[0].health, 0.849f), "and shots go to them");
		run(empty, steady, after, {}, 1);
		check(after.player.lockedOn == kNobody, "until it is let go of");
	}
	{
		State halfway = state;
		run(ground, arsenal, halfway, hold, 6);
		check(close(std::remainder(halfway.player.yaw, 6.2831853f), off / 2, 0.04f), "in 0.2 s");
	}
	const auto not_ = [&](const std::string &what, const std::function<void(State &)> &change, const Ground &on) {
		State other = state;
		change(other);
		check(close(turned(other, on), 0), what);
	};
	not_("not to a villager", [](State &s) { s.people[0].type = kVillager; }, ground);
	not_("nor to who is of no known type", [](State &s) { s.people[0].type = 77; }, ground);
	not_("nor to the dead", [](State &s) { s.people[0].health = 0; }, ground);
	not_("nor to who is restrained", [](State &s) { s.people[0].restrained = true; }, ground);
	not_("nor too far", [](State &s) { s.people[0].position = {-3.99f - 60, 0, 390}; }, ground);
	not_("nor too far aside", [](State &s) { s.people[0].position = {-100, 0, 100}; }, ground);
	not_("nor through a wall", [](State &) {}, flat({wall(40, 0, 100)}));
	state.people[0].position = {-92, 0, 100};
	check(turned(state, ground) < -0.5f, "42.6 degrees aside is near enough");
	state.people.push_back(state.people[0]);
	state.people[1].position = {20, 0, 100};
	check(turned(state, ground) > 0.1f, "to the nearest to where one looks");
	{
		State swapped = state;
		std::swap(swapped.people[0], swapped.people[1]);
		check(turned(swapped, ground) > 0.1f, "in whatever order they are");
		Input both = hold;
		both.stickX = 255;
		swapped.player.gun.cone = 4.4f;
		run(ground, arsenal, swapped, both, 30);
		check(close(swapped.player.gun.cone, 4.4f), "the stick does not turn then");
	}
	// Not to another one while it is held.
	run(ground, arsenal, state, hold, 5);
	state.people[0].position = {0, 0, 100};
	run(ground, arsenal, state, hold, 5);
	check(state.player.lockedOn == 1, "stays with them");
	state.people[1].health = 0;
	run(ground, arsenal, state, hold, 1);
	check(state.player.lockedOn == 0, "until they are dead");
	state.people.clear();
	run(ground, arsenal, state, hold, 1);
	check(state.player.lockedOn == kNobody, "nobody left");
}

void testArsenal() {
	formats::Characters characters;
	for (std::uint32_t i = 0; i < 6; ++i) {
		formats::Characters::Type type;
		type.name = 10 + i;
		type.whole = {1, 2, 3, 4.0f + static_cast<float>(i), 5, 6};
		type.armour = {7, 8, 9, 10, 11, 12};
		if (i != 5) {
			type.items = {1, 2};
		}
		characters.types.push_back(type);
	}
	formats::Firearms firearms{{rifle()}, {{0, 0.4f}}};
	Arsenal made = arsenal(characters, firearms);
	check(made.weapon && close(made.damage, 35) && made.bodies.size() == 6, "made");
	check(!made.bodies.at(13).hostile && made.bodies.at(14).hostile && !made.bodies.at(15).hostile, "the teams and the unarmed are no targets");
	check(close(made.bodies.at(12).whole[kTorso], 6) && close(made.bodies.at(12).armour[5], 12), "bodies");
	characters.types[0].items = {9};
	check(!arsenal(characters, firearms).weapon, "a weapon that is not there");
	characters.types[0].items.clear();
	check(!arsenal(characters, firearms).weapon, "none");
	characters.types[0].items = {1};
	firearms.weapons[0].ammunition = 3;
	check(!arsenal(characters, firearms).weapon, "ammunition that is not there");
	firearms.weapons[0].ammunition = 0;
	firearms.weapons[0].interval = 0;
	check(!arsenal(characters, firearms).weapon, "what does not shoot");
	check(!arsenal({}, {}).weapon, "nothing at all");
}

// The same state and input give the same, also through a save in between.
void testAgain() {
	const Ground ground = flat({wall(300, 0, 100)});
	const Arsenal arsenal = makeArsenal();
	State a = scene(ground, arsenal, 150), b = a;
	const Origin origin{"X", "Y"};
	for (int i = 0; i < 600; ++i) {
		Input input;
		input.fire = i % 23 < 14;
		input.lock = i % 100 < 40;
		input.reload = i % 190 > 150;
		input.stickX = static_cast<std::uint8_t>(i * 37);
		for (State *state : {&a, &b}) {
			step(ground, *state, input);
			step(ground, arsenal, *state, input);
		}
		const auto loaded = load(save(b, origin), origin);
		if (!loaded) {
			check(false, loaded.error());
			return;
		}
		b = *loaded;
	}
	check(a == b && a.people[0].health < 1, "the same again");
}

}  // namespace

int main() {
	testFiring();
	testModes();
	testReloading();
	testHurting();
	testHitting();
	testCone();
	testLock();
	testArsenal();
	testAgain();
	return failures == 0 ? 0 : 1;
}
