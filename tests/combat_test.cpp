#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <tuple>

#include "sim/action.h"
#include "sim/combat.h"
#include "sim/combat_scatter.h"
#include "sim/rules.h"
#include "sim/save.h"

using namespace socom;
using namespace socom::sim;

const ConeScatter kScatter;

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
	out.bodies[kEnemy] = {{7, 7, 7, 140, 7, 7}, {0, 0, 0, 14, 0, 0}, true, {}};
	out.bodies[kVillager] = {{7, 7, 7, 140, 7, 7}, {0, 0, 0, 0, 0, 0}, false, {}};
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
	arm(kScatter, arsenal, state);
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
		step(ground, kRules, kScatter, arsenal, state, input);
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
	// As long as it takes in a stance.
	for (const auto &[stance, steps] : {std::pair{Stance::Standing, 96}, std::pair{Stance::Crouching, 114}, std::pair{Stance::Prone, 102}}) {
		state = scene(ground, arsenal, 100);
		state.player.stance = stance;
		state.player.gun.rounds = 5;
		run(ground, arsenal, state, reload, 20);
		run(ground, arsenal, state, {}, steps - 4);
		check(state.player.gun.rounds == 30 && state.player.gun.reload > 0, "still at it");
		run(ground, arsenal, state, {}, 8);
		check(state.player.gun.reload == 0, "done");
	}
	state = scene(ground, arsenal, 100);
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

// With a second weapon whose shots do not kill, grenades and medkits.
Arsenal makeFull() {
	Arsenal out = makeArsenal();
	out.second = rifle();
	out.second->modes = formats::kSingle;
	out.second->rounds = 8;
	out.second->magazines = 8;
	out.second->farthest = 225;
	out.second->interval = 0.7f;
	out.secondDamage = 0.035f;
	out.grenades = {{{20, 98, 110, 3}, {}}};
	out.medkits = 5;
	out.player = {{56, 14, 14, 210, 14, 14}, {70, 14, 14, 14, 14, 14}, false};
	return out;
}

Input wheel(const std::function<void(Input &)> &more = {}) {
	Input input;
	input.mode = true;
	if (more) {
		more(input);
	}
	return input;
}

// Opens the wheel, presses something on it, lets go.
void pick(const Ground &ground, const Arsenal &arsenal, State &state, const std::function<void(Input &)> &what) {
	run(ground, arsenal, state, wheel(), 22);
	run(ground, arsenal, state, wheel(what), 2);
	run(ground, arsenal, state, {}, 1);
}

void testWheel() {
	const Ground ground = flat();
	const Arsenal arsenal = makeFull();
	State state = scene(ground, arsenal, 100);
	check(state.player.gun.rounds == 30 && state.player.other.rounds == 8 && state.player.other.reserve == 56, "both are full");
	check(state.player.grenades == std::array<std::uint8_t, 2>{3, 0} && state.player.medkits == 5 && close(state.player.parts[kTorso], 210) && close(state.player.armour[kHead], 70), "and the rest");
	pick(ground, arsenal, state, [](Input &i) { i.lock = true; });
	check(state.player.second && state.player.hands == Hands::Second && state.player.gun.rounds == 8 && state.player.other.rounds == 30, "the second one");
	check(state.player.gun.mode == formats::kSingle && state.player.other.mode == formats::kBurst, "the modes are as they were");
	check(run(ground, arsenal, state, press(), 50).empty(), "not at once");
	run(ground, arsenal, state, {}, 12);
	check(run(ground, arsenal, state, press(), 2).size() == 1 && state.player.gun.rounds == 7 && state.people[0].health == 1, "up already, and it does not hurt");
	check(state.people[0].armour == arsenal.bodies.at(kEnemy).armour , "nor the armour");
	run(ground, arsenal, state, {}, 90);
	check(run(ground, arsenal, state, press(), 2).empty(), "slow");
	run(ground, arsenal, state, {}, 30);
	check(run(ground, arsenal, state, press(), 2).size() == 1, "but not for ever");
	pick(ground, arsenal, state, [](Input &i) { i.lock = true; });
	check(state.player.swap == 0, "the same again changes nothing");
	pick(ground, arsenal, state, [](Input &i) { i.strafe = true; });
	check(!state.player.second && state.player.gun.rounds == 30 && state.player.other.rounds == 6, "back to the first");
	check(state.player.lockedOn == kNobody, "what chooses does not lock");

	// One choice for each time that it is opened.
	run(ground, arsenal, state, {}, 100);
	run(ground, arsenal, state, wheel(), 22);
	run(ground, arsenal, state, wheel([](Input &i) { i.lock = true; }), 2);
	run(ground, arsenal, state, wheel([](Input &i) { i.strafe = true; }), 2);
	check(state.player.second, "only the first choice counts");
	run(ground, arsenal, state, {}, 1);
	// Nor when it is closed again in the same step.
	state = scene(ground, arsenal, 100);
	run(ground, arsenal, state, wheel(), 22);
	Input late;
	late.lock = true;
	run(ground, arsenal, state, late, 2);
	check(!state.player.second, "let go of, it is closed");
	// What is pressed too soon is not for the wheel.
	state = scene(ground, arsenal, 100);
	run(ground, arsenal, state, wheel(), 10);
	run(ground, arsenal, state, wheel([](Input &i) { i.lock = true; }), 2);
	check(!state.player.second && state.player.lockedOn == 0, "before it is open they are for what they always are");
	// While it is open the player is not told to do those things.
	state = scene(ground, arsenal, 100);
	run(ground, arsenal, state, wheel(), 22);
	const Input all = wheel([](Input &i) { i.strafe = i.lock = i.stance = i.fire = i.reload = i.circle = true; });
	check(beside(state.player, all) == wheel(), "masked");
	check(beside(Player{}, all) == all, "not without it");
	step(ground, kRules, state, all);
	check(state.player.change == 0, "the stance stays");

	// Without the thing there is nothing to choose.
	Arsenal bare = makeArsenal();
	state = scene(ground, bare, 100);
	for (const auto &what : std::vector<std::function<void(Input &)>>{[](Input &i) { i.lock = true; }, [](Input &i) { i.fire = true; }, [](Input &i) { i.circle = true; }, [](Input &i) { i.reload = true; }}) {
		pick(ground, bare, state, what);
		check(state.player.hands == Hands::First && state.player.swap == 0, "nothing there");
	}
}

void testMedkit() {
	const Ground ground = flat();
	const Arsenal arsenal = makeFull();
	State state = scene(ground, arsenal, 100);
	const auto use = [&] { pick(ground, arsenal, state, [](Input &i) { i.reload = true; }); };
	use();
	check(state.player.medkits == 5, "not for the healthy");
	hurt(arsenal.player, state.player, kTorso, 100);
	check(close(state.player.health, 1 - (55 - 13.86f) / 210, 1e-4f), "the player takes 0.55 of it");
	hurt(arsenal.player, state.player, 4, 200);
	check(state.player.parts[4] == 0 && state.player.health < 0.8f, "and has parts");
	const auto armour = state.player.armour;
	use();
	check(state.player.health == 1 && state.player.parts == arsenal.player.whole && state.player.armour == armour && state.player.medkits == 4, "whole, but for the armour");
	check(state.player.gun.rounds == 30 && state.player.gun.reload == 0, "and nothing is reloaded");
	state.player.medkits = 0;
	state.player.health = 0.5f;
	use();
	check(close(state.player.health, 0.5f), "none left");
}

