#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "sim/ai.h"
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

constexpr std::uint32_t kEnemy = 5, kVillager = 6, kUnarmed = 7;
constexpr float kPi = rules::kHalfTurn;

// With a wall across x at z, both sides of it, if there is one.
Ground flat(float wall = 0) {
	std::vector<formats::CollisionPolygon> out{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	if (wall != 0) {
		out.push_back({{{500, 0, wall}, {-500, 0, wall}, {-500, 200, wall}, {500, 200, wall}}, 12});
		out.push_back({{{-500, 0, wall}, {500, 0, wall}, {500, 200, wall}, {-500, 200, wall}}, 12});
	}
	return Ground(out);
}

Arsenal makeArsenal() {
	Arsenal out;
	out.player = {{7, 7, 7, 210, 7, 7}, {}, false, {}};
	const Arsenal::Gun gun{42, 450, 800, 0.1f};
	out.bodies[kEnemy] = {{7, 7, 7, 140, 7, 7}, {}, true, gun};
	out.bodies[kVillager] = {{7, 7, 7, 140, 7, 7}, {}, false, {}};
	out.bodies[kUnarmed] = {{7, 7, 7, 140, 7, 7}, {}, true, {}};
	return out;
}

// The player at the middle; someone at a place, looking some way. Those who look at 180 degrees look at lower z.
Person someone(float x, float z, float degrees, std::uint32_t type = kEnemy) {
	Person out;
	out.type = type;
	out.position = {x, 0, z};
	out.yaw = degrees * kPi / 180;
	out.asleep = false;
	return out;
}

State scene(const Ground &ground, std::vector<Person> people) {
	State state = start(ground, {0, 1, 0}, 0);
	state.people = std::move(people);
	arm(makeArsenal(), state);
	return state;
}

float facing(const State &state, std::size_t who = 0) { return state.people[who].yaw * 180 / kPi; }
bool faces(const State &state, float degrees, std::size_t who = 0) { return std::abs(std::remainder(facing(state, who) - degrees, 360.0f)) < 3; }

// Steps until something is so, or -1.
template <typename What>
int until(const Ground &ground, State &state, int most, const What &what) {
	const Arsenal arsenal = makeArsenal();
	for (int i = 1; i <= most; ++i) {
		state.shots.clear();
		state.blasts.clear();
		think(ground, arsenal, state);
		if (what(state)) {
			return i;
		}
	}
	return -1;
}

bool alarmed(const State &state) { return state.people[0].mind.alarmed; }
bool never(const State &) { return false; }

void testSight() {
	const Ground open = flat();
	const auto noticed = [&](const Ground &ground, Person person, int most = 180) {
		State state = scene(ground, {person});
		return until(ground, state, most, alarmed);
	};
	check(noticed(open, someone(0, 30, 180)) > 0 && noticed(open, someone(0, 30, 180)) < 8, "near, at once");
	const int far = noticed(open, someone(0, 119, 180));
	check(far > 25 && far < 36, "farther, in half a second");
	check(noticed(open, someone(0, 160, 180)) > 0 && noticed(open, someone(0, 180, 180)) < 0, "up to a distance");
	check(noticed(open, someone(0, 60, 180 + 57)) > 0 && noticed(open, someone(0, 60, 180 - 57)) > 0, "to both sides");
	check(noticed(open, someone(0, 60, 180 + 64)) < 0 && noticed(open, someone(0, 60, 180 - 64)) < 0 && noticed(open, someone(0, 60, 0)) < 0, "but no farther");
	check(noticed(flat(30), someone(0, 60, 180)) < 0, "not through walls");
	check(noticed(open, someone(0, 60, 180, kVillager)) < 0, "villagers do not care");
	check(noticed(open, someone(0, 60, 180, kUnarmed)) > 0, "those with nothing that shoots do");
	Person person = someone(0, 60, 180);
	person.health = 0;
	check(noticed(open, person) < 0, "nor the dead");
	person = someone(0, 60, 180);
	person.restrained = true;
	check(noticed(open, person) < 0, "nor the restrained");
	person = someone(0, 60, 180);
	person.asleep = true;
	check(noticed(open, person) > 0, "this near nobody sleeps");

	State state = scene(open, {someone(0, 60, 180)});
	state.player.health = 0;
	check(until(open, state, 180, alarmed) < 0, "nor is who is dead noticed");
	// A glance is not enough.
	state = scene(open, {someone(0, 119, 180)});
	check(until(open, state, 20, alarmed) < 0, "a glance");
	state.people[0].yaw = 0;
	(void)until(open, state, 1, never);
	state.people[0].yaw = kPi;
	check(until(open, state, 20, alarmed) < 0, "and another");
	// Forgets after a while out of sight.
	const Ground wall = flat(30);
	state = scene(open, {someone(0, 60, 180)});
	(void)until(open, state, 60, alarmed);
	check(until(wall, state, 590, [](const State &s) { return !alarmed(s); }) < 0, "still looking");
	check(until(wall, state, 20, [](const State &s) { return !alarmed(s); }) > 0 && state.people[0].mind.burst == 0, "then not any more");
	state.people[0].yaw = kPi;
	check(until(wall, state, 300, [](const State &s) { return !s.shots.empty(); }) < 0, "and does not shoot");
}

void testTurning() {
	const Ground open = flat(), wall = flat(30);
	const auto turned = [&](const auto &change, int steps = 40) {
		State state = scene(wall, {someone(0, 100, 0)});
		const Arsenal arsenal = makeArsenal();
		for (int i = 0; i < steps; ++i) {
			state.shots.clear();
			state.blasts.clear();
			change(state);
			think(wall, arsenal, state);
		}
		return facing(state);
	};
	const auto round = [](float degrees) { return std::abs(std::abs(degrees) - 180) < 3; };
	check(std::abs(turned([](State &) {}, 180)) < 0.1f, "a quiet player is not noticed");
	check(round(turned([](State &s) { s.shots = {{}}; })), "shots are heard through walls");
	check(round(turned([](State &s) { s.people[0].position[2] = 220; s.shots = {{}}; })), "to 220");
	check(std::abs(turned([](State &s) { s.people[0].position[2] = 320; s.shots = {{}}; })) < 0.1f, "not to 320");
	check(std::abs(turned([](State &s) { s.player.velocity = {0, 60}; })) < 0.1f, "steps not to 100");
	check(round(turned([](State &s) { s.people[0].position[2] = 15; s.people[0].position[0] = 0; s.player.velocity = {0, 60}; })), "but to 15");
	check(std::abs(turned([](State &s) { s.people[0].position[2] = 15; })) < 0.1f, "if there are any");
	check(std::abs(turned([](State &s) { s.blasts = {{60, 0, 100}}; }) - 90) < 3, "a blast");
	check(std::abs(turned([](State &s) { s.blasts = {{80, 0, 100}}; })) < 0.1f, "not a far one");
	check(std::abs(turned([](State &s) { s.player.health = 0; s.shots = {{}}; })) < 0.1f, "not from the dead");

	// One tells others, through walls.
	const auto told = [&](Person other) {
		State state = scene(open, {someone(0, 60, 180), other});
		(void)until(open, state, 60, [](const State &) { return false; });
		return state;
	};
	State state = told(someone(200, 60, 0));
	check(faces(state, -90, 1) && !state.people[1].mind.alarmed, "turns to who tells, but is not alarmed");
	check(faces(told(someone(300, 60, 0)), 0, 1), "not from so far");
	check(faces(told(someone(200, 60, 0, kVillager)), 0, 1), "nor villagers");
	state = scene(open, {someone(0, 60, 0), someone(200, 60, 0)});
	(void)until(open, state, 60, never);
	check(faces(state, 0, 1), "nobody tells, nobody turns");

	// Someone falls.
	const auto watching = [&](float degrees, const Ground &ground) {
		State fallen = scene(ground, {someone(0, 300, degrees), someone(0, 328, 0)});
		fallen.people[1].health = 0;
		(void)until(ground, fallen, 120, never);
		const float before = facing(fallen);
		(void)until(ground, fallen, 300, never);
		return std::pair{std::remainder(before - degrees, 360.0f), std::abs(std::remainder(facing(fallen) - degrees, 360.0f))};
	};
	check(std::abs(watching(0, open).first) < 0.1f && std::abs(watching(0, open).second - 180) < 3, "turns round, a while later");
	check(watching(180, open).second < 0.1f, "not if it is behind");
	check(watching(0, flat(310)).second < 0.1f, "nor behind a wall");
}

void testShooting() {
	const Ground open = flat();
	const auto first = [&](float away) {
		State state = scene(open, {someone(0, away, 180)});
		return until(open, state, 400, [](const State &s) { return !s.shots.empty(); });
	};
	check(first(30) > 5 && first(30) < 18, "at once, near");
	check(first(90) > 60 && first(90) < 180, "later, farther away");
	State state = scene(open, {someone(0, 60, 180)});
	std::vector<int> at;
	int hits = 0, misses = 0;
	for (int i = 0; i < 1800 && state.player.health > 0; ++i) {
		const float before = state.player.health;
		state.player.armour = {};
		const int when = until(open, state, 1, [](const State &s) { return !s.shots.empty(); });
		if (when > 0) {
			at.push_back(i);
			const Shot &shot = state.shots.front();
			(shot.who == kThePlayer ? hits : misses) += 1;
			check((shot.who == kThePlayer) == (state.player.health < before || state.player.parts != makeArsenal().player.whole), "who is hit is hurt");
			state.player.parts = makeArsenal().player.whole;
			check(shot.who == kThePlayer || std::abs(shot.to[0]) > 2 || std::abs(shot.to[2]) > 2, "who is missed is not where it goes");
		}
		state.player.health = 1;
	}
	check(hits > 5 && misses > 5, "some hit and some do not");
	int bursts = 1, shortest = 1000, longest = 0, run = 1;
	for (std::size_t i = 1; i < at.size(); ++i) {
		const int gap = at[i] - at[i - 1];
		if (gap < 20) {
			check(gap >= 5 && gap <= 8, "a tenth of a second apart");
			++run;
		} else {
			++bursts;
			shortest = std::min(shortest, gap);
			longest = std::max(longest, gap);
			check(run >= 3 && run <= 5, "three to five");
			run = 1;
		}
	}
	check(bursts > 5 && shortest >= 82 && longest <= 278, "1.4 to 4.6 s between bursts");

	// What a hit takes: the torso of 210 points, 42 and 0.55 of it.
	state = scene(open, {someone(0, 30, 180)});
	float least = 1;
	for (int i = 0; i < 1200; ++i) {
		state.player.health = 1;
		state.player.parts = makeArsenal().player.whole;
		(void)until(open, state, 1, never);
		if (!state.shots.empty() && state.shots[0].who == kThePlayer && state.player.health < 1 && std::abs(state.player.parts[1] - 7 * state.player.health) < 1e-3f && std::abs(state.player.parts[2] - 7 * state.player.health) < 1e-3f) {
			least = std::min(least, state.player.health);
		}
	}
	check(std::abs(least - (1 - 0.11f)) < 1e-3f, "0.11, as was measured");

	// It kills, and then stops.
	state = scene(open, {someone(0, 30, 180), someone(10, 30, 180), someone(-10, 30, 180)});
	check(until(open, state, 6000, [](const State &s) { return s.player.health <= 0; }) > 0, "it kills");
	check(until(open, state, 300, [](const State &s) { return !s.shots.empty(); }) < 0 && !alarmed(state), "and then stops");
	// Others do not shoot.
	state = scene(open, {someone(0, 60, 180, kUnarmed)});
	check(until(open, state, 600, [](const State &s) { return !s.shots.empty(); }) < 0, "nothing to shoot with");
	// Many at once are not too many to be saved.
	std::vector<Person> crowd;
	for (int i = 0; i < 40; ++i) {
		crowd.push_back(someone(static_cast<float>(i - 20), 30, 180));
	}
	state = scene(open, crowd);
	check(until(open, state, 200, [](const State &s) { return s.shots.size() > kMostShots; }) < 0, "no more than there is room for");
	// Saved at any time, it goes on the same.
	state = scene(open, {someone(0, 60, 180), someone(0, 119, 180), someone(200, 60, 0)});
	for (int i = 0; i < 300; ++i) {
		const auto copy = load(save(state, {}), {});
		check(copy && *copy == state, "saved");
		if (copy) {
			State other = *copy;
			(void)until(open, other, 1, never);
			(void)until(open, state, 1, never);
			check(other == state, "and goes on the same");
		}
	}
}

}  // namespace

int main() {
	testSight();
	testTurning();
	testShooting();
	return failures == 0 ? 0 : 1;
}