void testGrenades() {
	const Ground ground = flat();
	const Arsenal arsenal = makeFull();
	check(close(fragmentsAt(0), 12) && close(fragmentsAt(25), 12) && close(fragmentsAt(35), 3) && close(fragmentsAt(40), 2.5f) && close(fragmentsAt(109), 1), "by how far away");
	check(close(throwSpeed(0), 115) && close(throwSpeed(0.2f), 124.1f) && close(throwSpeed(9), 238.7f), "by how long it is held");
	const auto thrown = [&](State &state, int held) {
		pick(ground, arsenal, state, [](Input &i) { i.fire = true; });
		run(ground, arsenal, state, {}, 70);
		run(ground, arsenal, state, press(), held);
		run(ground, arsenal, state, {}, 1);
	};
	State state = scene(ground, arsenal, 500);
	pick(ground, arsenal, state, [](Input &i) { i.fire = true; });
	check(state.player.hands == Hands::Grenade && state.thrown.empty(), "in the hands");
	run(ground, arsenal, state, press(), 30);
	run(ground, arsenal, state, {}, 1);
	check(state.thrown.empty() && state.player.grenades[0] == 3, "not at once");
	// docs/re/weapons.md: a short press, crouching on level ground.
	state = scene(ground, arsenal, 500);
	thrown(state, 4);
	check(state.thrown.size() == 1 && state.player.grenades[0] == 2 && state.player.gun.rounds == 30 && close(state.player.threw, 0.4f), "one is on its way");
	float highest = 0, landed = 0;
	int steps = 0;
	const Vector from = state.thrown[0].position;
	check(close(from[0], -5.9f, 0.3f) && close(from[1], 15.9f, 0.5f), "from over the shoulder");
	while (!state.thrown.empty() && steps < 400) {
		const Thrown one = state.thrown[0];
		highest = std::max(highest, one.position[1]);
		landed = landed == 0 && one.position[1] < 1 ? one.position[2] : landed;
		run(ground, arsenal, state, {}, 1);
		++steps;
		if (!state.blasts.empty()) {
			check(state.blasts[0][2] > landed && state.blasts[0][2] < landed + 25 && state.blasts[0][1] > -0.1f && state.blasts[0][1] < 1, "it bounces a little and lies");
		}
	}
	check(std::abs(highest - 18.2f) < 0.5f && landed > 80 && landed < 100, "as high and as far as in the game: " + std::to_string(highest) + " " + std::to_string(landed));
	check(state.player.threw == 0, "the throw is over");
	check(steps > 150 && steps < 156, "goes off after 2.55 s");
	state = scene(ground, arsenal, 500);
	thrown(state, 150);
	check(close(std::hypot(state.thrown[0].velocity[1], state.thrown[0].velocity[2]), 238.7f, 2), "thrown hard");
	// Three, and then the rifle again.
	state = scene(ground, arsenal, 500);
	thrown(state, 4);
	for (int i = 0; i < 2; ++i) {
		run(ground, arsenal, state, press(), 4);
		run(ground, arsenal, state, {}, 1);
	}
	check(state.thrown.size() == 3 && state.player.grenades[0] == 0 && state.player.hands == Hands::First, "all of them");
	run(ground, arsenal, state, {}, 80);
	check(!run(ground, arsenal, state, press(), 2).empty() || state.player.gun.ready > 0, "and the rifle is there again");

	// What it does, by how far away they are.
	const auto lost = [&](float away, const Ground &on) {
		float sum = 0;
		for (std::uint64_t i = 0; i < 40; ++i) {
			State one = scene(on, arsenal, 500);
			one.random = i;
			one.player.position = {0, 0, -1000};
			Person strong;
			strong.type = kEnemy;
			strong.asleep = false;
			strong.position = {away, 0, 100};
			strong.parts = arsenal.bodies.at(kEnemy).whole;
			one.people = {strong};
			one.thrown = {{0, {0, 0.5f, 100}, {}, 0.001f}};
			step(on, kRules, kScatter, arsenal, one, {});
			check(one.blasts.size() == 1 && one.thrown.empty(), "it goes off");
			check(one.tally.blastKills == (one.people[0].health <= 0 ? 1 : 0) && one.tally.kills == one.tally.blastKills, "the player's grenade kill is counted");
			sum += 1 - one.people[0].health;
		}
		return sum / 40;
	};
	check(lost(15, ground) > 0.99f, "near by it kills");
	// What scripts fire goes off there, if it is known.
	Arsenal bombs = arsenal;
	bombs.bombs[55].points = 5000;
	bombs.bombs[55].radius = 150;
	for (const auto &[weapon, away, dead] : {std::tuple{55u, 140.0f, true}, {55u, 170.0f, false}, {56u, 10.0f, false}}) {
		State one = scene(ground, arsenal, 500);
		Person strong;
		strong.type = kEnemy;
		strong.asleep = false;
		strong.position = {away, 0, 100};
		strong.parts = arsenal.bodies.at(kEnemy).whole;
		one.people = {strong};
		one.player.position = {0, 0, -1000};
		one.fired = {{weapon, {0, 0, 100}}};
		step(ground, kRules, kScatter, bombs, one, {});
		check((one.people[0].health <= 0) == dead && one.fired.empty() && one.blasts.size() == (weapon == 55 ? 1u : 0u), "a bomb");
		check(one.tally.blastKills == 0, "a strike's is not the player's grenade or rocket");
	}
	const auto blown = [&](float yaw, bool known, int count) {
		Arsenal with = arsenal;
		for (const Clip clip : {kBlown[0], kBlown[1], kBlownDown[0], kBlownDown[1]}) {
			if (known) {
				with.falls.push_back({clip, 2, {{0, 0}, {0, 0}}});
			}
		}
		State one = scene(ground, with, 500);
		one.player.position = {0, 0, -1000};
		Person weak;
		weak.type = kEnemy;
		weak.asleep = false;
		weak.position = {10, 0, 100};
		weak.yaw = yaw;
		weak.parts = with.bodies.at(kEnemy).whole;
		one.people = {weak};
		one.thrown = {{0, {0, 0.5f, 100}, {}, 0.001f}};
		float high = 0;
		for (int i = 0; i < count; ++i) {
			step(ground, kRules, kScatter, with, one, {});
			high = std::max(high, one.people[0].position[1]);
		}
		check(!known || count < 20 || (high > 4 && high < 5), "up by 4.5");
		return one.people[0];
	};
	check(blown(rules::kHalfTurn / 2, true, 12).death == kBlown[0] && blown(-rules::kHalfTurn / 2, true, 12).death == kBlown[1], "blown away, ahead or backwards");
	Person down = blown(0.5f, true, 100);
	check(down.blown == Vector{} && down.death == kBlownDown[0] && std::abs(down.position[0] - 47) < 3 && down.position[1] == 0 && close(down.position[2], 100, 0.5f), "and lies 37 from there: " + std::to_string(down.position[0]));
	check(blown(0.5f, false, 100).position[0] == 10, "not where the clips are not known");
	const float near = lost(45, ground), far = lost(90, ground);
	check(near > far + 0.1f && far > 0.4f, "farther away less: " + std::to_string(near) + " " + std::to_string(far));
	check(lost(112, ground) == 0, "too far");
	check(lost(40, flat({{{{20, -10, -500}, {20, -10, 500}, {20, 100, 500}, {20, 100, -500}}, 12}})) == 0, "behind a wall");
	// The player too, and less.
	state = scene(ground, arsenal, 500);
	state.thrown = {{0, {0, 0.5f, 50}, {}, 0.001f}};
	step(ground, kRules, kScatter, arsenal, state, {});
	check(state.player.health < 1 && state.player.health > 0.05f, "its own thrower: " + std::to_string(state.player.health));
	state = scene(ground, arsenal, 500);
	state.player.position = {0, 0, 0};
	state.player.armour = {};
	state.thrown = {{0, {0, 0.5f, 70}, {}, 0.001f}};
	step(ground, kRules, kScatter, arsenal, state, {});
	check(state.player.health > 1 - 53.95f / 210 && state.player.health < 1, "by 0.55 of it");
	// It comes to rest, and stays.
	state = scene(ground, arsenal, 500);
	thrown(state, 4);
	run(ground, arsenal, state, {}, 140);
	const Thrown lies = state.thrown[0];
	run(ground, arsenal, state, {}, 5);
	check(lies.velocity == Vector{} && state.thrown[0].position == lies.position, "lies still");
	// Upwards, if one looks up.
	state = scene(ground, arsenal, 500);
	state.player.pitch += 0.5f;
	thrown(state, 4);
	check(state.thrown[0].velocity[1] > 60, "up");
	// None left, and no more than there can be.
	state = scene(ground, arsenal, 500);
	state.player.hands = Hands::Grenade;
	state.player.grenades = {};
	run(ground, arsenal, state, press(), 3);
	run(ground, arsenal, state, {}, 1);
	check(state.thrown.empty(), "none left");
	state.player.grenades = {1, 0};
	state.thrown.assign(kMostThrown, Thrown{0, {0, 5, 400}, {}, 2});
	run(ground, arsenal, state, press(), 3);
	run(ground, arsenal, state, {}, 1);
	check(state.thrown.size() == kMostThrown && state.player.grenades[0] == 1, "no more than there can be");
	// After the last one the rifle has to be taken again.
	state = scene(ground, arsenal, 500);
	state.player.hands = Hands::Grenade;
	state.player.grenades = {1, 0};
	run(ground, arsenal, state, press(), 3);
	run(ground, arsenal, state, {}, 1);
	check(state.player.hands == Hands::First && close(state.player.swap, rules::kSwap), "the last one");
	// A button that was down before does not throw.
	state = scene(ground, arsenal, 500);
	pick(ground, arsenal, state, [](Input &i) { i.fire = true; });
	run(ground, arsenal, state, press(), 100);
	run(ground, arsenal, state, {}, 1);
	check(state.thrown.empty(), "held since before");
	// A wall throws it back; what falls out of the level is gone.
	const Ground walled = flat({wall(50, 0, 100)});
	state = scene(walled, arsenal, 500);
	state.thrown = {{0, {0, 12, 30}, {0, 20, 110}, 2}};
	float most = 0;
	for (int i = 0; i < 90 && !state.thrown.empty(); ++i) {
		step(walled, kRules, kScatter, arsenal, state, {});
		most = state.thrown.empty() ? most : std::max(most, state.thrown[0].position[2]);
	}
	check(most < 50 && !state.thrown.empty() && state.thrown[0].position[2] < 48, "off a wall");
	const Ground empty(std::vector<formats::CollisionPolygon>{});
	state = start(empty, {0, 0, 0}, 0);
	arm(kScatter, arsenal, state);
	state.thrown = {{0, {0, -rules::kLowest + 1, 0}, {0, -500, 0}, 2}, {7, {}, {}, 2}};
	step(empty, kRules, kScatter, arsenal, state, {});
	step(empty, kRules, kScatter, arsenal, state, {});
	check(state.thrown.empty() && state.blasts.empty(), "out of the level, and what no one has");
}

// Others throw what the arsenal has.
void testThrowFrom() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.carried[77] = {77, 98, 110, 0};
	arsenal.carried[77].fuse = 2;
	State state = scene(ground, arsenal, 400);
	Person thrower = state.people[0];
	thrower.position = {0, 0, 0};
	check(!throwFrom(arsenal, state, thrower, 78, {0, 0, 100}) && !throwFrom(arsenal, state, thrower, 0, {0, 0, 100}) && state.thrown.empty(), "not what there is not");
	const auto one = throwFrom(arsenal, state, thrower, 77, {0, 0, 100});
	check(one && state.thrown.size() == 1 && state.thrown[0].item == 77 && one->velocity[2] > 0 && one->velocity[1] > 0, "towards a place");
	check(load(save(state, {}), {}) == state, "saved");
	float landed = 0;
	for (int i = 0; i < 400 && state.blasts.empty(); ++i) {
		landed = state.thrown.empty() ? landed : state.thrown[0].position[2];
		step(ground, kRules, kScatter, arsenal, state, {});
	}
	check(state.blasts.size() == 1 && landed > 80, "where it goes off: " + std::to_string(landed));
	State full = scene(ground, arsenal, 400);
	full.thrown.resize(kMostThrown);
	check(!throwFrom(arsenal, full, thrower, 77, {0, 0, 100}), "nor where there is no room");
	formats::Firearm grenade = rifle();
	grenade.name = 20;
	grenade.sort = formats::kGrenade;
	formats::Characters characters;
	characters.types.resize(1);
	const Arsenal made = sim::arsenal(characters, {{rifle(), grenade}, {{0, 0.4f, 0, 0}}}, {});
	check(made.carried.empty(), "nothing that does not go off");
}

// A launcher among the equipment: chosen by square on the wheel, fired at once, then the weapon again.
void testRockets() {
	const Ground ground = flat({wall(200, 0, 100)});
	Arsenal arsenal = makeArsenal();
	arsenal.rounds[2] = {75, 500, 150, 2};
	arsenal.rounds[2].speed = 1500;
	State state = scene(ground, arsenal, 900);
	state.people.clear();
	check(state.player.rockets == 2, "carried");
	const auto wheel = [&](auto press) {
		Input input;
		input.mode = true;
		run(ground, arsenal, state, input, static_cast<int>(rules::kModeHeld / rules::kStep) + 2);
		press(input);
		run(ground, arsenal, state, input, 1);
		run(ground, arsenal, state, {}, static_cast<int>(rules::kSwap / rules::kStep) + 2);
	};
	wheel([](Input &input) { input.reload = true; });
	check(state.player.hands == Hands::Launcher, "square chooses it");
	const auto rounds = state.player.gun.rounds;
	run(ground, arsenal, state, press(), 1);
	check(state.thrown.size() == 1 && state.thrown[0].sort == kRocket && state.player.rockets == 1 && state.player.gun.rounds == rounds, "a press fires one");
	check(load(save(state, {}), {}) == state, "saved");
	{
		State later = state;
		const float up = later.thrown[0].velocity[1], ahead = std::hypot(later.thrown[0].velocity[0], later.thrown[0].velocity[2]);
		run(ground, arsenal, later, {}, 6);
		check(!later.thrown.empty() && close(up - later.thrown[0].velocity[1], rules::kDrop * 6 * rules::kStep) && close(std::hypot(later.thrown[0].velocity[0], later.thrown[0].velocity[2]), ahead), "falling as other rounds, and as fast ahead");
	}
	int steps = 0;
	for (; steps < 60 && state.blasts.empty(); ++steps) {
		run(ground, arsenal, state, {}, 1);
	}
	check(steps < 25 && state.blasts.size() == 1 && state.blasts[0][2] > 185, "and goes off at the wall: " + std::to_string(steps) + " " + (state.blasts.empty() ? std::string("none") : std::to_string(state.blasts[0][2]) + " " + std::to_string(state.blasts[0][1])));
	run(ground, arsenal, state, {}, 5);
	run(ground, arsenal, state, press(), 1);
	check(state.player.rockets == 0 && state.player.hands == Hands::First, "after the last the weapon again");
	wheel([](Input &input) { input.reload = true; });
	check(state.player.hands == Hands::First, "none left to choose");
	formats::Firearm at4 = rifle();
	at4.sort = formats::kEquipment;
	formats::Ammunition rocket{0, 0, 5, 150};
	rocket.speed = 1500;
	check(useOf(at4, rocket) == Use::Launcher, "a launcher among the equipment");
}

// What a launcher fires goes off at what it meets.
void testRounds() {
	Arsenal arsenal = makeArsenal();
	arsenal.rounds[0] = arsenal.grenades[0] = {1, 98, 110, 0};
	arsenal.rounds[0].speed = 425;
	arsenal.rounds[0].points = 98;
	const auto fire = [&](const Ground &ground, State &state) {
		state.player.gun.ready = rules::kReady;
		run(ground, arsenal, state, {}, 1);
		run(ground, arsenal, state, press(), 1);
		return state.thrown.size() == 1 && state.thrown[0].sort == kFired;
	};
	const Ground walled = flat({wall(150, 0, 100)});
	State state = scene(walled, arsenal, 500);
	state.people.clear();
	const auto rounds = state.player.gun.rounds;
	if (!fire(walled, state)) {
		check(false, "a round leaves");
		return;
	}
	check(state.shots.size() == 1 && state.player.gun.rounds == rounds - 1, "one round");
	check(close(std::hypot(state.thrown[0].velocity[0], state.thrown[0].velocity[1], state.thrown[0].velocity[2]) / 425, 1), "as fast as it says");
	check(load(save(state, {}), {}) == state, "which is saved");
	int steps = 0;
	float last = 0;
	for (; steps < 100 && state.blasts.empty(); ++steps) {
		last = state.thrown.empty() ? last : state.thrown[0].position[2];
		run(walled, arsenal, state, {}, 1);
	}
	check(steps > 15 && steps < 30 && state.thrown.empty() && state.blasts.size() == 1 && state.blasts[0][2] > 135 && state.blasts[0][2] < 150, "and goes off at a wall: " + std::to_string(steps));
	const Ground ground = flat();
	state = scene(ground, arsenal, 60, kEnemy, 3.99f);
	state.player.position[0] = 0;
	check(fire(ground, state), "at someone");
	for (steps = 0; steps < 100 && state.blasts.empty(); ++steps) {
		run(ground, arsenal, state, {}, 1);
	}
	check(steps < 20 && state.people[0].health < 1, "who is hurt by it");
	const Ground empty(std::vector<formats::CollisionPolygon>{});
	state = start(empty, {0, 0, 0}, 0);
	arm(kScatter, arsenal, state);
	state.thrown = {{kFired, {0, 0, 0}, {0, 0, 400}, 5}, {kFired + 1, {}, {}, 5}};
	run(empty, arsenal, state, {}, 1);
	check(state.thrown.size() == 1, "not what no weapon fires");
	for (int i = 0; i < 3000 && !state.thrown.empty(); ++i) {
		run(empty, arsenal, state, {}, 1);
	}
	check(state.thrown.empty(), "and not for ever");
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

	// Fireteam Bravo 1's rules (weapons.md): its 140 torso with 14 armour.
	Arsenal::Body older = body;
	older.hits = {1, 0.5f, 1, 0.25f};
	one = fresh();
	hurt(older, one, kTorso, 35);
	check(close(one.health, 1 - 28.0f / 140) && close(one.armour[kTorso], 14 - 0.25f * 7), "the first game's enemy: armour stops half of itself and loses a quarter of that");
	older.hits = {1, 1, 0.65f, 0.25f};
	Player player;
	player.parts = body.whole;
	player.armour = body.armour;
	hurt(older, player, kTorso, 35);
	check(close(player.health, 1 - 0.65f * 21 / 140) && close(player.armour[kTorso], 14 - 0.25f * (35 - 0.65f * 21)),
		  "its player: armour stops all of itself, the player takes 0.65 of the rest, and it loses a quarter of what was not taken");
	player.armour[kTorso] = 0;
	const float before = player.health;
	hurt(older, player, kTorso, 35);
	check(close(player.health, before - 0.65f * 35 / 140) && player.armour[kTorso] == 0, "and without armour, 0.65 of all of it");

	check(close(pointsAt(arsenal, Player{}, 450), 35) && close(pointsAt(arsenal, Player{}, 800), 0) && pointsAt(arsenal, Player{}, 800.1f) == 0, "by distance");
	check(close(pointsAt(arsenal, Player{}, 600), 35 * (1 - (600.f * 600 - 450 * 450) / (800.f * 800 - 450 * 450))), "in between");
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
		step(on, kRules, kScatter, arsenal, state, press());
		return state.shots.empty() ? Shot{} : state.shots.front();
	};
	State state = scene(ground, arsenal, 60);
	Shot shot = shootAt(ground, state);
	check(shot.who == 0 && close(state.people[0].health, 0.849f), "under the reticle: the torso");
	// gameplay-camera.md: a crouched shot starts 9.20 up and 3.50 ahead of the feet, and aims where the camera's sight meets them.
	check(close(shot.to[2], 60, 3.1f) && close(shot.from[0], 0) && close(shot.from[1], state.player.position[1] + 9.2f) && close(shot.from[2], 3.5f),
		  "from the body to them");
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
	check(shootAt(ground, state).who == kNobody, "enemies who sleep are not there");
	const Ground empty(std::vector<formats::CollisionPolygon>{});
	for (const float far : {60.0f, 610.0f}) {
		state = start(empty, {0, 0, 0}, 0, Stance::Crouching);
		state.people = {Person{}};
		state.people[0].type = 77;
		state.people[0].position = {-3.99f, far == 60 ? 0 : -17.5f, far};
		arm(kScatter, arsenal, state);
		check((shootAt(empty, state).who == 0) == (far == 60), "of others those far away, " + std::to_string(far));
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
		step(ground, kRules, kScatter, arsenal, state, press());
		check((state.shots.front().who == 0) == (up == 0), "level, " + std::to_string(up));
	}
	for (const float aside : {0.0f, 9.0f}) {
		state = start(empty, {0, 0, 0}, 0, Stance::Crouching);
		state.people = {Person{}};
		state.people[0].type = kEnemy;
		state.people[0].asleep = false;
		state.people[0].position = {-3.99f + aside, -60, 2.6f};
		arm(kScatter, arsenal, state);
		raise(empty, arsenal, state);
		state.player.pitch = -rules::kHalfTurn / 2;
		step(empty, kRules, kScatter, arsenal, state, press());
		check((state.shots.front().who == 0) == (aside == 0), "straight down, " + std::to_string(aside));
	}

	const Ground walled = flat({wall(40, 0, 100)});
	state = scene(walled, arsenal, 60);
	shot = shootAt(walled, state);
	check(shot.who == kNobody && close(shot.to[2], 40, 0.1f), "a wall is in the way");
	{
		// The shot starts low and to the left of the camera, and still ends where the camera's line of sight meets the wall.
		const Vector eye = eyeOf(state.player, eyeHeight(state.player));
		check(close(shot.to[0], eye[0], 0.01f) && close(shot.to[1], eye[1] + (40 - eye[2]) * std::tan(pitchOf(state.player)), 0.01f), "where the sight meets it");
	}
	for (const auto &[stance, up, ahead] : {std::tuple{Stance::Standing, 15.90f, 3.50f}, std::tuple{Stance::Prone, 4.00f, 4.54f}}) {
		state = scene(walled, arsenal, 60);
		state.player.stance = state.player.next = stance;
		shot = shootAt(walled, state);
		check(close(shot.from[1], state.player.position[1] + up) && close(shot.from[2], ahead) && close(shot.from[0], 0), "from the body by stance, " + std::to_string(up));
	}
	{
		// Another game's numbers are its own.
		Rules other = kRules;
		other.shotStarts[1] = {9.30f, 3.22f};
		state = scene(walled, arsenal, 60);
		raise(walled, arsenal, state);
		step(walled, other, kScatter, arsenal, state, press());
		check(!state.shots.empty() && close(state.shots.front().from[1], state.player.position[1] + 9.3f) && close(state.shots.front().from[2], 3.22f), "by the game's rules");
	}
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
	step(ground, kRules, kScatter, arsenal, state, press());
	check(!state.shots.empty() && state.shots.front().who == 0, "the dead are not in the way");
	state = scene(ground, arsenal, 810, kEnemy);
	check(shootAt(ground, state).who == kNobody, "beyond the farthest");
}

void testScopes() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.weapon->cones[1].climb = 2;
	arsenal.weapon->cones[1].climbMore = 1;
	arsenal.weapon->cones[1].falls = 5;
	arsenal.weapon->cones[1].rises = 30;
	arsenal.scope = {1.5f, 3};
	arsenal.second = rifle();
	arsenal.second->name = 2;
	State state = scene(ground, arsenal, 100, kEnemy, 0);
	Input in, out;
	in.zoomIn = out.zoomOut = true;
	const auto toggle = [&](State &s, const Input &what, int times = 1) {
		for (int i = 0; i < times; ++i) {
			run(ground, arsenal, s, what, 20);
			run(ground, arsenal, s, {}, 1);
		}
		return s.player.nearer;
	};
	run(ground, arsenal, state, in, 60);
	check(state.player.scope == 0, "not while it is held");
	run(ground, arsenal, state, {}, 1);
	check(state.player.scope == 1 && close(state.player.nearer, 1.01f), "but when it is let go of");
	check(toggle(state, in) == 1.5f && toggle(state, in) == 3 && toggle(state, in) == 3, "to the last step");
	check(toggle(state, out) == 1.5f && close(toggle(state, out), 1.01f) && toggle(state, out) == 0 && toggle(state, out) == 0, "and back");

	// The view is where a shot goes, and shots turn it up for a while.
	raise(ground, arsenal, state);
	run(ground, arsenal, state, {}, 30);
	toggle(state, in, 2);
	const float rest = pitchOf(state.player);
	check(run(ground, arsenal, state, press(), 1).size() == 1 && state.shots[0].from[0] == state.player.position[0] && close(state.shots[0].from[1], state.player.position[1] + rules::kScopeFrom[1]), "a shot from the eye");
	run(ground, arsenal, state, {}, 12);
	const float top = pitchOf(state.player) - rest;
	check(top > 1.4f * 0.01745f && top < 3.1f * 0.01745f, "up by two to three degrees");
	run(ground, arsenal, state, {}, 12);
	check(close(top - (pitchOf(state.player) - rest), 0.2f * 5 * 0.01745f, 2e-3f), "and back by 5 a second");
	run(ground, arsenal, state, {}, 60);
	check(close(pitchOf(state.player), rest, 1e-5f) && state.player.climb == 0, "all the way");
	State usual = state;
	toggle(usual, out);
	run(ground, arsenal, usual, {}, 10);
	run(ground, arsenal, usual, press(), 1);
	run(ground, arsenal, usual, {}, 5);
	check(usual.player.climb == 0 && usual.player.climbing == 0, "not by the first step");

	// Aiming steadily is no target lock.
	State steadily = state;
	Input lock;
	lock.lock = true;
	run(ground, arsenal, steadily, lock, 5);
	check(steadily.player.lockedOn == kNobody && steadily.player.scope == 2, "nobody is locked on");
	// Turning opens the cone less the nearer it is.
	const auto opened = [&](int steps) {
		State s = scene(ground, arsenal, 100, kEnemy, 0);
		run(ground, arsenal, s, {}, 10);
		for (int i = 0; i < steps; ++i) {
			toggle(s, in);
		}
		run(ground, arsenal, s, {.stickX = 255}, 60);
		return s.player.gun.cone;
	};
	check(opened(0) > opened(2) && opened(2) > 6 && close(opened(3), 4.4f), "turning through it");

	// What ends it.
	const auto after = [&](const std::function<void(State &)> &what, int steps = 2) {
		State s = scene(ground, arsenal, 100, kEnemy, 0);
		for (int i = 0; i < steps; ++i) {
			toggle(s, in);
		}
		what(s);
		run(ground, arsenal, s, {}, 2);
		return s.player.scope;
	};
	const auto change = [&](State &s) {
		Input wheel;
		wheel.mode = true;
		run(ground, arsenal, s, wheel, 30);
		wheel.lock = true;
		run(ground, arsenal, s, wheel, 2);
	};
	check(after(change) == 0 && after(change, 1) == 1, "another weapon, but for the first step");
	check(after([&](State &s) { change(s); run(ground, arsenal, s, {}, 120); toggle(s, in, 4); }) == 1, "which the second has alone");
	check(after([](State &s) { s.player.binoculars = true; }) == 0 && after([](State &s) { s.player.health = 0; s.player.scope = 0; s.player.nearer = 0; }) == 0 && after([](State &s) { s.player.acting = Act::Use; s.player.actingLeft = 5; }) == 0, "binoculars, and what is done by hand");
	check(after([&](State &s) { run(ground, arsenal, s, press(), 3); }) == 2 && after([&](State &s) { Input load; load.reload = true; run(ground, arsenal, s, load, 40); }) == 2, "not shots, nor filling the magazine");
	check(after([](State &s) { s.player.scope = 17; s.player.nearer = 9; }) == 0, "a step that this weapon has not");
	State one = scene(ground, arsenal, 100, kEnemy, 0);
	toggle(one, in, 2);
	one.player.pitch = 0.5f;
	toggle(one, out);
	check(one.player.pitch == rules::kPitchRest, "the pitch is at rest again");
}

void testCone() {
	const Ground ground = flat();
	const Arsenal arsenal = makeArsenal();
	State state = scene(ground, arsenal, 100);
	check(close(state.player.gun.cone, 4.4f), "at rest");
	raise(ground, arsenal, state);
	step(ground, kRules, kScatter, arsenal, state, press());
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
	step(ground, kRules, kScatter, arsenal, state, press());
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
	const auto looking = [&](std::int16_t x) {
		state = scene(ground, arsenal, 100);
		Input input;
		input.twoSticks = true;
		input.lookX = x;
		run(ground, arsenal, state, input, 30);
		return state.player.gun.cone - 4.4f;
	};
	// Crouching, a PSP's stick turns by 2.7 degrees in a step all the way aside, and by 0.45 as far as is steady.
	check(close(looking(270), 4.89f, 0.03f) && close(looking(-270), 4.89f, 0.03f) && close(looking(44), 0) && looking(55) > 0 && close(looking(INT16_MIN), 5, 0.01f), "looking with two sticks, as if turning");
	check(close(turning(255), 4.89f, 0.01f) && close(turning(204), 0) && turning(230) > 1.8f && turning(230) < 2.6f, "turning, if it is fast");
	state = scene(ground, arsenal, 100);
	state.player.stance = Stance::Standing;
	step(ground, kRules, kScatter, arsenal, state, {});
	check(close(state.player.gun.cone, 6.6f), "standing");

	// Every shot is in the cone, and they are spread over it.
	Arsenal wide = arsenal;
	for (auto &cone : wide.weapon->cones) {
		cone = {8, 8, 10, 0};
	}
	const Ground empty(std::vector<formats::CollisionPolygon>{});
	state = start(empty, {0, 0, 0}, 0, Stance::Crouching);
	arm(kScatter, wide, state);
	raise(empty, wide, state);
	float widest = 0, sum = 0;
	std::array<int, 4> quarters{};
	constexpr int kShots = 2000;
	for (int i = 0; i < kShots; ++i) {
		state.player.gun.rounds = 30;
		state.player.gun.wait = 0;
		step(empty, kRules, kScatter, wide, state, press());
		const Vector &from = state.shots.front().from, &to = state.shots.front().to;
		// Before its scatter a shot aims from the body at the end of the camera's line of sight.
		const Vector eye = eyeOf(state.player, eyeHeight(state.player));
		const float far = rules::kEyeBack + rules::kSentFarthest;
		const Vector aim{eye[0] - from[0], eye[1] - std::sin(1.7f * 0.0174533f) * far - from[1], eye[2] + std::cos(1.7f * 0.0174533f) * far - from[2]};
		const float x = std::atan2(to[0] - from[0], to[2] - from[2]) - std::atan2(aim[0], aim[2]), y = std::atan2(to[1] - from[1], to[2] - from[2]);
		const Vector way{to[0] - from[0], to[1] - from[1], to[2] - from[2]};
		const auto dot = [](const Vector &a, const Vector &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
		const float off = std::acos(std::min(dot(aim, way) / std::sqrt(dot(aim, aim) * dot(way, way)), 1.0f)) / 0.0174533f;
		widest = std::max(widest, off);
		sum += off;
		++quarters[static_cast<std::size_t>(x > 0) + 2 * static_cast<std::size_t>(y > std::atan2(aim[1], aim[2]))];
		step(empty, kRules, kScatter, wide, state, {});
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
	{
		// Who crouches or lies is hit lower.
		State aimed = scene(ground, arsenal, 130, kEnemy, 0);
		aimed.player.pitch = 0;
		const Vector eye = eyeOf(aimed.player, eyeHeight(aimed.player));
		Person &person = aimed.people[0];
		person.position[0] = eye[0];
		const auto at = [&](Stance stance, float up, float yaw = 0) {
			person.stance = stance;
			person.position[1] = eye[1] - up;
			person.yaw = yaw;
			return aimedAtWhom(ground, kRules, arsenal, aimed).has_value();
		};
		check(at(Stance::Standing, 19) && !at(Stance::Crouching, 19) && at(Stance::Crouching, 12) && !at(Stance::Prone, 12) && at(Stance::Prone, 3), "as high as they are");
		person.position[0] = eye[0] - 9;
		check(at(Stance::Prone, 3, rules::kHalfTurn / 2) && !at(Stance::Prone, 3, 0), "and as long as they lie");
		person.stance = Stance::Standing;
	}
	{
		// Whom the reticle is on.
		State aimed = scene(ground, arsenal, 130, kEnemy, 0);
		aimed.player.pitch = 0;
		const auto on = [&] { return aimedAtWhom(ground, kRules, arsenal, aimed); };
		const Vector eye = eyeOf(aimed.player, eyeHeight(aimed.player));
		aimed.people[0].position[0] = eye[0];
		aimed.people[0].position[1] = eye[1] - rules::kChest;
		check(on() == 0u, "it is on them");
		aimed.people[0].position[0] += 12;
		check(!on(), "beside them");
		aimed.people[0].position[0] -= 12;
		aimed.people[0].asleep = true;
		check(!on(), "not who sleeps");
		aimed.people[0].asleep = false;
		aimed.people[0].health = 0;
		check(!on(), "nor the dead");
	}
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
		step(empty, kRules, kScatter, steady, after, both);
		check(after.shots.size() == 1 && after.shots[0].who == 0 && close(after.people[0].health, 0.849f), "and shots go to them");
		run(empty, steady, after, {}, 1);
		check(after.player.lockedOn == kNobody, "until it is let go of");
	}
	{
		State halfway = state;
		run(ground, arsenal, halfway, hold, 6);
		check(close(std::remainder(halfway.player.yaw, 6.2831853f), off / 2, 0.04f), "in 0.2 s");
		// As in the game, the turn opens the cone as a turn of the stick as fast would, and it closes after.
		State rest = state;
		rest.player.gun.cone = 4.4f;
		run(ground, arsenal, rest, hold, 12);
		check(rest.player.gun.cone > 5.1f && rest.player.gun.cone < 6.1f, "and the cone opens meanwhile");
		run(ground, arsenal, rest, hold, 60);
		check(close(rest.player.gun.cone, 4.4f) && close(rest.player.lockRate, 0, 0.01f), "and closes when they stand still");
	}
	{
		State none = state;
		none.assist = Assist::Off;
		check(close(turned(none, ground), 0), "with the assist off, never");
		State light = state;
		light.assist = Assist::Light;
		check(close(turned(light, ground), 0), "light, not so far aside");
		light.people[0].position = {-30, 0, 130};
		const float to = turned(light, ground);
		State third = light;
		run(ground, arsenal, third, hold, 12);
		check(to < -0.1f && close(std::remainder(third.player.yaw, 6.2831853f), to / 3, 0.03f), "but nearer, three times as slowly");
	}
	const auto not_ = [&](const std::string &what, const std::function<void(State &)> &change, const Ground &on) {
		State other = state;
		change(other);
		check(close(turned(other, on), 0), what);
	};
	not_("not to a villager", [](State &s) { s.people[0].type = kVillager; }, ground);
	not_("nor to who is of no known type", [](State &s) { s.people[0].type = 77; }, ground);
	not_("nor to the dead", [](State &s) { s.people[0].health = 0; }, ground);
	not_("nor to a friend", [](State &s) { s.people[0].side |= kFriend; }, ground);
	not_("nor to who surrendered", [](State &s) { s.people[0].surrendered = true; }, ground);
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
		State still = swapped;
		run(ground, arsenal, swapped, both, 30);
		run(ground, arsenal, still, hold, 30);
		check(close(swapped.player.yaw, still.player.yaw) && close(swapped.player.gun.cone, still.player.gun.cone), "the stick does not turn then, nor open the cone");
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
	formats::Firearms firearms{{rifle()}, {{0, 0.4f, 0, 0}}};
	firearms.ammunition[0].heard = 700;
	firearms.ammunition[0].struck = 250;
	const std::vector<std::uint32_t> side{10, 11, 12, 13};
	Arsenal made = arsenal(characters, firearms, side);
	check(made.bodies.at(14).gun && made.bodies.at(14).gun->heard == 700 && made.bodies.at(14).gun->struck == 250 && made.heard == 700 && made.struck == 250, "how far shots are heard, and their strikes, others' and the player's");
	check(made.weapon && close(made.damage, 35) && made.bodies.size() == 6, "made");
	check(!made.bodies.at(13).hostile && made.bodies.at(14).hostile && !made.bodies.at(15).hostile, "the teams and the unarmed are no targets");
	check(close(made.bodies.at(12).whole[kTorso], 6) && close(made.bodies.at(12).armour[5], 12), "bodies");
	check(made.player.hits == rules::kPlayerArmour && made.bodies.at(14).hits == rules::kTheirArmour, "hits through armour by the rules, the second game's by default");
	Rules firstGame = rules::all();
	firstGame.theirArmour = {1, 0.5f, 1, 0.25f};
	firstGame.playerArmour = {1, 1, 0.65f, 0.25f};
	firstGame.loadout = 2;
	const Arsenal ruled = arsenal(characters, firearms, side, firstGame);
	check(made.weapon->magazines == 10 && ruled.weapon->magazines == 20, "the player's weapon has its record's magazines, or so many times them as the game gives");
	{
		State state;
		arm(kScatter, ruled, state);
		check(state.player.gun.rounds == ruled.weapon->rounds && state.player.gun.reserve == 19 * ruled.weapon->rounds, "and begins with one of them loaded, the rest besides");
	}
	{
		// The first game's load: one weapon of 50 and no second, which counts 20, is 70 of 50 to 150: 0.96 of the top speed.
		formats::Firearms heavy = firearms;
		heavy.weapons[0].weight = 50;
		firstGame.load = rules::Load{50, 150, 0.2f, 50, 20};
		const Arsenal loaded = arsenal(characters, heavy, side, firstGame);
		check(close(loaded.burden, 0.96f) && arsenal(characters, heavy, side).burden == 1, "what the player carries slows them, in a game where it does");
		heavy.weapons[0].weight = 200;
		check(close(arsenal(characters, heavy, side, firstGame).burden, 0.8f), "by at most its share");
		heavy.weapons[0].weight = 0;
		check(arsenal(characters, heavy, side, firstGame).burden == 1, "and nothing under the lightest");
		State state;
		arm(kScatter, loaded, state);
		check(close(state.player.burden, 0.96f), "the player is armed with it");
		firstGame.load.reset();
	}
	check(ruled.player.hits == firstGame.playerArmour && ruled.bodies.at(14).hits == firstGame.theirArmour && ruled.bodies.at(13).hits == firstGame.theirArmour, "or a game's: the player's, and everybody else's");
	// A side that is not the first of the table, as FTB1's: its player first.
	const std::vector<std::uint32_t> later{14, 13};
	const Arsenal elsewhere = arsenal(characters, firearms, later);
	check(!elsewhere.bodies.at(14).hostile && !elsewhere.bodies.at(14).gun && elsewhere.bodies.at(10).hostile && elsewhere.bodies.at(10).gun, "the side is by its types");
	check(close(elsewhere.player.whole[kTorso], 8), "the player is the side's first");
	check(close(arsenal(characters, firearms, {}).player.whole[kTorso], 4) && arsenal(characters, firearms, {}).bodies.at(11).hostile, "no side: the first is the player's, and nobody else is of it");
	formats::Mission mission;
	mission.named.resize(5);
	for (std::uint32_t i = 0; i < 5; ++i) {
		mission.named[i].type = 20 + i % 3;
	}
	mission.team = {1, 2, 4};
	check(sideOf(mission) == std::vector<std::uint32_t>{21, 20, 22}, "a mission's side: its player first, then its teams once each");
	mission.named.clear();
	check(sideOf(mission).empty(), "none named");
	formats::Firearm grenade = rifle(), smoke = rifle(), kit = rifle(), pistol = rifle();
	grenade.name = 20;
	grenade.sort = smoke.sort = formats::kGrenade;
	grenade.magazines = 3;
	grenade.rounds = 1;
	grenade.damage = 1;
	grenade.ammunition = 1;
	smoke.name = 21;
	kit.name = 22;
	kit.sort = formats::kEquipment;
	kit.magazines = 5;
	kit.rounds = 1;
	pistol.name = 2;
	pistol.ammunition = 2;
	formats::Firearms more{{rifle(), pistol, grenade, smoke, kit}, {{0, 0.4f, 0, 0}, {0, 0, 0.7f, 110}, {0, 0.2f, 0, 0}}};
	more.ammunition[0].heard = 700;
	more.ammunition[2].heard = 500;
	more.ammunition[2].struck = 250;
	constexpr std::uint32_t kMedkit = 0xB713A3C2;
	characters.types[0].items = {1, 2, 22, 20};
	check(arsenal(characters, more, side).medkits == 0, "other equipment is no medkit");
	more.weapons[4].name = kMedkit;
	check(useOf(more.weapons[0], more.ammunition[0]) == Use::Gun && useOf(more.weapons[0], more.ammunition[1]) == Use::None && useOf(more.weapons[2], more.ammunition[1]) == Use::Grenade && useOf(more.weapons[4], more.ammunition[0]) == Use::Medkit && useOf(kit, more.ammunition[0]) == Use::None, "what is of use");
	{
		formats::Ammunition round{0, 0, 0.7f, 110};
		check(useOf(rifle(), round) == Use::None, "nothing that goes off without a speed");
		round.speed = 425;
		check(useOf(rifle(), round) == Use::Gun, "a launcher");
		round.speed = 200000;
		check(useOf(rifle(), round) == Use::None, "what is too fast for one");
	}
	characters.types[0].items = {1, 2, kMedkit, 20, 21, 30, 31, 32};
	more.scopes = {{31, {1.5f, 3}}, {32, {8}}, {33, {9}}};
	made = arsenal(characters, more, side);
	check(made.second && made.second->name == 2 && close(made.secondDamage, 17.5f) && made.medkits == 5, "a second weapon and medkits");
	check(made.heard == 700 && made.secondHeard == 500 && made.secondStruck == 250 && made.struck == 0, "how far a shot of each is heard, and its strike, by its ammunition");
	check(made.scope == std::vector{1.5f, 3.0f} && made.secondScope == std::vector{8.0f}, "scopes, each on its weapon");
	check(close(made.grenades[0].points, 98) && close(made.grenades[0].radius, 110) && made.grenades[0].count == 3 && made.grenades[0].name == 20 && made.grenades[1].count == 0, "grenades that go off");
	characters.types[0].items = {1, 2, 20, 20, 20, 20};
	made = arsenal(characters, more, side);
	check(made.grenades[0].count == 3 && made.grenades[1].count == 3, "two kinds at most");
	check(made.scope.empty() && made.secondScope.empty(), "no attachments");
	characters.types[0].items = {1, 2, kMedkit, 21, 20};
	made = arsenal(characters, more, side);
	check(made.grenades[0].count == 0 && made.grenades[1].count == 3, "each has its place");
	{
		// What else goes off: dazzling, gas, and what is not known, smoke and what has next to no blast.
		formats::Firearms other = more;
		other.weapons[3].ammunition = 3;
		other.weapons[3].magazines = 2;
		other.weapons[3].rounds = 1;
		const auto second = [&](float blast, float radius, bool dazzles) {
			other.ammunition.resize(3);
			other.ammunition.push_back({0, 0, blast, radius, 2, dazzles});
			return arsenal(characters, other, side).grenades[0];
		};
		check(second(0, 150, true).dazzles && !second(0, 150, true).gas && second(0, 150, true).count == 2 && close(second(0, 150, true).fuse, 2.05f), "one that dazzles");
		check(second(0, 150, false).gas && !second(0, 150, false).dazzles, "one of gas");
		check(second(0, 0, false).smoke && !second(0, 0, false).gas && second(0, 0, false).count == 2 && !second(0, 150, false).smoke, "one of smoke");
		check(second(0.001f, 110, false).knocks && second(0.001f, 110, false).count == 2 && !second(0.001f, 110, false).gas && !second(0.5f, 110, false).knocks && !second(0, 110, false).knocks, "a stinger");
	}
	check(close(made.player.whole[kTorso], 4) && close(made.player.armour[0], 7), "the player's body");
	characters.types[0].items = {20, 1, 2};
	check(!arsenal(characters, more, side).weapon, "the weapons come first");
	characters.types[0].items = {9};
	check(!arsenal(characters, firearms, side).weapon, "a weapon that is not there");
	characters.types[0].items.clear();
	check(!arsenal(characters, firearms, side).weapon, "none");
	characters.types[0].items = {1};
	firearms.weapons[0].ammunition = 3;
	check(!arsenal(characters, firearms, side).weapon, "ammunition that is not there");
	firearms.weapons[0].ammunition = 0;
	firearms.weapons[0].interval = 0;
	check(!arsenal(characters, firearms, side).weapon, "what does not shoot");
	check(!arsenal({}, {}, side).weapon, "nothing at all");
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
			step(ground, kRules, *state, input);
			step(ground, kRules, kScatter, arsenal, *state, input);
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

namespace {

void testPath() {
	const Ground ground = flat();
	Player player = start(ground, {0, 1, 0}, 0).player;
	check(throwPath(ground, player).empty(), "nothing is held");
	player.hands = Hands::Grenade;
	check(throwPath(ground, player).empty(), "nor held back");
	player.throwing = 0.5f;
	const auto path = throwPath(ground, player);
	check(path.size() > 5 && path.back()[1] < 1 && path.front()[1] > 10 && path.back()[2] > path.front()[2] + 50, "to the ground ahead");
	player.throwing = 1.5f;
	check(throwPath(ground, player).back()[2] > path.back()[2], "farther, held for longer");
	const Ground wall(std::vector<formats::CollisionPolygon>{floorOf(500), {{{500, 0, 40}, {-500, 0, 40}, {-500, 100, 40}, {500, 100, 40}}, 12}});
	check(throwPath(wall, player).back()[2] < 41, "to a wall");
	check(throwPath(Ground(std::vector<formats::CollisionPolygon>{}), player).size() < 60, "or not for ever");
	player.health = 0;
	check(throwPath(ground, player).empty(), "not the dead");
}

void testDazzling() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.grenades[1] = {9, 0, 150, 3, 0, 2, true};
	arsenal.falls.push_back({kCowers, 5.2f, {{0, 0}, {0, 0}}});
	const auto after = [&](float away, float yaw, auto change) {
		State state = scene(ground, arsenal, 130, kEnemy, 0);
		state.people[0].position = {state.player.position[0], 0, state.player.position[2] + 40};
		state.player.yaw = yaw;
		change(state);
		state.thrown = {{1, {state.player.position[0], 1, state.player.position[2] + away}, {}, rules::kStep / 2}};
		step(ground, kRules, kScatter, arsenal, state, {});
		return state;
	};
	const auto same = [](State &) {};
	const State near = after(20, 0, same), far = after(120, 0, same), behind = after(20, rules::kHalfTurn, same);
	check(near.player.dazzle > far.player.dazzle && far.player.dazzle > 0.5f && behind.player.dazzle < near.player.dazzle * 0.6f, "the player, less when far or looking away");
	check(after(160, 0, same).player.dazzle == 0 && near.player.health == 1 && near.blasts.empty(), "not beyond, and it hurts nobody");
	check(near.people[0].flinch == kCowers && close(near.people[0].reels, rules::kCowering, 0.05f) && near.people[0].health == 1, "an enemy cowers");
	check(after(20, 0, [](State &s) { s.people[0].asleep = true; }).people[0].reels == 0 && after(20, 0, [](State &s) { s.people[0].surrendered = true; }).people[0].reels == 0, "not who sleeps or gave up");
	int given = 0;
	for (std::uint64_t i = 1; i <= 40; ++i) {
		given += after(20, 0, [&](State &s) { s.people[0].mind.alarmed = true; s.random = i * 0x9E3779B97F4A7C15; }).people[0].surrendered ? 1 : 0;
	}
	check(given > 8 && given < 32, "some who fight give up");
	State state = near;
	for (int i = 0; i < 400; ++i) {
		step(ground, kRules, kScatter, arsenal, state, {});
	}
	check(state.player.dazzle == 0 && state.people[0].flinch == Clip::None, "and it passes");
	// How long until it goes off is its own.
	State thrown = scene(ground, arsenal, 130, kEnemy, 0);
	thrown.player.hands = Hands::OtherGrenade;
	thrown.player.grenades = {3, 3};
	Input hold;
	hold.fire = true;
	run(ground, arsenal, thrown, hold, 10);
	run(ground, arsenal, thrown, {}, 3);
	check(thrown.thrown.size() == 1 && thrown.thrown[0].left < 2 && thrown.thrown[0].left > 1.8f, "its fuse");
}

void testGas() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.grenades[1] = {9, 0, 150, 2, 0, 4, false, true};
	State state = scene(ground, arsenal, 130, kEnemy, 0);
	state.people[0].position = {state.player.position[0], 0, state.player.position[2] + 40};
	state.thrown = {{1, {state.player.position[0], 1, state.player.position[2] + 20}, {}, rules::kStep / 2}};
	const auto go = [&](float seconds) {
		for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
			step(ground, kRules, kScatter, arsenal, state, {});
		}
	};
	go(0.5f);
	check(state.clouds.size() == 1 && state.people[0].flinch == Clip::None && state.thrown.empty() && state.blasts.empty(), "gas comes out");
	go(1.5f);
	check(state.people[0].flinch == kCoughs && !state.people[0].surrendered, "and reaches them");
	State away = state;
	go(5);
	check(state.people[0].surrendered && state.people[0].health == 1 && state.player.health == 1, "who then gives up, and nobody is hurt");
	go(10);
	check(state.clouds.empty(), "it goes");
	state = away;
	state.people[0].flinch = Clip::None;
	state.people[0].reels = 0;
	state.people[0].position[2] += 200;
	go(6);
	check(!state.people[0].surrendered, "not so far away");
	state = away;
	state.people[0].health = 0;
	go(6);
	check(!state.people[0].surrendered, "nor the dead");
}

void testThrown() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	const auto struck = [&](bool known, auto change, int steps, auto each) {
		Arsenal with = arsenal;
		for (const Clip clip : {kBlown[0], kBlown[1], kBlownDown[0], kBlownDown[1], kGetsUp[0], kGetsUp[1]}) {
			if (known) {
				with.falls.push_back({clip, 2, {{0, 0}, {0, 0}}});
			}
		}
		State state = scene(ground, with, 130, kEnemy, 0);
		Person &person = state.people[0];
		person.position = {0, 0, 300};
		person.yaw = rules::kHalfTurn / 2;
		person.reels = 1.6f;
		change(person);
		throwBack(person, {0, 0, 290});
		for (int i = 0; i < steps; ++i) {
			step(ground, kRules, kScatter, with, state, {});
			each(state.people[0]);
		}
		return state.people[0];
	};
	const auto nothing = [](Person &) {};
	float high = 0;
	std::vector<Clip> seen;
	const Person up = struck(true, nothing, 240, [&](Person &person) {
		high = std::max(high, person.position[1]);
		if (person.flinch != Clip::None && (seen.empty() || seen.back() != person.flinch)) {
			seen.push_back(person.flinch);
		}
	});
	check(high > 4 && high < 5 && std::abs(up.position[2] - 337) < 3 && up.position[1] == 0 && up.health == 1, "thrown as far as by a blast, unhurt: " + std::to_string(up.position[2]));
	check(seen == std::vector<Clip>{kBlown[1], kBlownDown[1], kGetsUp[1]} && up.flinch == Clip::None && up.reels == 0 && up.blown == Vector{}, "and gets up");
	seen.clear();
	const Person ahead = struck(true, [](Person &person) { person.yaw = 0.4f; }, 240, [&](Person &person) {
		if (person.flinch != Clip::None && (seen.empty() || seen.back() != person.flinch)) {
			seen.push_back(person.flinch);
		}
	});
	check(seen == std::vector<Clip>{kBlown[0], kBlownDown[0], kGetsUp[0]} && ahead.yaw == 0.4f && ahead.position[2] > 330, "from behind, ahead, and does not turn");
	const Person turned = struck(true, nothing, 30, nothing);
	check(std::abs(std::remainder(turned.yaw, 2 * rules::kHalfTurn)) > rules::kHalfTurn / 2 + 0.5f, "turning to where it came from");
	check(struck(true, nothing, 60, nothing).reels > 1, "for a while");
	check(struck(false, nothing, 60, nothing).position[2] == 300 && struck(false, nothing, 60, nothing).blown == Vector{}, "not where the clips are not known");
	check(struck(true, [](Person &person) { person.restrained = true; }, 60, nothing).position[2] == 300, "nor the restrained");
	const Person dead = struck(true, [](Person &person) { person.health = 0; }, 60, nothing);
	check(dead.position[2] == 300, "nor the dead");
}

void testKnocked() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.grenades[1] = arsenal.grenades[0];
	arsenal.grenades[1].knocks = true;
	const auto go = [&](bool known, float away, auto change) {
		Arsenal with = arsenal;
		for (const Clip clip : {kBlown[0], kBlown[1], kBlownDown[0], kBlownDown[1], kGetsUp[0], kGetsUp[1]}) {
			if (known) {
				with.falls.push_back({clip, 2, {{0, 0}, {0, 0}}});
			}
		}
		State state = scene(ground, with, 300, kEnemy, 0);
		state.people.clear();
		state.player.armour = {};
		state.player.position = {0, 0, 0};
		state.player.yaw = 0;
		change(state.player);
		state.thrown = {{1, {0, 0.5f, away}, {}, rules::kStep / 2}};
		struct Seen {
			std::vector<Clip> clips;
			float high = 0, gone = 0;
			int down = 0;
		} out;
		for (int i = 0; i < 260; ++i) {
			Input input;
			input.stickY = 0;
			step(ground, kRules, state, input);
			step(ground, kRules, kScatter, with, state, input);
			check(load(save(state, {}), {}) == state, "saved");
			out.high = std::max(out.high, state.player.position[1]);
			if (state.player.reels > 0) {
				++out.down;
				out.gone = std::hypot(state.player.position[0], state.player.position[2]);
				if (out.clips.empty() || out.clips.back() != state.player.flinch) {
					out.clips.push_back(state.player.flinch);
				}
			}
		}
		check(state.player.flinch == Clip::None && state.player.grounded && state.player.health > 0, "up again");
		check(!with.grenades[1].knocks || state.player.health == 1, "unhurt by a stinger");
		check(std::hypot(state.player.position[0], state.player.position[2]) > 10, "and goes on");
		return out;
	};
	const auto nothing = [](Player &) {};
	const auto near = go(true, 20, nothing);
	check(near.high > 4 && near.high < 5 && near.gone < 2 && near.down > 140 && near.down < 165, "up and down where they are: " + std::to_string(near.down));
	check(near.clips == std::vector<Clip>{kBlown[1], kBlownDown[1], kGetsUp[1]}, "backwards");
	check(go(true, -20, nothing).clips == std::vector<Clip>{kBlown[0], kBlownDown[0], kGetsUp[0]}, "ahead");
	check(go(true, 45, nothing).down == 0 && go(false, 20, nothing).down == 0, "not from so far, nor without clips");
	check(go(true, 20, [](Player &player) { player.stance = player.next = Stance::Prone; }).down == 0, "nor who lies");
	// By a blast, which they live through: away from it too.
	arsenal.grenades[1] = {2, 1, 110, 1};
	arsenal.player = arsenal.bodies[kEnemy];
	const auto blown = go(true, 20, nothing);
	check(blown.down > 140 && blown.gone > 25 && blown.gone < 45 && blown.clips.size() == 3, "and away from a blast: " + std::to_string(blown.gone));
}

void testStinger() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.grenades[1] = {9, 0.1f, 110, 2, 0, 2.5f, false, false, false, true};
	for (const Clip clip : {kBlown[0], kBlown[1], kBlownDown[0], kBlownDown[1], kGetsUp[0], kGetsUp[1]}) {
		arsenal.falls.push_back({clip, 2, {{0, 0}, {0, 0}}});
	}
	const auto after = [&](float z, const Ground &on, int steps) {
		State state = scene(on, arsenal, 130, kEnemy, 0);
		state.people[0].position = {0, 0, z};
		state.thrown = {{1, {0, 1, 300}, {}, rules::kStep / 2}};
		for (int i = 0; i < steps; ++i) {
			step(on, kRules, kScatter, arsenal, state, {});
		}
		check(state.blasts.empty() && state.player.health == 1 && state.people[0].health == 1, "hurts nobody");
		return state.people[0];
	};
	check(after(320, ground, 60).position[2] > 330 && after(320, ground, 60).position[2] < 336, "knocked down, 13 away");
	check(after(320, ground, 30).reels > 1 && after(320, ground, 240).reels == 0, "and up again");
	check(after(280, ground, 60).position[2] < 270, "to either side");
	check(after(345, ground, 60).position[2] == 345, "not from far");
	check(after(320, flat({wall(310, 0, 100)}), 60).position[2] == 320, "nor through a wall");
}

void testSmoke() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.grenades[1] = {9, 0, 0, 2, 0, 5, false, false, true};
	State state = scene(ground, arsenal, 130, kEnemy, 0);
	state.people[0].position = {0, 0, 300};
	state.thrown = {{1, {0, 1, 300}, {}, rules::kStep / 2}};
	const auto go = [&](float seconds) {
		for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
			step(ground, kRules, kScatter, arsenal, state, {});
		}
	};
	go(0.1f);
	check(state.clouds.size() == 1 && state.clouds[0].smoke && state.blasts.empty() && state.thrown.empty(), "smoke comes out");
	check(throughSmoke(state, {0, 10, 100}, {0, 10, 500}) && throughSmoke(state, {0, 10, 300}, {0, 10, 310}) && throughSmoke(state, {90, 10, 100}, {90, 10, 500}) && throughSmoke(state, {0, 10, 300}, {0, 10, 300}), "through it and in it");
	check(!throughSmoke(state, {0, 10, 100}, {0, 10, 190}) && !throughSmoke(state, {110, 10, 100}, {110, 10, 500}), "not before it, nor beside it");
	go(5);
	check(state.people[0].flinch == Clip::None && !state.people[0].surrendered && state.people[0].health == 1, "it does nobody anything");
	State gas = state;
	gas.clouds[0].smoke = false;
	check(!throughSmoke(gas, {0, 10, 100}, {0, 10, 500}), "gas is seen through");
	go(9);
	check(state.clouds.size() == 1, "it hangs");
	go(1);
	check(state.clouds.empty() && !throughSmoke(state, {0, 10, 100}, {0, 10, 500}), "and goes");
}

void testFlinches() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	for (const Clip clip : kFlinches) {
		arsenal.falls.push_back({clip, 1.6f, {{0, 0}, {0, 0}, {0, 0}, {0, 0}}});
	}
	Person person;
	person.health = 1;
	std::uint64_t random = 3;
	const auto after = [&](std::size_t part, auto change) {
		Person one = person;
		change(one);
		flinch(arsenal, one, part, random);
		return one;
	};
	const auto same = [](Person &) {};
	check(after(kTorso, same).reels == rules::kReels && after(kTorso, same).flinch == Clip::None, "a hit on the torso only holds them up");
	const Person head = after(kHead, same), leg = after(4, same);
	check(std::ranges::contains(kFlinches, head.flinch) && close(head.reels, 0.9f) && std::ranges::contains(kFlinches, leg.flinch), "others have them flinch");
	check(after(4, [](Person &one) { one.mind.going = true; }).flinch == Clip::None && after(4, [](Person &one) { one.stance = Stance::Crouching; }).flinch == Clip::None, "only who stands");
	check(after(4, [](Person &one) { one.health = 0; }).reels == 0 && after(kTorso, [](Person &one) { one.restrained = true; }).reels == 0 && after(4, [](Person &one) { one.side = kMateSide; }).reels == 0, "nor the dead, the restrained or the teammate");
	Person going = head;
	going.reels = 0.3f;
	const Person before = going;
	flinch(arsenal, going, kTorso, random);
	check(going == before, "one that goes on does");
	State state = start(ground, {200, 1, 200}, 0);
	state.people = {head};
	for (int i = 0; i < 30; ++i) {
		step(ground, kRules, kScatter, arsenal, state, {});
	}
	check(close(state.people[0].flinched, 0.5f, 0.02f) && state.people[0].flinch == head.flinch, "for a while");
	for (int i = 0; i < 30; ++i) {
		step(ground, kRules, kScatter, arsenal, state, {});
	}
	check(state.people[0].flinch == Clip::None && state.people[0].flinched == 0 && state.people[0].reels == 0, "and no longer");
	state.people = {head};
	state.people[0].health = 0;
	step(ground, kRules, kScatter, arsenal, state, {});
	check(state.people[0].flinch == Clip::None, "not who dies");
	arsenal.falls.clear();
	check(after(kHead, same).reels == 0, "not without the disc's");
}

void testFalls() {
	const Ground ground(std::vector<formats::CollisionPolygon>{{{{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}}, 12},
															   {{{500, 0, -8}, {-500, 0, -8}, {-500, 100, -8}, {500, 100, -8}}, 12}, {{{-500, 0, -8}, {500, 0, -8}, {500, 100, -8}, {-500, 100, -8}}, 12}});
	Arsenal arsenal;
	// Back by 12 in the first quarter, then there.
	for (const Clip clip : kFalls) {
		arsenal.falls.push_back({clip, 1.6f, {{0, 0}, {0, 12}, {0, 12}, {0, 12}}});
	}
	arsenal.falls.push_back({kFallsOfLimb[0], 1.6f, {{0, 0}, {0, 12}, {0, 12}, {0, 12}}});
	arsenal.falls.push_back({kFallsCrouching[1], 1.6f, {{0, 0}, {0, 0}}});
	arsenal.falls.push_back({kFallsOfHead[0], 1.6f, {{0, 0}, {3, 0}, {3, 0}, {3, 0}}});
	const auto dead = [&](std::array<float, kParts> parts, const Vector &at, float yaw, int steps) {
		State state = start(ground, {200, 1, 200}, 0);
		Person person;
		person.position = at;
		person.yaw = yaw;
		person.health = 0;
		person.parts = parts;
		state.people = {person};
		state.random = 5;
		for (int i = 0; i < steps; ++i) {
			step(ground, kRules, kScatter, arsenal, state, {});
		}
		return state;
	};
	const auto near = [](float a, float b) { return std::abs(a - b) < 0.6f; };
	std::set<std::uint16_t> seen;
	State state = dead({}, {0, 0, 100}, 0, 1);
	check(std::ranges::contains(kFalls, state.people[0].death) && state.people[0].dying > 0, "begins to fall");
	state = dead({}, {0, 0, 100}, 0, 200);
	check(near(state.people[0].position[2], 88) && near(state.people[0].position[0], 0) && near(state.people[0].dying, 1.6f), "backwards, and stays");
	state = dead({}, {0, 0, 100}, rules::kHalfTurn / 2, 200);
	check(near(state.people[0].position[0], -12) && near(state.people[0].position[2], 100), "as they face");
	state = dead({}, {0, 0, 8}, 0, 200);
	check(state.people[0].position[2] > -8 + 2, "not through a wall");
	state = dead({0, 7, 7, 0, 7, 7}, {0, 0, 100}, 0, 200);
	bool own = false;
	for (std::uint64_t random = 1; random <= 40; ++random) {
		State of = dead({0, 7, 7, 0, 7, 7}, {0, 0, 100}, 0, 0);
		of.random = random * 0x9E3779B97F4A7C15;
		for (int i = 0; i < 200; ++i) {
			step(ground, kRules, kScatter, arsenal, of, {});
		}
		const bool mine = of.people[0].death == kFallsOfHead[0];
		own = own || mine;
		check(std::abs(of.people[0].position[0] - (mine ? -3.0f : 0.0f)) < 0.6f, "goes as its fall does");
	}
	check(own, "of a head, those that are known");
	const auto lower = [&](Stance stance) {
		State of = dead({}, {0, 0, 100}, 0, 0);
		of.people[0].stance = stance;
		for (int i = 0; i < 30; ++i) {
			step(ground, kRules, kScatter, arsenal, of, {});
		}
		return of.people[0];
	};
	check(lower(Stance::Crouching).death == kFallsCrouching[1], "who crouches, another");
	check(lower(Stance::Prone).death == Clip::None && lower(Stance::Prone).position[2] == 100, "who lies stays so");
	// The teammate falls by its own clip where the disc has it, crouching too; without it, as anyone does.
	const auto mate = [&](bool has, Stance stance) {
		Arsenal with = arsenal;
		with.mate = 0xAB1E;
		if (has) {
			with.falls.push_back({kMateKilled, 4.2f, {{0, 0}, {0, 11}, {0, 11}}});
		}
		State of = start(ground, {200, 1, 200}, 0);
		Person one;
		one.name = with.mate;
		one.position = {0, 0, 100};
		one.health = 0;
		one.stance = stance;
		Person other = one;
		other.name = 0x99;
		other.position = {50, 0, 100};
		of.people = {one, other};
		for (int i = 0; i < 300; ++i) {
			step(ground, kRules, kScatter, with, of, {});
		}
		return of;
	};
	const State killed = mate(true, Stance::Standing);
	check(killed.people[0].death == kMateKilled && near(killed.people[0].position[2], 89), "the teammate by its own fall, as far as it goes");
	check(std::ranges::contains(kFalls, killed.people[1].death), "nobody else");
	check(mate(true, Stance::Crouching).people[0].death == kMateKilled, "crouching too");
	check(std::ranges::contains(kFalls, mate(false, Stance::Standing).people[0].death), "a disc without it: as anyone");
	state = dead({7, 7, 7, 0, 0, 7}, {0, 0, 100}, 0, 1);
	int legs = 0;
	for (std::uint64_t random = 1; random <= 40; ++random) {
		state.people[0].death = Clip::None;
		state.random = random * 0x9E3779B97F4A7C15;
		step(ground, kRules, kScatter, arsenal, state, {});
		legs += state.people[0].death == kFallsOfLimb[0] ? 1 : 0;
	}
	check(legs > 22 && legs < 40, "of a leg, mostly one");
	check(dead({7, 7, 7, 0, 0, 7}, {0, 0, 100}, 0, 200) == dead({7, 7, 7, 0, 0, 7}, {0, 0, 100}, 0, 200), "the same again");
	state = dead({}, {0, 0, 100}, 0, 30);
	state.people[0].health = 1;
	step(ground, kRules, kScatter, arsenal, state, {});
	check(state.people[0].death == Clip::None && state.people[0].dying == 0, "up again");
	state.player.health = 0;
	state.player.parts = {};
	const Vector there = state.player.position;
	step(ground, kRules, kScatter, arsenal, state, {});
	check(std::ranges::contains(kFalls, state.player.death) && state.player.position == there, "the player too, where they are");
	state = dead({}, {0, 0, 100}, 0, 1);
	arsenal.falls.clear();
	const State without = dead({}, {0, 0, 100}, 0, 100);
	check(without.people[0].death == Clip::None && without.people[0].position[2] == 100, "not without the disc's");
	state.people[0].death = Clip::Fall1;  // which the disc has no fall of
	step(ground, kRules, kScatter, arsenal, state, {});
	check(state.people[0].position[2] > 80, "one that there is not");
}

}  // namespace

// From a supply drop: what the new arsenal has, full, and the body as it was.
void testRearm() {
	const Ground ground = flat({});
	Arsenal arsenal = makeArsenal();
	State state = scene(ground, arsenal, 900);
	state.player.gun.rounds = 3;
	state.player.gun.reserve = 0;
	state.player.grenades = {0, 0};
	state.player.parts[0] = 1;
	state.player.hands = Hands::Grenade;
	state.player.second = true;
	if (!state.people.empty()) {
		state.people[0].parts[1] = 2;
	}
	Arsenal other = arsenal;
	other.rounds[2] = {75, 500, 150, 2};
	other.rounds[2].speed = 1500;
	rearm(kScatter, other, state);
	State fresh = scene(ground, other, 900);
	check(state.player.gun == fresh.player.gun && state.player.grenades == fresh.player.grenades && state.player.rockets == 2, "full loads of the new");
	check(state.player.parts[0] == 1 && (state.people.empty() || state.people[0].parts[1] == 2), "the body as it was");
	check(state.player.hands == Hands::First && !state.player.second, "the first weapon in the hands");
}

// Claymores among the equipment: chosen by square on the wheel, each press kneels and lays one at the feet.
void testMines() {
	const Ground ground = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.mines = 2;
	State state = scene(ground, arsenal, 900);
	state.people.clear();
	state.player.stance = Stance::Standing;
	check(state.player.mines == 2, "carried");
	// Laying is an act, which sim::act counts down.
	const Story story;
	const auto both = [&](const Input &input, int steps) {
		for (int i = 0; i < steps; ++i) {
			step(ground, kRules, kScatter, arsenal, state, input);
			act(ground, kRules, story, state, input);
		}
	};
	Input wheel;
	wheel.mode = true;
	both(wheel, static_cast<int>(rules::kModeHeld / rules::kStep) + 2);
	wheel.reload = true;
	both(wheel, 1);
	both({}, static_cast<int>(rules::kSwap / rules::kStep) + 2);
	check(state.player.hands == Hands::Mine, "square chooses them");
	state.player.yaw = 0.5f;
	const Vector feet = state.player.position;
	both(press(), 1);
	check(state.player.acting == Act::Mine && state.mines.empty(), "a press kneels");
	check(eyeHeight(state.player) == eyeHeight(Stance::Crouching), "and the view goes down");
	check(load(save(state, {}), {}) == state, "saved while laying");
	both({}, static_cast<int>(rules::kLaying / rules::kStep) - 3);
	check(state.mines.empty(), "nothing yet");
	both({}, 5);
	check(state.mines.size() == 1 && state.mines[0].at == feet && state.mines[0].yaw == 0.5f && state.player.mines == 1 && state.player.acting == Act::None, "one at the feet, facing where they looked");
	check(load(save(state, {}), {}) == state, "saved");
	both(press(), 1);
	both({}, static_cast<int>(rules::kLaying / rules::kStep) + 2);
	check(state.mines.size() == 2 && state.player.mines == 0 && state.player.hands == Hands::Mine, "after the last still in the hands");
	both(press(), 1);
	check(state.player.acting == Act::None, "and none to lay");
	both({}, 600);
	check(state.mines.size() == 2 && state.blasts.empty(), "nothing sets them off");
	formats::Firearm claymore = rifle();
	claymore.sort = formats::kEquipment;
	claymore.name = 0x2C1FB1CD;
	check(useOf(claymore, {}) == Use::Mine, "known by its name");
}

// FTB1's model (docs/re/missions-ftb1.md): a crouched M4A1's numbers, made up as the spec lays them out.
void testAccuracyScatter() {
	const AccuracyScatter scatter;
	formats::Firearm weapon;
	weapon.accuracy = {0.8f, 0.9f};
	weapon.wander = 0.5f;
	weapon.cones[1] = {.base = 1, .most = 25, .recovery = 30, .kick = 7, .opens = 60};
	const Stance crouched = Stance::Crouching;
	Gun gun;
	gun.cone = scatter.rest(weapon, crouched);
	check(close(gun.cone, 1), "FTB1: at rest, the rest byte's quarter");
	// Moving all out aims at half the way to the most, and opens towards it by its pace, a step at a time.
	scatter.follow(weapon, crouched, {1, 0, std::nullopt}, gun);
	check(close(gun.cone, 2), "FTB1: opens by its pace");
	for (int i = 0; i < 60; ++i) {
		scatter.follow(weapon, crouched, {1, 0, std::nullopt}, gun);
	}
	check(close(gun.cone, 13), "FTB1: stops at rest + (most - rest) / 2");
	for (int i = 0; i < 60; ++i) {
		scatter.follow(weapon, crouched, {1, 1, std::nullopt}, gun);
	}
	check(close(gun.cone, 1 + 24 * 0.8f), "FTB1: turning too adds 0.3 of the way");
	scatter.follow(weapon, crouched, {}, gun);
	check(close(gun.cone, 1 + 24 * 0.8f - 0.5f) && gun.settle == 0, "FTB1: closes by its pace with no wait");
	gun.cone = 1;
	scatter.kick(weapon, crouched, gun);
	check(close(gun.cone, 8), "FTB1: a shot adds its kick as it is");
	gun.cone = 24;
	scatter.kick(weapon, crouched, gun);
	check(close(gun.cone, 25), "FTB1: never past the most");
	// A shot from rest goes at most 13 degrees times what the weapon misses by, each way; an open cone adds to that.
	constexpr float kDeg = rules::kHalfTurn / 180;
	const auto widest = [&](float cone) {
		Gun at;
		at.cone = cone;
		std::uint64_t random = 7;
		float most = 0;
		for (int i = 0; i < 4000; ++i) {
			const auto aside = scatter.aside(weapon, crouched, at, random);
			most = std::max({most, std::abs(std::atan(aside[0])), std::abs(std::atan(aside[1]))});
		}
		return most / kDeg;
	};
	const float atRest = widest(1), open = widest(25);
	check(atRest <= 13 * 0.2f + 1e-3f && atRest > 13 * 0.1f, "FTB1: at rest, by the weapon's accuracy");
	check(open <= 13 * 0.7f + 1e-3f && open > 13 * 0.6f, "FTB1: the open cone adds the weapon's wander");
	std::uint64_t one = 99, two = 99;
	check(scatter.aside(weapon, crouched, gun, one) == scatter.aside(weapon, crouched, gun, two) && one == two, "FTB1: the same seed, the same shot");
	// Through the whole step, with no if of a game: the model is what decides.
	const ConeScatter ftb2;
	check(ftb2.rest(weapon, crouched) != scatter.rest(weapon, crouched), "two models, two rests");
}

int main() {
	testRearm();
	testFalls();
	testFlinches();
	testDazzling();
	testGas();
	testSmoke();
	testKnocked();
	testThrowFrom();
	testRockets();
	testMines();
	testRounds();
	testStinger();
	testThrown();
	testPath();
	testFiring();
	testModes();
	testWheel();
	testMedkit();
	testGrenades();
	testReloading();
	testHurting();
	testHitting();
	testScopes();
	testCone();
	testAccuracyScatter();
	testLock();
	testArsenal();
	testAgain();
	return failures == 0 ? 0 : 1;
}
