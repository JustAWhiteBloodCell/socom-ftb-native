#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

#include "formats/ai_grid.h"
#include "sim/ai.h"
#include "sim/ai_doors.h"
#include "sim/combat_scatter.h"
#include "sim/ai_way.h"
#include "sim/rules.h"
#include "sim/save.h"

using namespace socom;
using namespace socom::sim;

const ConeScatter kScatter;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

constexpr std::uint32_t kGuard = 5, kVillager = 6, kUnarmed = 7;
const formats::AiGrid kNowhere;
constexpr float kPi = rules::kHalfTurn;

// With a wall across x at z, both sides of it, if there is one.
// A wall across at z, as long as it goes from -reach to reach in x.
Ground flat(float wall = 0, float reach = 500) {
	std::vector<formats::CollisionPolygon> out{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	if (wall != 0) {
		out.push_back({{{reach, 0, wall}, {-reach, 0, wall}, {-reach, 200, wall}, {reach, 200, wall}}, 12});
		out.push_back({{{-reach, 0, wall}, {reach, 0, wall}, {reach, 200, wall}, {-reach, 200, wall}}, 12});
	}
	return Ground(out);
}

Arsenal makeArsenal() {
	Arsenal out;
	out.player = {{7, 7, 7, 210, 7, 7}, {}, false, {}};
	const Arsenal::Gun gun{42, 450, 800, 0.1f, 0};
	out.bodies[kGuard] = {{7, 7, 7, 140, 7, 7}, {}, true, gun};
	out.bodies[kVillager] = {{7, 7, 7, 140, 7, 7}, {}, false, {}};
	out.bodies[kUnarmed] = {{7, 7, 7, 140, 7, 7}, {}, true, {}};
	return out;
}

// The player at the middle; someone at a place, looking some way. Those who look at 180 degrees look at lower z.
Person someone(float x, float z, float degrees, std::uint32_t type = kGuard) {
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
	arm(kScatter, makeArsenal(), state);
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
		think(ground, kNowhere, arsenal, state);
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
	for (const bool smoke : {false, true}) {
		State hidden = scene(open, {someone(0, 60, 180)});
		hidden.clouds = {{{0, 0, 30}, 20, 0, 9, smoke}};
		check((until(open, hidden, 180, alarmed) > 0) == !smoke, "not through smoke, but through gas");
		hidden.people[0].mind.alarmed = true;
		hidden.people[0].mind.unseen = 0;
		check((until(open, hidden, 300, [](const State &s) { return !s.shots.empty(); }) < 0) == smoke, "nor shot at");
	}
	check(noticed(open, someone(0, 60, 180, kUnarmed)) > 0, "those with nothing that shoots do");
	Person person = someone(0, 60, 180);
	person.health = 0;
	check(noticed(open, person) < 0, "nor the dead");
	person = someone(0, 60, 180);
	person.restrained = true;
	check(noticed(open, person) < 0, "nor the restrained");
	person = someone(0, 60, 180);
	person.side |= kFriend;
	check(noticed(open, person) < 0, "nor friends");
	person = someone(0, 60, 180);
	person.surrendered = true;
	check(noticed(open, person) < 0, "nor who surrendered");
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
	check(until(wall, state, 1190, [](const State &s) { return !alarmed(s); }) < 0, "still looking");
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
			think(wall, kNowhere, arsenal, state);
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
	{
		// SIGNAL 2: nothing of their own, neither noticing nor shooting nor going, until it is taken back.
		State held = scene(open, {someone(0, 30, 180)});
		held.people[0].mind.held = true;
		const Vector there = held.people[0].position;
		check(until(open, held, 300, [](const State &s) { return !s.shots.empty() || s.people[0].mind.alarmed; }) < 0 && held.people[0].position == there, "held, they do nothing");
		held.people[0].mind.held = false;
		check(until(open, held, 60, [](const State &s) { return !s.shots.empty(); }) > 0, "let go, they shoot");
	}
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
		if (!state.shots.empty() && state.shots[0].who == kThePlayer && state.shots[0].by == 0 && state.player.health < 1 && std::abs(state.player.parts[1] - 7 * state.player.health) < 1e-3f && std::abs(state.player.parts[2] - 7 * state.player.health) < 1e-3f) {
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

void testAwake() {
	const Ground open = flat();
	const auto awake = [&](std::vector<Person> people, int steps = 1) {
		for (Person &person : people) {
			person.asleep = true;
		}
		State state = scene(open, std::move(people));
		until(open, state, steps, never);
		std::vector<std::size_t> out;
		for (std::size_t i = 0; i < state.people.size(); ++i) {
			if (!state.people[i].asleep) {
				out.push_back(i);
			}
		}
		return out;
	};
	using Who = std::vector<std::size_t>;
	std::vector<Person> row;
	for (int i = 0; i < 12; ++i) {
		row.push_back(someone(static_cast<float>(10 * i - 55), -200, 0));
	}
	check(awake(row) == Who{4, 5, 6, 7, 8, 9, 10, 11}, "eight, the last of those who are even");
	check(awake(row, 30) == Who{4, 5, 6, 7, 8, 9, 10, 11}, "and then the same");
	row[1].position[2] = -50;
	row[2].position[2] = -90;
	check(awake(row) == Who{1, 2, 6, 7, 8, 9, 10, 11}, "first those who are near");
	row[0].position = {0, 0, 400};
	row[1].position[1] = 120;
	check(awake(row) == Who{0, 2, 6, 7, 8, 9, 10, 11}, "and in view; not those of another floor");
	check(awake({someone(0, 780, 0), someone(0, 800, 0), someone(0, -780, 0), someone(0, -200, 0, kVillager)}, 2) == Who{0, 2}, "not from too far, nor others");
	std::vector<Person> two{someone(0, -200, 0), someone(0, -250, 0)};
	two[0].health = 0;
	check(awake(two) == Who{1}, "nor the dead");
	// Who is awake is kept awake, where others would not wake.
	State state = scene(open, {someone(0, -500, 0), someone(0, -500, 0)});
	state.people[1].asleep = true;
	state.people[0].mind.counted = state.people[1].mind.counted = true;
	until(open, state, 5, never);
	check(!state.people[0].asleep && state.people[1].asleep, "those who are awake stay so");
}

// Fireteam Bravo 1's rule (missions-ftb1.md, "Who is awake"): everyone who is within 700 of the player wakes, when play begins and
// wherever the player goes later, more than eight; nobody further, though in view; and who is awake stays so. Fireteam Bravo 2's
// wakes eight.
void testWaking() {
	const Ground open = flat();
	const Arsenal arsenal = makeArsenal();
	std::vector<Person> people;
	for (int i = 0; i < 10; ++i) {
		const float angle = static_cast<float>(i) * kPi / 5;
		people.push_back(someone(650 * std::sin(angle), 650 * std::cos(angle), 0));
	}
	people.push_back(someone(0, 720, 0));
	people.push_back(someone(30, 760, 0));
	// 1,000 from the start and 300 from where the player goes; 765 and 712, in view there.
	people.push_back(someone(0, -1000, 0));
	people.push_back(someone(350, -680, 0));
	for (Person &person : people) {
		person.asleep = true;
	}
	const auto awake = [](const State &state) {
		std::vector<std::size_t> out;
		for (std::size_t i = 0; i < state.people.size(); ++i) {
			if (!state.people[i].asleep) {
				out.push_back(i);
			}
		}
		return out;
	};
	// Shot from the player at the middle, heard as the first game's rifle is: 700, and 250 where it strikes.
	Arsenal loud = arsenal;
	loud.heard = 700;
	loud.struck = 250;
	const rules::Waking ftb1{true, false};
	State state = scene(open, people);
	state.player.position = {0, 1, 0};
	for (int i = 0; i < 60 * 5; ++i) {
		think(open, kNowhere, loud, state, {}, 0, {}, ftb1);
	}
	check(awake(state).empty(), "the first game wakes nobody who hears nothing, however near: " + std::to_string(awake(state).size()));
	state.shots = {{{0, 17, 0}, {350, 1, -900}, kNobody, kThePlayer}};
	think(open, kNowhere, loud, state, {}, 0, {}, ftb1);
	check(awake(state) == std::vector<std::size_t>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 13},
		  "a shot wakes all within 700 of the player and who is within 250 of where it struck, 765 from the player; not 720 or 1,000 away: " + std::to_string(awake(state).size()));
	for (int i = 0; i < 60 * 5; ++i) {
		state.shots.clear();
		think(open, kNowhere, loud, state, {}, 0, {}, ftb1);
	}
	check(std::ranges::includes(awake(state), std::vector<std::size_t>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 13}), "and who woke stays awake");
	Arsenal quiet = loud;
	quiet.heard = 300;
	State hushed = scene(open, people);
	hushed.shots = {{{0, 17, 0}, {0, 17, 1}, kNobody, kThePlayer}};
	think(open, kNowhere, quiet, hushed, {}, 0, {}, ftb1);
	check(awake(hushed).empty(), "how far is the ammunition's: heard 300, nobody at 650 wakes");
	quiet.bodies[kGuard].gun->heard = 100;
	State theirs = scene(open, people);
	theirs.people[10].asleep = false;
	theirs.shots = {{{0, 17, 720}, {0, 17, 721}, kNobody, 10}};
	think(open, kNowhere, quiet, theirs, {}, 0, {}, ftb1);
	check(!theirs.people[11].asleep && !theirs.people[0].asleep && theirs.people[1].asleep, "another's shot wakes who is within how far theirs is heard, 50 and 70 from them, not 428");
	State two = scene(open, people);
	think(open, kNowhere, arsenal, two);
	check(awake(two).size() == rules::kMostAwake, "the second game's wakes eight of them");
}

// 40 by 40 cells from -200, with free ones where the function says.
template <typename Free>
formats::AiGrid gridOf(const Free &isFree) {
	formats::AiGrid::Map map;
	map.low = {-200, -10, -200};
	map.high = {200, 10, 200};
	map.width = map.depth = 40;
	for (std::uint32_t z = 0; z < 40; ++z) {
		map.rows.push_back({0, 40, 40 * z});
		for (std::uint32_t x = 0; x < 40; ++x) {
			map.cells.push_back(isFree(x, z) ? std::uint8_t{2} : formats::AiGrid::kBlocked);
			map.kinds.push_back(isFree(x, z) ? std::uint8_t{1} : formats::AiGrid::kNoKind);
		}
	}
	return {{map}};
}

void testWays() {
	const Ground open = flat();
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const auto close = [](const std::optional<std::array<float, 2>> &way, float x, float z) { return way && std::abs((*way)[0] - x) < 0.1f && std::abs((*way)[1] - z) < 0.1f; };
	check(close(wayTo(all, open, {3, 0, 4}, {3, 0, 104}), 5, 105), "straight");
	check(close(wayTo(all, open, {3, 0, 4}, {103, 0, 144}), 105, 145), "in any direction");
	check(close(wayTo(all, open, {3, 0, 4}, {4, 0, 3}), 5, 5), "where one is");
	check(!wayTo(all, open, {3, 0, 4}, {300, 0, 4}) && !wayTo(all, open, {300, 0, 4}, {3, 0, 4}) && !wayTo(all, open, {3, 40, 4}, {3, 0, 104}) && !wayTo(kNowhere, open, {}, {}), "off the map");
	check(!wayTo(all, open, {std::nanf(""), 0, 4}, {3, 0, 4}), "nowhere at all");
	// A wall with a gap at high x, between z 10 and 20 cells.
	const formats::AiGrid gap = gridOf([](std::uint32_t x, std::uint32_t z) { return z != 25 || x >= 36; });
	const auto way = wayTo(gap, open, {5, 0, 5}, {5, 0, 105});
	check(way && (*way)[0] > 100 && (*way)[1] < 60, "round by the gap");
	check(!wayTo(gridOf([](std::uint32_t, std::uint32_t z) { return z != 25; }), open, {5, 0, 5}, {5, 0, 105}), "no gap, no way");
	// Only diagonals: corners are not cut.
	check(!wayTo(gridOf([](std::uint32_t x, std::uint32_t z) { return x < 20 ? z < 20 : z >= 20; }), open, {-105, 0, -105}, {105, 0, 105}), "no corners cut");
	// Cells with a clearance of 0 are not gone over.
	formats::AiGrid tight = all;
	for (std::size_t x = 0; x < 40; ++x) {
		tight.maps[0].cells[25 * 40 + x] = 0;
	}
	check(!wayTo(tight, open, {5, 0, 5}, {5, 0, 105}), "too little room");
	// Whoever stands on a cell of a kind that is walked starts from it, whatever its clearance (re/gameplay-ai.md, "Finding the way").
	formats::AiGrid on = all;
	on.maps[0].cells[20 * 40 + 20] = formats::AiGrid::kBlocked;
	check(wayTo(on, open, {5, 0, 5}, {5, 0, 105}).has_value(), "from a cell with no room");
	// From one of a kind nobody walks there is no way, as in the game, not from the nearest free cell beside it, as before, which
	// could be over what stood between (VILLAGE_SP2's teammate, O53).
	const formats::AiGrid beside = gridOf([](std::uint32_t, std::uint32_t z) { return z < 20 || z >= 22; });
	check(!wayTo(beside, open, {5, 0, 17}, {5, 0, 105}) && !wayTo(beside, open, {5, 0, 17}, {5, 0, -105}), "not from a cell nobody walks");
	const auto a = walkedAt(beside, {5, 0, 17}), b = walkedAt(beside, {5, 0, -15}), c = walkedAt(beside, {500, 0, 5});
	check(a == false && b == true && !c, "which cells are walked: " + std::to_string(a.has_value()) + std::to_string(a.value_or(true)) + " " + std::to_string(b.has_value()) + std::to_string(b.value_or(false)) + " " + std::to_string(c.has_value()));
	// Nor over cells of a kind nobody walks, whatever their clearance.
	for (const std::uint8_t kind : std::array<std::uint8_t, 4>{0, 8, 9, 10}) {
		formats::AiGrid kinds = all;
		for (std::size_t x = 0; x < 40; ++x) {
			kinds.maps[0].kinds[25 * 40 + x] = kind;
		}
		check(!wayTo(kinds, open, {5, 0, 5}, {5, 0, 105}), "nor over cells of kind " + std::to_string(kind) + ", with room as they have");
	}
	// Of two maps one that has both.
	formats::AiGrid two = all;
	two.maps.push_back(all.maps[0]);
	two.maps[0].low[1] = 100;
	two.maps[0].high[1] = 120;
	check(close(wayTo(two, open, {3, 0, 4}, {3, 0, 104}), 5, 105), "the other map");
}

void testRunning() {
	const Ground open = flat();
	const Arsenal arsenal = makeArsenal();
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const auto going = [&](const Ground &ground, const formats::AiGrid &grid, State &state, int steps) {
		float fastest = 0;
		for (int i = 0; i < steps; ++i) {
			const Vector before = state.people[0].position;
			state.shots.clear();
			think(ground, grid, arsenal, state);
			state.player.health = 1;
			state.player.parts = arsenal.player.whole;
			fastest = std::max(fastest, std::hypot(state.people[0].position[0] - before[0], state.people[0].position[2] - before[2]) * 60);
		}
		return fastest;
	};
	const auto away = [](const State &state, std::size_t who = 0) { return std::hypot(state.people[who].position[0], state.people[who].position[2]); };
	// Noticed, and then out of sight behind a wall that has an end.
	// The wall ends where the grid opens: the way round is real.
	const Ground wall = flat(50, 170);
	const formats::AiGrid round = gridOf([](std::uint32_t x, std::uint32_t z) { return (z != 24 && z != 25) || x >= 38; });
	State state = scene(wall, {someone(0, 150, 180)});
	state.people[0].mind.alarmed = true;
	const float fastest = going(wall, round, state, 120);
	check(fastest > 68 && fastest < 70 && state.people[0].mind.going, "runs");
	going(wall, round, state, 480);
	check(state.people[0].position[2] < 50, "round the wall");
	check(state.people[0].position[1] == 0, "on the ground");
	// A grid that is open where the ground has a wall: nobody goes through.
	const Ground shut = flat(50);
	state = scene(shut, {someone(0, 150, 180)});
	state.people[0].mind.alarmed = true;
	float nearestWall = 150;
	for (int i = 0; i < 480; ++i) {
		going(shut, all, state, 1);
		nearestWall = std::min(nearestWall, state.people[0].position[2] - 50);
	}
	// The game's teammate came to 2.35 of a wall (re/gameplay-ai.md, "On edges, steps and walls").
	check(nearestWall > 2.2f && nearestWall < 3, "not through a wall, and up to 2.3 of it: " + std::to_string(nearestWall));
	// Over a desk 5 or 6 high, as the game's teammate goes up one: on the floor up to its side, then on its top at once, and never in
	// the air beside it, where the sphere of the body would rest on its edge (O38). One of 7 they do not go up. (re/gameplay-ai.md,
	// "On edges, steps and walls")
	const auto overDesk = [&](float high, float deep = 40) {
		std::vector<formats::CollisionPolygon> desk{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
		const std::array<Vector, 4> top{{{-100, high, 40}, {-100, high, 40 + deep}, {100, high, 40 + deep}, {100, high, 40}}};
		desk.push_back({{top[0], top[1], top[2], top[3]}, 12});
		for (std::size_t i = 0; i < 4; ++i) {
			const Vector &a = top[i], &b = top[(i + 1) % 4];
			const Vector low{a[0], 0, a[2]}, lowB{b[0], 0, b[2]};
			desk.push_back({{a, b, lowB, low}, 12});
			desk.push_back({{low, lowB, b, a}, 12});
		}
		const Ground onDesk(desk);
		State there = scene(onDesk, {someone(0, 150, 180)});
		there.people[0].mind.alarmed = true;
		std::string aloft;
		float nearest = 150;
		for (int i = 0; i < 480 && aloft.empty(); ++i) {
			going(onDesk, all, there, 1);
			const Vector &at = there.people[0].position;
			if (!(at[1] == 0 || (at[2] >= 40 && at[2] <= 40 + deep && at[1] == high))) {
				aloft = std::to_string(at[1]) + " at " + std::to_string(at[2]);
			}
			nearest = std::min(nearest, at[2]);
		}
		return std::pair{aloft, nearest};
	};
	for (const float high : {5.0f, 6.0f}) {
		const auto [aloft, nearest] = overDesk(high);
		check(aloft.empty() && nearest < 40, "over a desk " + std::to_string(high) + " high, on its top or on the floor: " + aloft + ", got to " + std::to_string(nearest));
	}
	const auto [aloft7, nearest7] = overDesk(7);
	check(aloft7.empty() && nearest7 > 80, "not over a desk 7 high: got to " + std::to_string(nearest7) + aloft7);
	// Nor into a box 11.3 high and 3.4 thick, as the teammate went into one in the second mission (user report): its side pushed
	// the body a little more at each step, never more than 1 more, until the middle of the body was behind it.
	const auto [aloftBox, nearestBox] = overDesk(11.3f, 3.4f);
	check(aloftBox.empty() && nearestBox > 43.4f + 2.2f, "not into a thin box 11 high: got to " + std::to_string(nearestBox) + aloftBox);
	// Over a ridge of two slopes of 20 degrees, whose top is an edge the body rests on as it crosses: they go on over it, though a floor is
	// far under it.
	const float rise = 45 * std::tan(20 * rules::kHalfTurn / 180);
	const Ground ridge(std::vector<formats::CollisionPolygon>{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12},
															  {{{-200, 0, 30}, {-200, rise, 75}, {200, rise, 75}, {200, 0, 30}}, 12},
															  {{{-200, rise, 75}, {-200, 0, 120}, {200, 0, 120}, {200, rise, 75}}, 12}});
	state = scene(ridge, {someone(0, 150, 180)});
	state.people[0].mind.alarmed = true;
	float crossed = 150;
	for (int i = 0; i < 480; ++i) {
		going(ridge, all, state, 1);
		crossed = std::min(crossed, state.people[0].position[2]);
	}
	check(crossed < 60, "over a ridge: " + std::to_string(crossed));
	// In sight it runs from place to place, stands at each and shoots.
	state = scene(open, {someone(0, 150, 180)});
	std::vector<std::array<float, 2>> places;
	std::size_t shots = 0, stood = 0, longest = 0, ran = 0, faced = 0, aside = 0, onTheWay = 0;
	float quickest = 0;
	for (int i = 0; i < 60 * 120; ++i) {
		const Vector before = state.people[0].position;
		going(open, all, state, 1);
		// As the combat's step does.
		state.people[0].reels = std::max(state.people[0].reels - rules::kStep, 0.0f);
		const float speed = std::hypot(state.people[0].position[0] - before[0], state.people[0].position[2] - before[2]) * 60;
		quickest = std::max(quickest, speed);
		if (speed > 1) {
			stood = 0;
			++ran;
			const Person &one = state.people[0];
			const auto off = [&](float x, float z) { return std::abs(std::remainder(std::atan2(x, z) - one.yaw, 2 * kPi)); };
			faced += off(-one.position[0], -one.position[2]) < kPi / 6 ? 1u : 0u;
			if (off(one.position[0] - before[0], one.position[2] - before[2]) > kPi / 2 && speed < rules::kFightOtherwise + 1) {
				++aside;
			}
			onTheWay += state.shots.size();
		} else {
			// Within reach they stay.
			stood = away(state) > rules::kTheirReach + 1 ? stood + 1 : 0;
			longest = std::max(longest, stood);
		}
		shots += state.shots.size();
		const Mind &mind = state.people[0].mind;
		if (mind.placed && (places.empty() || places.back() != mind.place)) {
			const std::array<float, 2> from = places.empty() ? std::array{0.0f, 150.0f} : places.back();
			const float far = std::max(std::abs(mind.place[0] - from[0]), std::abs(mind.place[1] - from[1]));
			check(far > 44 && far < 111, "a place some cells away");
			places.push_back(mind.place);
		}
	}
	check(places.size() > 12 && shots > 20 && quickest > rules::kFightOtherwise - 1 && quickest < rules::kFightAhead + 1, "from place to place, and shoots");
	check(onTheWay > 5, "shoots on the way: " + std::to_string(onTheWay));
	check(aside > 300, "also aside and back, slower: " + std::to_string(aside));
	check(faced * 10 > ran * 8, "looks at the player on the way: " + std::to_string(faced) + " of " + std::to_string(ran));
	check(ran > 600 && longest > 140 && longest < 330, "stands now and then for longer: " + std::to_string(ran) + " " + std::to_string(longest));
	check(away(state) < 120, "nearer in the end");
	state = scene(open, {someone(0, 45, 180)});
	check(going(open, kNowhere, state, 600) == 0 && state.people[0].mind.alarmed, "without cells it stands and shoots");
	// The same random numbers, the same place. None behind walls or where nobody goes.
	std::uint64_t random = 5, again = 5;
	check(placeToFight(all, {0, 0, 150}, {0, 0, 0}, random) == placeToFight(all, {0, 0, 150}, {0, 0, 0}, again) && random == again, "the same again");
	const formats::AiGrid half = gridOf([](std::uint32_t, std::uint32_t z) { return z < 34; });
	for (int i = 0; i < 50; ++i) {
		const auto place = placeToFight(half, {0, 0, 130}, {0, 0, 0}, random);
		check(place && (*place)[1] < 140, "where one can go");
	}
	check(!placeToFight(gridOf([](std::uint32_t, std::uint32_t z) { return z != 25; }), {0, 0, 190}, {0, 0, 0}, random), "none with a clear line");
	check(!placeToFight(kNowhere, {0, 0, 190}, {0, 0, 0}, random) && !placeToFight(all, {0, 0, 900}, {0, 0, 0}, random), "off the map");
	state = scene(open, {someone(0, 100, 0)});
	check(going(open, all, state, 300) == 0, "not who has noticed nothing");
	state = scene(open, {someone(0, 150, 180)});
	check(going(open, kNowhere, state, 600) == 0, "nor without a way");
	state = scene(wall, {someone(0, 150, 180)});
	state.people[0].mind.alarmed = true;
	going(wall, round, state, 60);
	state.people[0].health = 0;
	check(state.people[0].mind.going && going(wall, round, state, 60) == 0 && !state.people[0].mind.going, "nor the dead");
	// They do not run into one another.
	state = scene(wall, {someone(0, 150, 180), someone(9, 150, 180), someone(-9, 150, 180)});
	for (Person &person : state.people) {
		person.mind.alarmed = true;
	}
	float nearest = 100;
	for (int i = 0; i < 600; ++i) {
		going(wall, round, state, 1);
		for (std::size_t a = 0; a < 3; ++a) {
			for (std::size_t b = 0; b < a; ++b) {
				nearest = std::min(nearest, std::hypot(state.people[a].position[0] - state.people[b].position[0], state.people[a].position[2] - state.people[b].position[2]));
			}
		}
	}
	check(nearest >= 7.9f, "apart");
	// Over an edge and down, as the game's teammate walks off every drop tried, 5 to 40 (re/gameplay-ai.md, "On edges, steps and walls").
	const Ground edge(std::vector<formats::CollisionPolygon>{{{{-2000, 0, 100}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, 100}}, 12}, {{{-2000, -50, -2000}, {-2000, -50, 100}, {2000, -50, 100}, {2000, -50, -2000}}, 12}});
	state = scene(edge, {someone(0, 150, 180)});
	state.people[0].mind.alarmed = true;
	state.player.position = {0, 0, 0};
	going(edge, all, state, 600);
	check(std::abs(state.people[0].position[1] + 50) < 0.1f && state.people[0].position[2] < 100, "down an edge of 50");
	// The same again from a saved state.
	state = scene(wall, {someone(0, 150, 180)});
	state.people[0].mind.alarmed = true;
	for (int i = 0; i < 300; ++i) {
		const auto copy = load(save(state, {}), {});
		State other = copy ? *copy : State{};
		going(wall, round, other, 1);
		going(wall, round, state, 1);
		check(copy && other == state, "and goes on the same");
	}
}

void testPatrols() {
	const Ground open = flat();
	const Arsenal arsenal = makeArsenal();
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const std::vector<formats::Regions::Route> routes{{1, 0, {{-100, -101}, {-100, -153}, {-143, -153}}}, {2, 0, {}}};
	const auto walk = [&](State &state, int steps, const formats::AiGrid &grid) {
		std::vector<std::uint32_t> points;
		for (int i = 0; i < steps; ++i) {
			const Vector before = state.people[0].position;
			think(open, grid, arsenal, state, routes);
			const float speed = std::hypot(state.people[0].position[0] - before[0], state.people[0].position[2] - before[2]) * 60;
			check(speed < 9.8f, "no faster than a walk");
			if (points.empty() || points.back() != state.people[0].mind.point) {
				points.push_back(state.people[0].mind.point);
			}
		}
		return points;
	};
	Person guard = someone(-100, -101, 180);
	guard.mind.route = 0;
	State state = scene(open, {guard});
	state.player.position = {180, 1, 180};
	const State beginning = state;
	const auto points = walk(state, 60 * 60, all);
	check(points.size() > 6 && points[0] == 1 && points[1] == 2 && points[2] == 1 && points[3] == 0 && points[4] == 1 && points[5] == 2, "to and fro");
	// 52 and 43 away: 5.3 and 4.4 s of walking, and two stops of 2 to 3 s each.
	state = beginning;
	int stood = 0, steps = 0;
	walk(state, 1, all);
	while (state.people[0].mind.point == 1 && ++steps < 1000) {
		walk(state, 1, all);
		stood += state.people[0].mind.going ? 0 : 1;
	}
	check(steps > 60 * 7 && steps < 60 * 9 && stood > 110 && stood < 190, "stands at each for a while");
	check(std::hypot(state.people[0].position[0] + 100, state.people[0].position[2] + 153) < 2.1f, "at the point");
	// What they hear stops them, and who they see.
	state = beginning;
	walk(state, 300, all);
	state.shots = {{}};
	state.player.position = {-100, 1, 100};
	walk(state, 1, all);
	state.shots.clear();
	const Vector there = state.people[0].position;
	walk(state, 120, all);
	check(state.people[0].position == there && faces(state, 0), "stands to look at what was heard");
	walk(state, 300, all);
	check(state.people[0].position != there, "and goes on");
	state = beginning;
	walk(state, 240, all);
	state.player.position = {state.people[0].position[0], 1, state.people[0].position[2] - 100};
	walk(state, 30, formats::AiGrid{});
	check(state.people[0].mind.alarmed, "notices on the way");
	// Nowhere to go, no such route, one without points, and who is asleep.
	for (const std::uint32_t route : {0u, 1u, 2u, kNobody}) {
		state = beginning;
		state.people[0].mind.route = route;
		walk(state, 300, route == 0 ? formats::AiGrid{} : all);
		check(state.people[0].position == beginning.people[0].position, "stays, " + std::to_string(route));
	}
	state = beginning;
	state.player.position = {3000, 0, 0};
	walk(state, 300, all);
	check(state.people[0].position == beginning.people[0].position, "stays asleep");
	// The same again from a saved state.
	state = beginning;
	for (int i = 0; i < 600; ++i) {
		const auto copy = load(save(state, {}), {});
		State other = copy ? *copy : State{};
		walk(other, 1, all);
		walk(state, 1, all);
		check(copy && other == state, "and goes on the same");
	}
}

void testSent() {
	const Ground open = flat();
	const Arsenal arsenal = makeArsenal();
	const formats::AiGrid all = gridOf([](auto, auto) { return true; }), halves = gridOf([](std::uint32_t x, std::uint32_t) { return x != 20; });
	const auto order = [](Person person, float x, float z, float speed) {
		person.mind.bid = Bid::Going;
		person.mind.bidTo = {x, z};
		person.mind.bidSpeed = speed;
		return person;
	};
	const auto go = [&](State &state, int most, const formats::AiGrid &grid, std::uint32_t mate = 0) {
		int steps = 0;
		for (; steps < most && state.people[0].mind.bid == Bid::Going; ++steps) {
			state.shots.clear();
			think(open, grid, arsenal, state, {}, mate);
			check(state.shots.empty(), "does not shoot on the way");
		}
		return steps;
	};
	const auto left = [](const State &state) { return std::hypot(state.people[0].position[0] - state.people[0].mind.bidTo[0], state.people[0].position[2] - state.people[0].mind.bidTo[1]); };
	for (const float speed : {65.0f, 16.25f}) {
		State state = scene(open, {order(someone(-105, -105, 180), -105, 5, speed)});
		const int steps = go(state, 1200, all);
		check(state.people[0].mind.bid == Bid::Arrived && left(state) <= rules::kBidThere && std::abs(static_cast<float>(steps) / 60 - 105 / speed) < 0.2f, "goes there, as fast as that");
		const Vector there = state.people[0].position;
		for (int i = 0; i < 60; ++i) {
			think(open, all, arsenal, state);
		}
		check(state.people[0].position == there && state.people[0].mind.bid == Bid::Arrived, "and stays");
	}
	// In front of the player, whom they would else fight, and who is not theirs to fight goes too.
	State seen = scene(open, {order(someone(5, 105, 180), -105, 105, 65)});
	seen.people[0].mind.alarmed = true;
	go(seen, 1200, all);
	check(seen.people[0].mind.bid == Bid::Arrived && seen.people[0].mind.alarmed, "past the player");
	State friendly = scene(open, {order(someone(-105, -105, 180, kVillager), -105, 5, 65)});
	friendly.people[0].side = kFriend;
	friendly.people[0].group = 3;
	go(friendly, 1200, all);
	check(friendly.people[0].mind.bid == Bid::Arrived, "a villager");
	State apart = scene(open, {order(someone(-105, -105, 180), 105, -105, 65)});
	check(go(apart, 60, halves) <= 2 && apart.people[0].mind.bid == Bid::NoWay, "no way");
	State mate = scene(open, {order(someone(-105, -105, 180), -105, 5, 65)});
	mate.people[0].name = 77;
	check(go(mate, 60, all, 77) == 1 && mate.people[0].mind.bid == Bid::NoWay, "not the teammate");
	for (const auto &change : std::vector<std::function<void(Person &)>>{[](Person &p) { p.health = 0; }, [](Person &p) { p.restrained = true; }, [](Person &p) { p.reels = 100; }, [](Person &p) { p.position = {-5000, 0, -5000}; p.mind.bidTo = {-5000, -4900}; }}) {
		State state = scene(open, {order(someone(-105, -105, 180), -105, 5, 65)});
		change(state.people[0]);
		const Vector before = state.people[0].position;
		go(state, 120, all);
		check(state.people[0].position == before && state.people[0].mind.bid != Bid::Arrived && (state.people[0].health <= 0 || state.people[0].mind.bid == Bid::Going), "who cannot, or sleeps, stays");
	}
	// A route at the speed of the order.
	const std::vector<formats::Regions::Route> routes{{1, 0, {{-105, -105}, {-105, 95}}}};
	State along = scene(open, {someone(-105, -105, 180)});
	along.player.position = {190, 0, 190};  // not seen
	along.people[0].mind.route = 0;
	along.people[0].mind.point = 1;
	along.people[0].mind.bidSpeed = 32.5f;
	for (int i = 0; i < 120; ++i) {
		think(open, all, arsenal, along, routes);
	}
	check(std::abs(along.people[0].position[2] + 105 - 65) < 8, "along a route");
}

void testReeling() {
	const Ground open = flat();
	const Arsenal arsenal = makeArsenal();
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const auto shots = [&](float reels) {
		State state = scene(open, {someone(0, 40, 180)});
		state.people[0].mind.alarmed = true;
		state.people[0].reels = reels;
		std::size_t out = 0;
		for (int i = 0; i < 120; ++i) {
			state.shots.clear();
			state.player.health = 1;
			think(open, all, arsenal, state);
			out += state.shots.size();
		}
		return out;
	};
	check(shots(0) > 0 && shots(100) == 0, "who has been hit does not shoot");
}

void testReloading() {
	const Ground open = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.bodies[kGuard].gun->rounds = 5;
	arsenal.falls = {{Clip::Reload, 1.6f, {}}, {Clip::CrouchedReload, 1.9f, {}}};
	State state = scene(open, {someone(0, 60, 180)});
	std::vector<int> shots;
	int shown = 0;
	for (int i = 0; i < 1800 && shots.size() < 11; ++i) {
		state.shots.clear();
		state.player.health = 1;
		think(open, kNowhere, arsenal, state);
		// As the combat's step does.
		Person &one = state.people[0];
		one.reels = std::max(one.reels - rules::kStep, 0.0f);
		one.flinch = one.reels > 0 ? one.flinch : Clip::None;
		for (std::size_t n = 0; n < state.shots.size(); ++n) {
			shots.push_back(i);
		}
		shown += state.people[0].flinch == Clip::CrouchedReload ? 1 : 0;
		check(!state.people[0].mind.alarmed || state.people[0].mind.going || state.people[0].stance == Stance::Crouching, "who fights crouches");
		check(state.people[0].reels <= 0 || state.shots.size() <= 1, "no shot meanwhile");
	}
	check(shots.size() == 11 && shots[5] - shots[4] >= 96 && shots[10] - shots[9] >= 96, "after five rounds nothing is fired for 1.6 s");
	check(shown > 150 && shown < 200, "which is seen, crouching");
	state.people[0].mind.alarmed = false;
	state.player.health = 0;
	think(open, kNowhere, arsenal, state);
	check(state.people[0].reels > 0 || state.people[0].stance == Stance::Standing, "and stands again after the fight");
}

void testDoors() {
	constexpr std::uint32_t kNode = 77, kOther = 78, kVariable = 300;
	const auto with = [](std::uint32_t node) {
		return Ground(std::vector<formats::CollisionPolygon>{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12},
															 {{{500, 0, 50}, {-500, 0, 50}, {-500, 200, 50}, {500, 200, 50}}, 12, node}, {{{-500, 0, 50}, {500, 0, 50}, {500, 200, 50}, {-500, 200, 50}}, 12, node}});
	};
	const Ground ground = with(kNode);
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	Story story;
	story.usables = {{.node = kNode, .variable = kVariable, .how = 0, .script = 5}, {.node = kOther, .variable = 301, .how = 0, .script = 5}, {.node = kNode, .variable = 302, .how = 2, .script = 5}};
	State state = scene(ground, {someone(0, 120, 180), someone(5, 125, 180)});
	for (Person &one : state.people) {
		one.mind.alarmed = true;
	}
	check(shutDoors(ground, story, state) == std::vector<std::uint32_t>{kNode}, "doors that are there and shut");
	const auto run = [&](State &on, int steps) {
		for (int i = 0; i < steps; ++i) {
			on.shots.clear();
			on.player.health = 1;
			openDoors(story, on);
			think(ground, all, arsenal, on, {}, 0, shutDoors(ground, story, on));
		}
	};
	int steps = 0;
	while (steps < 300 && state.people[0].mind.opens == 0 && state.people[1].mind.opens == 0) {
		run(state, 1);
		++steps;
	}
	const std::size_t who = state.people[0].mind.opens != 0 ? 0 : 1;
	const float from = state.people[who].position[2] - 50;
	check(steps < 300 && from > 8 && from < rules::kOpensFrom + 1, "stops before a door: " + std::to_string(from));
	check(state.people[who].flinch == kOpensDoor && state.people[who].reels > 1 && state.people[1 - who].mind.opens == 0, "one of them opens it");
	const Vector stood = state.people[who].position;
	run(state, 30);
	check(value(state, kVariable) == 0 && state.people[who].position == stood, "not at once");
	run(state, 10);
	check(value(state, kVariable) == 1 && state.people[who].mind.opens == kNode && shutDoors(ground, story, state).empty(), "then it is open");
	run(state, 40);
	check(state.people[who].mind.opens == 0, "and they are done");
	for (Person &one : state.people) {
		one.reels = 0;
	}
	run(state, 60);
	check(state.people[who].position[2] < stood[2] - 5, "and go on");
	state.people[who].mind.opens = kNode;
	state.people[who].mind.opening = 1;
	state.people[who].health = 0;
	run(state, 1);
	check(state.people[who].mind.opens == 0, "nor do the dead");
	const Ground wall = with(kOther);
	State other = scene(wall, {someone(0, 120, 180)});
	other.people[0].mind.alarmed = true;
	for (int i = 0; i < 300; ++i) {
		other.player.health = 1;
		think(wall, all, arsenal, other, {}, 0, std::array{kNode});
		check(other.people[0].mind.opens == 0, "nothing else is a door");
	}
}

void testRound() {
	const Ground open = flat();
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	// Someone stands in the way, or comes the other way.
	for (const bool comes : {false, true}) {
		State state = scene(open, {someone(0, 100, 180), someone(0, 60, 0, kVillager)});
		state.player.position = {400, 1, 60};
		const std::array<formats::Regions::Route, 2> routes{{{.points = {{0, 100}, {0, 20}}}, {.points = {{0, 60}, {0, 140}}}}};
		state.people[0].mind.route = 0;
		state.people[0].mind.point = 1;
		if (comes) {
			state.people[1].type = kGuard;
			state.people[1].mind.route = 1;
			state.people[1].mind.point = 1;
		}
		float least = 1000, nearest = 1000;
		for (int i = 0; i < 60 * 20; ++i) {
			think(open, all, arsenal, state, routes);
			least = std::min(least, state.people[0].position[2]);
			nearest = std::min(nearest, std::hypot(state.people[0].position[0] - state.people[1].position[0], state.people[0].position[2] - state.people[1].position[2]));
		}
		check(least < 30 && nearest > rules::kBeside - 1, "goes round who is in the way: " + std::to_string(least) + " " + std::to_string(nearest));
	}
}

// A slab 3.4 thick and 11 high that the grid has open, as POPPY_FIELD has one at -158 -74 -590, met at about 40 degrees: they go
// along it and round its end, as the game's teammate does, not stop at it for good (user report: the teammate stuck).
void testSlab() {
	std::vector<formats::CollisionPolygon> slab{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	const std::array<Vector, 4> top{{{0, 11, 20}, {0, 11, 80}, {3.4f, 11, 80}, {3.4f, 11, 20}}};
	slab.push_back({{top[0], top[1], top[2], top[3]}, 12});
	for (std::size_t i = 0; i < 4; ++i) {
		const Vector &a = top[i], &b = top[(i + 1) % 4];
		slab.push_back({{a, b, {b[0], 0, b[2]}, {a[0], 0, a[2]}}, 12});
		slab.push_back({{{a[0], 0, a[2]}, {b[0], 0, b[2]}, b, a}, 12});
	}
	const Ground thin(slab);
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	State state = scene(thin, {someone(40, 100, 220)});
	state.player.position = {400, 1, 60};
	const std::array<formats::Regions::Route, 1> routes{{{.points = {{40, 100}, {-40, 0}}}}};
	state.people[0].mind.route = 0;
	state.people[0].mind.point = 1;
	std::string into;
	float nearest = 1000;
	for (int i = 0; i < 60 * 20 && into.empty(); ++i) {
		think(thin, all, arsenal, state, routes);
		const Vector &at = state.people[0].position;
		if (at[0] > -0.5f && at[0] < 3.9f && at[2] > 19.5f && at[2] < 80.5f) {
			into = std::to_string(at[0]) + " " + std::to_string(at[2]);
		}
		nearest = std::min(nearest, std::hypot(at[0] + 40, at[2]));
	}
	check(into.empty() && nearest < 15, "round a slab met aslant, not stopped at it: " + into + " nearest the end " + std::to_string(nearest));
}

// Along the side of a box 6 high, on a way that closes in on it slowly, as by a planter on POPPY_FIELD at -110 -74 -621 (fuzz, seed 5):
// they go up onto it and on along its top, as the game's teammate does along a step of 6 (re/gameplay-ai.md, "On edges, steps and
// walls"), not creep along its riser pushed to 5.5. And they get past it.
// A riser that leans back about 65 degrees, 5 or 6.45 high, with a floor on top: the game's teammate goes up neither, but stays at
// its foot (re/gameplay-ai.md, "On edges, steps and walls"), as before a placed thing at VILLAGE_SP2 -636 213 139 (O53).
void testLeaning() {
	const auto leaning = [](float high) {
		const float back = high * 0.42f / std::sqrt(1 - 0.42f * 0.42f);
		std::vector<formats::CollisionPolygon> faces{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {10, 0, 2000}, {10, 0, -2000}}, 12}};
		faces.push_back({{{10 + back, high, -2000}, {10 + back, high, 2000}, {2000, high, 2000}, {2000, high, -2000}}, 12});
		faces.push_back({{{10, 0, -2000}, {10, 0, 2000}, {10 + back, high, 2000}, {10 + back, high, -2000}}, 12});
		return Ground(faces);
	};
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	const std::array<formats::Regions::Route, 1> routes{{{.points = {{-20, 0}, {60, 0}}}}};
	for (const float high : {5.0f, 6.45f}) {
		const Ground ground = leaning(high);
		State state = scene(ground, {someone(-20, 0, 90)});
		state.player.position = {400, 1, -400};
		state.people[0].mind.route = 0;
		state.people[0].mind.point = 1;
		float most = 0, farthest = -100;
		for (int i = 0; i < 60 * 10; ++i) {
			think(ground, all, arsenal, state, routes);
			most = std::max(most, state.people[0].position[1]);
			farthest = std::max(farthest, state.people[0].position[0]);
		}
		check(most < 1 && farthest < 10.5f, "not up a riser leaning back 65 degrees, " + std::to_string(high) + " high: as high as " + std::to_string(most) + ", as far as " + std::to_string(farthest));
	}
}

// A floor plate with nothing under its edge, so high over the ground, and a ground that drops so far: the game's teammate goes onto
// such a plate in one go up to 11.5 high, not 11.75, and walks off every drop tried, 5 to 40 (re/gameplay-ai.md, "On edges, steps and
// walls"), where ours stopped at an edge of 0.6 (BANG_BUNKER) and a drop of 7.8 (CHILE_VILLAGE).
void testBareEdges() {
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	const std::array<formats::Regions::Route, 1> routes{{{.points = {{-20, 0}, {60, 0}}}}};
	const auto walk = [&](const Ground &ground, float from) {
		State state = scene(ground, {someone(-20, 0, 90)});
		state.people[0].position[1] = from;
		state.player.position = {400, 1, -400};
		state.people[0].mind.route = 0;
		state.people[0].mind.point = 1;
		for (int i = 0; i < 60 * 10; ++i) {
			think(ground, all, arsenal, state, routes);
		}
		return state.people[0].position;
	};
	for (const float high : {0.6f, 3.0f, 9.0f, 11.0f, 14.0f}) {
		const Ground plate(std::vector<formats::CollisionPolygon>{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12},
																 {{{10, high, -2000}, {10, high, 2000}, {2000, high, 2000}, {2000, high, -2000}}, 12}});
		const Vector at = walk(plate, 0);
		const bool on = std::abs(at[1] - high) < 0.1f;
		check(at[0] > 40 && on == (high <= 11.5f), "onto a plate with nothing under its edge, " + std::to_string(high) + " high, up to 11.5: at " + std::to_string(at[0]) + " " + std::to_string(at[1]));
	}
	for (const float high : {7.8f, 19.0f}) {  // the grid of the test is no higher
		const Ground drop(std::vector<formats::CollisionPolygon>{{{{-2000, high, -2000}, {-2000, high, 2000}, {10, high, 2000}, {10, high, -2000}}, 12},
																{{{10, 0, -2000}, {10, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}});
		const Vector at = walk(drop, high);
		check(at[0] > 40 && std::abs(at[1]) < 0.1f, "off a drop of " + std::to_string(high) + ": at " + std::to_string(at[0]) + " " + std::to_string(at[1]));
	}
}

// Put onto cells of a kind nobody walks, 7 cells from where they stood, they walk back there without a way and go on from it, as the
// game's teammate did on WATER_RIG (re/gameplay-ai.md, "On edges, steps and walls"); ours slides onto such cells beside walls, and
// POLAND_MINE's then stood for good (O53).
void testWalkBack() {
	formats::AiGrid grid = gridOf([](auto, auto) { return true; });
	for (std::size_t z = 15; z < 26; ++z) {
		for (std::size_t x = 25; x < 30; ++x) {
			grid.maps[0].kinds[z * 40 + x] = 9;
			grid.maps[0].cells[z * 40 + x] = 0;
		}
	}
	const Ground open = flat();
	const Arsenal arsenal = makeArsenal();
	const std::array<formats::Regions::Route, 1> routes{{{.points = {{5, 5}, {5, 150}}}}};
	const auto from = [&](bool stood) {
		State state = scene(open, {someone(5, 5, 0)});
		state.player.position = {400, 1, -400};
		state.people[0].mind.route = 0;
		state.people[0].mind.point = 1;
		if (stood) {
			think(open, grid, arsenal, state, routes);
		}
		state.people[0].position = {75, 0, 5};
		state.people[0].mind.plan = 0;
		Vector farthest = state.people[0].position;
		for (int i = 0; i < 60 * 30; ++i) {
			think(open, grid, arsenal, state, routes);
			if (state.people[0].position[2] > farthest[2]) {
				farthest = state.people[0].position;
			}
		}
		return farthest;
	};
	const Vector back = from(true), never = from(false);
	check(back[2] > 140, "back to where they stood, and on: as far as " + std::to_string(back[0]) + " " + std::to_string(back[2]));
	check(never[0] == 75 && never[2] == 5, "with nowhere to go back to, they stay");
}

// A riser 4 high, leaning back so its face's normal is so far up, with a floor on top: the game's teammate goes up from 0.77 (40
// degrees), stops below; one 0.64 or 1 high it goes up however steep, 3 high not (gameplay-ai.md, "On edges, steps and walls").
// Ours walks up faces that hold, 0.643 to 0.766 up, so 0.7 is not tried (O60).
void testSlopes() {
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	const std::array<formats::Regions::Route, 1> routes{{{.points = {{-20, 0}, {60, 0}}}}};
	const auto up = [&](float high, float ny) {
		const float back = high * ny / std::sqrt(1 - ny * ny);
		std::vector<formats::CollisionPolygon> faces{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {10, 0, 2000}, {10, 0, -2000}}, 12}};
		faces.push_back({{{10 + back, high, -2000}, {10 + back, high, 2000}, {2000, high, 2000}, {2000, high, -2000}}, 12});
		faces.push_back({{{10, 0, -2000}, {10, 0, 2000}, {10 + back, high, 2000}, {10 + back, high, -2000}}, 12});
		const Ground ground(faces);
		State state = scene(ground, {someone(-20, 0, 90)});
		state.player.position = {400, 1, -400};
		state.people[0].mind.route = 0;
		state.people[0].mind.point = 1;
		for (int i = 0; i < 60 * 10; ++i) {
			think(ground, all, arsenal, state, routes);
		}
		return std::abs(state.people[0].position[1] - high) < 0.1f && state.people[0].position[0] > 40;
	};
	for (const auto &[high, ny, goes] : std::array<std::tuple<float, float, bool>, 8>{{{4, 0.87f, true}, {4, 0.8f, true}, {4, 0.6f, false}, {4, 0.5f, false}, {0.64f, 0.5f, true}, {0.64f, 0.89f, true}, {1, 0.6f, true}, {3, 0.6f, false}}}) {
		check(up(high, ny) == goes, "a riser " + std::to_string(high) + " high, normal " + std::to_string(ny) + " up: " + (goes ? "up it" : "not"));
	}
}

// A post 2 thick, 10 wide and 28 high right on the way, as on WATER_RIG_SP at -112.7 183 72 where the fuzz (seeds 1 and 3) left the teammate
// for good, walked at head on: they go round it, as the game's teammate goes round the end of a slab (re/gameplay-ai.md, "On edges,
// steps and walls"), not stop.
void testPost() {
	std::vector<formats::CollisionPolygon> faces{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	const std::array<Vector, 4> top{{{-5, 28, 9}, {-5, 28, 11}, {5, 28, 11}, {5, 28, 9}}};
	faces.push_back({{top[0], top[1], top[2], top[3]}, 12});
	for (std::size_t i = 0; i < 4; ++i) {
		const Vector &a = top[i], &b = top[(i + 1) % 4];
		faces.push_back({{a, b, {b[0], 0, b[2]}, {a[0], 0, a[2]}}, 12});
		faces.push_back({{{a[0], 0, a[2]}, {b[0], 0, b[2]}, b, a}, 12});
	}
	const Ground post(faces);
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	State state = scene(post, {someone(0, -20, 0)});
	state.player.position = {400, 1, -400};
	const std::array<formats::Regions::Route, 1> routes{{{.points = {{0, -20}, {0, 60}}}}};
	state.people[0].mind.route = 0;
	state.people[0].mind.point = 1;
	float farthest = -100;
	for (int i = 0; i < 60 * 10; ++i) {
		think(post, all, arsenal, state, routes);
		farthest = std::max(farthest, state.people[0].position[2]);
	}
	check(farthest > 40, "round a post on the way, met head on: as far as " + std::to_string(farthest));
}

// Boxes 28 high, each as a top and four sides of two faces.
void addBox(std::vector<formats::CollisionPolygon> &faces, float x0, float z0, float x1, float z1) {
	const std::array<Vector, 4> top{{{x0, 28, z0}, {x0, 28, z1}, {x1, 28, z1}, {x1, 28, z0}}};
	faces.push_back({{top[0], top[1], top[2], top[3]}, 12});
	for (std::size_t i = 0; i < 4; ++i) {
		const Vector &a = top[i], &b = top[(i + 1) % 4];
		faces.push_back({{a, b, {b[0], 0, b[2]}, {a[0], 0, a[2]}}, 12});
		faces.push_back({{{a[0], 0, a[2]}, {b[0], 0, b[2]}, b, a}, 12});
	}
}

// Head on at a wall its way leads through, the teammate stops 4.9 from it, where its probe meets it, steps aside and looks for a
// fresh way, and gives up after 15; at a step that is not a stall it forgets them. Met at a slant, it goes along the wall
// (gameplay-collision.md, "The teammate at walls"; gameplay-ai.md, "Finding the way").
void testUnstick() {
	constexpr std::uint32_t kMate = 8, kName = 77;
	std::vector<formats::CollisionPolygon> faces{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	addBox(faces, -1500, 9, 1500, 11);
	const Ground wall(faces);
	Arsenal arsenal = makeArsenal();
	arsenal.bodies[kMate] = {{7, 7, 7, 140, 7, 7}, {}, false, Arsenal::Gun{42, 450, 800, 0.1f, 0}};
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	Person mate = someone(0, -20, 0, kMate);
	mate.name = kName;
	float nearest = -100, first = -100;
	const auto begin = [&](float x, float z) {
		State s = start(wall, {x, 1, z}, 0);
		s.people = {mate};
		arm(kScatter, arsenal, s);
		nearest = first = -100;
		return s;
	};
	const auto run = [&](State &s, float seconds, bool north = false) {
		for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
			// Head on, the player paces to and fro north of the wall, so the way stays square to it.
			const float pace = north ? ((i / 120) % 2 == 0 ? 10.0f : -10.0f) : 10.0f;
			s.player.velocity = {pace, 0};
			s.player.position[0] += pace / 60;
			think(wall, all, arsenal, s, {}, kName);
			nearest = std::max(nearest, s.people[0].position[2]);
			if (first < -99 && s.people[0].mind.tries > 0) {
				first = s.people[0].position[2];
			}
		}
	};
	State state = begin(-10, 120);
	run(state, 8, true);
	// The game's first stop head on was 5.36 from the wall: within a step past where the probe meets it.
	check(9 - first >= rules::kProbeReach && 9 - first < rules::kProbeReach + 1, "head on it stops 4.9 to a step more from the wall: " + std::to_string(9 - first));
	const auto tries = state.people[0].mind.tries;
	check(tries >= 6 && tries <= rules::kMostTries, "a step aside and a fresh way about once a second: " + std::to_string(tries) + " in 8 s");
	run(state, 20, true);
	check(state.people[0].mind.tries == rules::kMostTries, "and gives up after 15: " + std::to_string(state.people[0].mind.tries));
	state.player.position = {state.people[0].position[0] - 60, 1, -60};
	run(state, 6);
	check(state.people[0].mind.tries == 0, "free, it forgets them: " + std::to_string(state.people[0].mind.tries));

	// At 22 degrees to the wall the probe meets it 4.9 sin 22 out, and what is left along it is no stall.
	State slant = begin(-150, 60);
	run(slant, 3);
	const float out = 9 - nearest, expected = rules::kProbeReach * std::sin(std::atan2(0.42f, 1.03f));
	check(slant.people[0].mind.tries == 0 && slant.people[0].position[0] < -40 && std::abs(out - expected) < 0.3f, "met at a slant, it goes along the wall " +
		  std::to_string(out) + " from it, not " + std::to_string(expected) + ", tries " + std::to_string(slant.people[0].mind.tries) + ", at x " + std::to_string(slant.people[0].position[0]));
}

// Off a ledge higher than a step the teammate falls, faster and faster, as the player does; down one lower it is on the floor at once
// (gameplay-ai.md, "On edges, steps and walls").
void testDrop() {
	constexpr std::uint32_t kMate = 8, kName = 77;
	const auto frames = [&](float high) {
		std::vector<formats::CollisionPolygon> faces{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12},
													 {{{-500, high, -500}, {-500, high, 0}, {500, high, 0}, {500, high, -500}}, 12},
													 {{{-500, high, 0}, {-500, 0, 0}, {500, 0, 0}, {500, high, 0}}, 12}};
		const Ground ledge(faces);
		Arsenal arsenal = makeArsenal();
		arsenal.bodies[kMate] = {{7, 7, 7, 140, 7, 7}, {}, false, Arsenal::Gun{42, 450, 800, 0.1f, 0}};
		const formats::AiGrid all = gridOf([](auto, auto) { return true; });
		Person mate = someone(0, -30, 0, kMate);
		mate.name = kName;
		mate.position[1] = high;
		State state = start(ledge, {0, 0, 100}, 0);
		state.people = {mate};
		arm(kScatter, arsenal, state);
		int between = 0, fell = 0;
		for (int i = 0; i < 600 && state.people[0].position[1] > 0; ++i) {
			state.player.velocity = {0, -10};
			state.player.position[2] += 10.0f / 60;
			const Person &one = state.people[0];
			fell = std::max(fell, one.fall < 0 ? 1 : 0);
			think(ledge, all, arsenal, state, {}, kName);
			between += one.position[1] > 0 && one.position[1] < high - 0.01f ? 1 : 0;
		}
		return std::pair{state.people[0].position[1] == 0 && state.people[0].fall == 0, between};
	};
	const auto [down, falling] = frames(20);
	check(down && falling >= 18 && falling <= 30, "off a ledge of 20 it falls for about 0.4 s: " + std::to_string(falling) + " frames between");
	const auto [stepped, at] = frames(5);
	check(stepped && at == 0, "down a step of 5 it is on the floor at once: " + std::to_string(at) + " frames between");
}

// Following, further than 800 from the player the teammate is put where the player was a moment before; at 700 it is not
// (gameplay-ai.md, "Following").
void testLeash() {
	constexpr std::uint32_t kMate = 8, kName = 77;
	const Ground ground = flat(0, 2000);
	Arsenal arsenal = makeArsenal();
	arsenal.bodies[kMate] = {{7, 7, 7, 140, 7, 7}, {}, false, Arsenal::Gun{42, 450, 800, 0.1f, 0}};
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const auto after = [&](float away) {
		Person mate = someone(0, -away, 0, kMate);
		mate.name = kName;
		State state = start(ground, {0, 0, 0}, 0);
		state.people = {mate};
		arm(kScatter, arsenal, state);
		state.player.velocity = {0, -65};
		think(ground, all, arsenal, state, {}, kName);
		return std::hypot(state.people[0].position[0] - state.player.position[0], state.people[0].position[2] - state.player.position[2]);
	};
	const float far = after(850), near = after(700);
	check(far >= 20 && far <= 35, "850 away it is put 20 to 35 behind the player: " + std::to_string(far));
	check(near > 690, "700 away it is not: " + std::to_string(near));
}

// While the script of what it was ordered to use runs for it, the teammate stays there: not put behind the player, nor after one
// who walks (missions-ftb1.md, Scripts).
// FTB1: shots of the other side passing near the teammate drive it out from under them, ending what it was ordered to use: up to 3
// cells the way most toward the shooter, for 3.5 s at most (gameplay-ai.md, "Under fire").
void testUnderFire() {
	constexpr std::uint32_t kMate = 8, kName = 77;
	const Ground open = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.bodies[kMate] = {{7, 7, 7, 140, 7, 7}, {}, false, Arsenal::Gun{42, 450, 800, 0.1f, 0}};
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const auto shotAt = [&](bool underFire) {
		Person mate = someone(20, -20, 0, kMate);
		mate.name = kName;
		State state = start(open, {0, 1, -300}, 0);
		state.people = {mate, someone(20, 60, 180)};
		state.people[1].asleep = false;
		state.people[1].mind.alarmed = true;
		arm(kScatter, arsenal, state);
		state.scripts.threads.push_back({});
		state.scripts.threads.back().who = 2;  // the teammate's ordered use
		state.scripts.threads.back().run = 1;
		struct Seen {
			int pinned = -1, ended = -1;
			std::array<float, 2> refuge{};
			State state;
		} seen;
		for (int i = 0; i < 600 && seen.ended < 0; ++i) {
			state.people[0].health = 1;
			state.people[0].parts = arsenal.bodies[kMate].whole;
			state.shots.clear();
			think(open, all, arsenal, state, {}, kName, {}, rules::kWaking, underFire);
			if (seen.pinned < 0 && state.people[0].mind.pinned > 0) {
				seen.pinned = i;
				seen.refuge = state.people[0].mind.refuge;
				check(state.scripts.threads.empty(), "the use ends at once");
			} else if (seen.pinned >= 0 && state.people[0].mind.pinned <= 0) {
				seen.ended = i;
				seen.state = state;
			}
		}
		seen.state = seen.ended >= 0 ? seen.state : state;
		return seen;
	};
	const auto pinned = shotAt(true);
	check(pinned.pinned >= 0, "shot at, it is under fire");
	check(std::abs(pinned.refuge[0] - 20) < 0.01f && std::abs(pinned.refuge[1] - 10) < 0.01f, "it goes 3 cells toward the shooter: " + std::to_string(pinned.refuge[0]) + " " +
		  std::to_string(pinned.refuge[1]));
	const int lasted = pinned.ended - pinned.pinned;
	check(lasted > 0 && lasted <= 211, "for 3.5 s at most: " + std::to_string(lasted));
	check(pinned.state.people[0].mind.fire == 0 && std::hypot(pinned.state.people[0].position[0] - 20, pinned.state.people[0].position[2] - 10) < formats::AiGrid::kCell, "in that cell, and calm again: " + std::to_string(pinned.state.people[0].mind.fire) + " at " +
		  std::to_string(pinned.state.people[0].position[0]) + " " + std::to_string(pinned.state.people[0].position[2]));
	const auto not1 = shotAt(false);
	check(not1.pinned < 0 && not1.state.scripts.threads.size() == 1, "not in the second game");
}

// Told to fire at will, the teammate fights whom it sees by the game's rules: in its cone, in front and going, or behind and near
// where the game has that (gameplay-ai.md, "Shooting").
void testMateSight() {
	constexpr std::uint32_t kMate = 8, kName = 77;
	const Ground open = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.bodies[kMate] = {{7, 7, 7, 140, 7, 7}, {}, false, Arsenal::Gun{42, 450, 800, 0.1f, 0}};
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const auto fired = [&](float x, float z, const rules::MateSight &sight) {
		Person mate = someone(20, -20, 0, kMate);
		mate.name = kName;
		State state = start(open, {0, 1, -300}, 0);
		state.people = {mate, someone(x, z, 0)};
		arm(kScatter, arsenal, state);
		tell(open, state, kName, Order::FireAtWill);
		std::size_t shots = 0;
		for (int i = 0; i < 120; ++i) {
			state.shots.clear();
			think(open, all, arsenal, state, {}, kName, {}, rules::kWaking, false, sight);
			shots += static_cast<std::size_t>(std::ranges::count(state.shots, 0u, &Shot::by));
		}
		return shots;
	};
	const rules::MateSight first{39 * 2 * 0.0174533f, 100};
	check(fired(20, 180, rules::kMateSight) > 0, "ahead, in its cone");
	check(fired(220, 30, rules::kMateSight) == 0, "not off to its side, standing");
	check(fired(20, -90, rules::kMateSight) == 0, "nor behind");
	check(fired(20, -90, first) > 0 && fired(20, -150, first) == 0, "the first game's sees behind within 100");
	check(fired(221.4f, 188.6f, rules::kMateSight) > 0 && fired(221.4f, 188.6f, first) == 0, "at 44 degrees and 290: within the second game's cone, not the first's");
}

// Put just over a face too steep to stand on (normal y 0.648) and going nowhere, the teammate and an enemy drop onto it and slide
// down at once, as the game's do (gameplay-collision.md, "The teammate on steep ground"); on a flat floor it stays.
void testRestsOnSteep() {
	constexpr std::uint32_t kMate = 8, kName = 77;
	constexpr float kRise = 1.176f;  // tan of the face's slope
	const std::vector<formats::CollisionPolygon> faces{{{{-500, 500 * kRise, -500}, {-500, -500 * kRise, 500}, {500, -500 * kRise, 500}, {500, 500 * kRise, -500}}, 12}};
	const Ground steep(faces);
	Arsenal arsenal = makeArsenal();
	arsenal.bodies[kMate] = {{7, 7, 7, 140, 7, 7}, {}, false, Arsenal::Gun{42, 450, 800, 0.1f, 0}};
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	Person mate = someone(0, 0, 0, kMate);
	mate.name = kName;
	mate.position[1] = 0.3f;
	State state = start(steep, {0, 400 * kRise, -400}, 0);
	Person foe = someone(100, 0, 0, kMate);
	foe.position[1] = 0.3f;
	state.people = {mate, foe};
	arm(kScatter, arsenal, state);
	for (int i = 0; i < 80; ++i) {
		think(steep, all, arsenal, state, {}, kName);
	}
	const Vector &at = state.people[0].position;
	check(at[2] > 5 && std::abs(at[1] + at[2] * kRise) < 1, "slides down the face, on it: " + std::to_string(at[1]) + " at z " + std::to_string(at[2]));
	const Vector &its = state.people[1].position;
	check(its[2] > 5 && std::abs(its[1] + its[2] * kRise) < 1, "and so does an enemy: " + std::to_string(its[1]) + " at z " + std::to_string(its[2]));

	// Steeper than what the body rests on (normal y 0.605): the feet go on its plane, and it slides down all the same.
	constexpr float kSteeper = 1.3159f;
	const std::vector<formats::CollisionPolygon> steeper{{{{-500, 500 * kSteeper, -500}, {-500, -500 * kSteeper, 500}, {500, -500 * kSteeper, 500}, {500, 500 * kSteeper, -500}}, 12}};
	// A floor far under the face, as under a hill, does not draw them through it.
	std::vector<formats::CollisionPolygon> withFloor = steeper;
	withFloor.push_back({{{-500, -900, -500}, {-500, -900, 500}, {500, -900, 500}, {500, -900, -500}}, 12});
	const Ground cliff(withFloor);
	State onCliff = start(cliff, {0, 400 * kSteeper, -400}, 0);
	onCliff.people = {mate};
	arm(kScatter, arsenal, onCliff);
	for (int i = 0; i < 80; ++i) {
		think(cliff, all, arsenal, onCliff, {}, kName);
	}
	const Vector &down = onCliff.people[0].position;
	check(down[2] > 5 && std::abs(down[1] + down[2] * kSteeper) < 0.1f, "and down one steeper still, its feet on it: " + std::to_string(down[1]) + " at z " + std::to_string(down[2]));

	State flatOne = start(flat(), {0, 0, -300}, 0);
	Person still = someone(0, 0, 0, kMate);
	still.name = kName;
	flatOne.people = {still};
	arm(kScatter, arsenal, flatOne);
	for (int i = 0; i < 80; ++i) {
		think(flat(), all, arsenal, flatOne, {}, kName);
	}
	check(flatOne.people[0].position == Vector{0, 0, 0}, "and stays on a floor");
}

// The teammate following the player past what stands in its way: a post met head on, a slab met aslant (POPPY_FIELD's, the user's
// report), a riser 6 high, and plates with nothing under their edge up to 11.5 high. It gets past each as the game's teammate does (re/gameplay-ai.md,
// "On edges, steps and walls").
void testMateGetsPast() {
	constexpr std::uint32_t kMate = 8, kName = 77;
	Arsenal arsenal = makeArsenal();
	arsenal.bodies[kMate] = {{7, 7, 7, 140, 7, 7}, {}, false, Arsenal::Gun{42, 450, 800, 0.1f, 0}};
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const auto block = [](float x0, float z0, float x1, float z1, float high) {
		std::vector<formats::CollisionPolygon> faces{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
		const std::array<Vector, 4> top{{{x0, high, z0}, {x0, high, z1}, {x1, high, z1}, {x1, high, z0}}};
		faces.push_back({{top[0], top[1], top[2], top[3]}, 12});
		for (std::size_t i = 0; i < 4; ++i) {
			const Vector &a = top[i], &b = top[(i + 1) % 4];
			faces.push_back({{a, b, {b[0], 0, b[2]}, {a[0], 0, a[2]}}, 12});
			faces.push_back({{{a[0], 0, a[2]}, {b[0], 0, b[2]}, b, a}, 12});
		}
		return faces;
	};
	// Follows a player standing at to for some seconds, from from; gives each place it stood.
	const auto follow = [&](const Ground &ground, const Vector &from, const Vector &to, float seconds) {
		Person mate = someone(from[0], from[2], 0, kMate);
		mate.name = kName;
		mate.position[1] = from[1];
		State state = start(ground, to, 0);
		state.people = {mate};
		arm(kScatter, arsenal, state);
		std::vector<Vector> path;
		for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
			// The teammate keeps up with a player on the move; this one paces to and fro on the spot.
			state.player.velocity = {(i / 60) % 2 == 0 ? 10.0f : -10.0f, 0};
			think(ground, all, arsenal, state, {}, kName);
			path.push_back(state.people[0].position);
		}
		return path;
	};

	const Ground post(block(-5, 9, 5, 11, 28));
	float farthest = -100;
	for (const Vector &at : follow(post, {0, 0, -40}, {0, 1, 100}, 12)) {
		farthest = std::max(farthest, at[2]);
	}
	check(farthest > 40, "the teammate goes round a post met head on: as far as " + std::to_string(farthest));

	const Ground slab(block(0, 20, 3.4f, 80, 11));
	float nearest = 1000;
	for (const Vector &at : follow(slab, {40, 0, 100}, {-60, 1, -20}, 15)) {
		nearest = std::min(nearest, std::hypot(at[0] + 60, at[2] + 20));
	}
	check(nearest < 40, "round a slab met aslant: nearest the player " + std::to_string(nearest));

	const Ground riser(block(0, -20, 40, 20, 6));
	float most = -100, highest = 0;
	for (const Vector &at : follow(riser, {-40, 0, 0}, {120, 1, 0}, 12)) {
		most = std::max(most, at[0]);
		if (at[0] > 2 && at[0] < 38) {
			highest = std::max(highest, at[1]);
		}
	}
	check(most > 60 && highest > 5.9f, "up a riser 6 high and over: as far as " + std::to_string(most) + ", as high as " + std::to_string(highest));

	for (const float high : {3.0f, 9.0f, 11.0f, 14.0f}) {
		const Ground plate(std::vector<formats::CollisionPolygon>{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12},
																 {{{10, high, -2000}, {10, high, 2000}, {2000, high, 2000}, {2000, high, -2000}}, 12}});
		const Vector at = follow(plate, {-40, 0, 0}, {120, high + 1, 0}, 12).back();
		check(at[0] > 40 && (std::abs(at[1] - high) < 0.1f) == (high <= 11.5f), "onto a plate with nothing under its edge up to 11.5, " + std::to_string(high) + " high: at " + std::to_string(at[0]) + " " + std::to_string(at[1]));
	}
}

void testStaysAtUse() {
	constexpr std::uint32_t kMate = 8, kName = 77;
	const Ground ground = flat(0, 2000);
	Arsenal arsenal = makeArsenal();
	arsenal.bodies[kMate] = {{7, 7, 7, 140, 7, 7}, {}, false, Arsenal::Gun{42, 450, 800, 0.1f, 0}};
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const auto moved = [&](float away, std::uint32_t forWhom) {
		Person mate = someone(0, -away, 0, kMate);
		mate.name = kName;
		State state = start(ground, {0, 0, 0}, 0);
		state.people = {mate};
		arm(kScatter, arsenal, state);
		state.scripts.threads.push_back({});
		state.scripts.threads.back().who = forWhom;
		state.scripts.threads.back().run = 1;
		state.player.velocity = {0, -65};
		for (int i = 0; i < 30; ++i) {
			think(ground, all, arsenal, state, {}, kName);
		}
		return std::abs(state.people[0].position[2] + away);
	};
	check(moved(850, 2) < 0.01f && moved(200, 2) < 0.01f, "it stays, far or near");
	check(moved(850, 1) > 100 && moved(200, 1) > 0.5f, "where the script is the player's, it follows");
}

// Behind a face that looks the way they go, as from inside something whose faces look out: the push of the face once they are
// past it is along their way, not a wall across it, and they go on out (MOROCCO_CONVOY's teammate stopped so at 2934.5 -270 4806,
// fuzz seeds 1 to 3). The game does not push from behind a face (re/gameplay-collision.md).
void testOutOfBehind() {
	const auto wall = [](bool flipped) {
		std::vector<formats::CollisionPolygon> faces{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
		const Vector a{0, 0, -200}, b{0, 0, 200}, c{0, 28, 200}, d{0, 28, -200};
		faces.push_back(flipped ? formats::CollisionPolygon{{d, c, b, a}, 12} : formats::CollisionPolygon{{a, b, c, d}, 12});
		return Ground(faces);
	};
	const Ground one = wall(false), other = wall(true);
	// The one whose face looks west, to -x: pushes west who is just west of it.
	const Ground &out = one.clear({-1, 3, 0})[0] < 0 ? one : other;
	check(out.clear({-1, 3, 0})[0] < 0 && out.clear({1, 3, 0}) == std::array<float, 2>{}, "a face that looks west, and nothing behind it");
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	State state = scene(out, {someone(8, 0, -90)});
	state.player.position = {400, 1, -400};
	const std::array<formats::Regions::Route, 1> routes{{{.points = {{8, 0}, {-60, 0}}}}};
	state.people[0].mind.route = 0;
	state.people[0].mind.point = 1;
	for (int i = 0; i < 60 * 10; ++i) {
		think(out, all, arsenal, state, routes);
	}
	check(state.people[0].position[0] < -40, "out through the back of a face: as far west as " + std::to_string(state.people[0].position[0]));
}

// In the corner of a wall to the north and a box to the east, with the way south-east past the box: the side kept along the wall
// before is not kept along the box, which goes another way, as POLAND_MINE's teammate kept it into the corner (fuzz seed 2).
void testCorner() {
	std::vector<formats::CollisionPolygon> faces{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	addBox(faces, 0, -30, 20, 12);
	addBox(faces, -60, 10, 0, 12);
	const Ground corner(faces);
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	State state = scene(corner, {someone(-2.3f, 6, 90)});
	state.player.position = {400, 1, -400};
	const std::array<formats::Regions::Route, 1> routes{{{.points = {{-2.3f, 6}, {30, -50}}}}};
	state.people[0].mind.route = 0;
	state.people[0].mind.point = 1;
	state.people[0].mind.aside = -1;  // north at the box, as along the wall west of the way
	float least = 100;
	for (int i = 0; i < 60 * 10; ++i) {
		think(corner, all, arsenal, state, routes);
		least = std::min(least, state.people[0].position[2]);
	}
	check(least < -35, "out of a corner, past the box the way leads round: as far south as " + std::to_string(least));
}

void testBoxSide() {
	std::vector<formats::CollisionPolygon> box{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	const std::array<Vector, 4> top{{{0, 6, 0}, {0, 6, 20}, {40, 6, 20}, {40, 6, 0}}};
	box.push_back({{top[0], top[1], top[2], top[3]}, 12});
	for (std::size_t i = 0; i < 4; ++i) {
		const Vector &a = top[i], &b = top[(i + 1) % 4];
		box.push_back({{a, b, {b[0], 0, b[2]}, {a[0], 0, a[2]}}, 12});
		box.push_back({{{a[0], 0, a[2]}, {b[0], 0, b[2]}, b, a}, 12});
	}
	const Ground beside(box);
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	State state = scene(beside, {someone(-30, 26, 90)});
	state.player.position = {400, 1, -400};
	const std::array<formats::Regions::Route, 1> routes{{{.points = {{-30, 26}, {70, 19.5f}}}}};
	state.people[0].mind.route = 0;
	state.people[0].mind.point = 1;
	float most = -1000, highest = 0;
	int pressed = 0;
	for (int i = 0; i < 60 * 20; ++i) {
		think(beside, all, arsenal, state, routes);
		const Vector &at = state.people[0].position;
		most = std::max(most, at[0]);
		if (at[0] > 0 && at[0] < 40 && most < 60) {
			highest = std::max(highest, at[1]);
			if (const auto push = beside.clear(at); at[1] < 1 && std::hypot(push[0], push[1]) > rules::kBeside / 2) {
				++pressed;
			}
		}
	}
	check(most > 60 && highest > 5.9f && pressed < 15, "along the side of a box 6 high they go up onto it: as far as " + std::to_string(most) + ", as high as " + std::to_string(highest) +
														 ", pressed to its riser for " + std::to_string(pressed) + " steps");
}

// Along the foot of a rise as steep as 60 degrees and 15 high, from as deep in it as the fuzz left one on POPPY_FIELD's plateau at
// 388 -38 -130, pushed 4.8, and from out of it: they step out to no deeper than the game's teammate goes, and go on along it, as the
// game's teammate does from that place (re/gameplay-ai.md, "On edges, steps and walls"), not stay in it or stop there for good.
void testRise() {
	std::vector<formats::CollisionPolygon> walls{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	const Vector a0{-300, 0, 0}, b0{300, 0, 0}, a1{-300, 15, 8.66f}, b1{300, 15, 8.66f};
	walls.push_back({{a0, b0, b1, a1}, 12});
	walls.push_back({{a1, b1, b0, a0}, 12});
	const Ground rise(walls);
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	for (const float from : {3.0f, -1.0f, -2.0f, -2.5f}) {
		State state = scene(rise, {someone(-150, -from, 90)});
		state.player.position = {400, 1, -400};
		const std::array<formats::Regions::Route, 1> routes{{{.points = {{-150, -from}, {150, -from}}}}};
		state.people[0].mind.route = 0;
		state.people[0].mind.point = 1;
		const auto start = rise.clear(state.people[0].position);
		float most = -1000, deepest = 0;
		for (int i = 0; i < 60 * 40; ++i) {
			think(rise, all, arsenal, state, routes);
			most = std::max(most, state.people[0].position[0]);
			if (i > 60) {
				const auto push = rise.clear(state.people[0].position);
				deepest = std::max(deepest, std::hypot(push[0], push[1]));
			}
		}
		check(most > 140 && deepest < 4.3f, "along the foot of a steep rise, begun pushed " + std::to_string(std::hypot(start[0], start[1])) + ": as far as " + std::to_string(most) + ", pushed at most " + std::to_string(deepest) + " after 1 s");
	}
}

// In a passage too narrow to go round, those who meet there get past one another, and who stands there is passed.
void testNarrow() {
	std::vector<formats::CollisionPolygon> walls{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}};
	for (const float x : {-6.0f, 6.0f}) {
		walls.push_back({{{x, 0, -500}, {x, 0, 500}, {x, 200, 500}, {x, 200, -500}}, 12});
		walls.push_back({{{x, 200, -500}, {x, 200, 500}, {x, 0, 500}, {x, 0, -500}}, 12});
	}
	const Ground passage(walls);
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	for (const bool comes : {true, false}) {
		State state = scene(passage, {someone(0, 140, 180), someone(0, 60, 0, comes ? kGuard : kVillager)});
		state.player.position = {400, 1, 60};
		const std::array<formats::Regions::Route, 2> routes{{{.points = {{0, 140}, {0, 20}}}, {.points = {{0, 60}, {0, 180}}}}};
		state.people[0].mind.route = 0;
		state.people[0].mind.point = 1;
		if (comes) {
			state.people[1].mind.route = 1;
			state.people[1].mind.point = 1;
		}
		float least = 1000, most = -1000;
		for (int i = 0; i < 60 * 30; ++i) {
			think(passage, all, arsenal, state, routes);
			least = std::min(least, state.people[0].position[2]);
			most = std::max(most, state.people[1].position[2]);
		}
		check(least < 30 && (!comes || most > 170), std::string(comes ? "two who meet" : "one who meets another who stands") + " in a narrow passage get past: " + std::to_string(least) + " " + std::to_string(most));
	}
}

void testBlows() {
	const Ground open = flat();
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	const Arsenal arsenal = makeArsenal();
	const auto run = [&](Person person, int steps, std::vector<int> &blows) {
		State state = scene(open, {person});
		std::size_t shots = 0;
		for (int i = 0; i < steps; ++i) {
			state.shots.clear();
			const float before = state.player.health;
			think(open, all, arsenal, state);
			shots += state.shots.size();
			if (state.player.health < before - 0.2f) {
				blows.push_back(i);
				check(before - state.player.health > 0.299f && before - state.player.health < 0.381f, "takes a third");
				check(state.people[0].flinch == kTheirBlowClip && state.people[0].reels > 1.6f, "and is seen");
			}
			state.player.health = 1;
			// As the combat's step does.
			Person &one = state.people[0];
			one.reels = std::max(one.reels - rules::kStep, 0.0f);
			one.flinch = one.reels > 0 ? one.flinch : Clip::None;
		}
		check(shots == 0, "nobody shoots from there");
		return state.people[0];
	};
	std::vector<int> blows;
	run(someone(0, 18, 180), 600, blows);
	check(blows.size() == 3 && blows[0] < 40 && std::abs(blows[1] - blows[0] - 198) < 4 && std::abs(blows[2] - blows[1] - 198) < 4, "every 3.3 s");
	blows.clear();
	run(someone(0, 18, 0), 100, blows);
	check(blows.empty(), "not who looks the other way and has noticed nobody");
	// Nobody farther away is struck.
	State state = scene(open, {someone(0, 24, 180)});
	for (int i = 0; i < 200; ++i) {
		state.player.health = 1;
		think(open, kNowhere, arsenal, state);
		check(state.people[0].flinch == Clip::None, "nor from farther away");
	}
	state = scene(open, {someone(0, 18, 180)});
	state.people[0].mind.alarmed = true;
	state.player.health = 0.1f;
	for (int i = 0; i < 300; ++i) {
		think(open, all, arsenal, state);
		state.people[0].reels = 0;
	}
	check(state.player.health == 0, "till one is dead");
	// The teammate is, and not who else is there.
	for (const bool teammate : {true, false}) {
		state = scene(open, {someone(0, 100, 180), someone(0, 85, 0, kVillager)});
		state.player.position = {0, 1, 400};
		state.people[1].name = 77;
		state.people[1].side = kMateSide;
		state.people[0].mind.alarmed = true;
		float least = 1;
		for (int i = 0; i < 120; ++i) {
			think(open, all, arsenal, state, {}, teammate ? 77 : 0);
			state.people[0].reels = std::max(state.people[0].reels - rules::kStep, 0.0f);
			least = std::min(least, state.people[1].health);
		}
		check(teammate ? least > 0.61f && least < 0.71f : least == 1, "the teammate once in two seconds: " + std::to_string(least));
	}
}

void testMate() {
	constexpr std::uint32_t kMate = 8, kName = 77;
	const Ground open = flat();
	Arsenal arsenal = makeArsenal();
	arsenal.bodies[kMate] = {{7, 7, 7, 140, 7, 7}, {}, false, Arsenal::Gun{42, 450, 800, 0.1f, 0}};
	const formats::AiGrid all = gridOf([](auto, auto) { return true; });
	// Beside the player, who looks along +z.
	const auto begin = [&](std::vector<Person> others = {}) {
		Person mate = someone(20, -20, 0, kMate);
		mate.name = kName;
		others.insert(others.begin(), mate);
		State state = start(open, {0, 1, 0}, 0);
		state.people = std::move(others);
		arm(kScatter, arsenal, state);
		return state;
	};
	float fastest = 0;
	const auto run = [&](State &state, int steps, float forward = 0) {
		fastest = 0;
		std::size_t shots = 0;
		for (int i = 0; i < steps; ++i) {
			state.player.velocity = {0, -forward};
			state.player.position[2] += forward / 60;
			state.shots.clear();
			const Vector before = state.people[0].position;
			think(open, all, arsenal, state, {}, kName);
			fastest = std::max(fastest, std::hypot(state.people[0].position[0] - before[0], state.people[0].position[2] - before[2]) * 60);
			shots += static_cast<std::size_t>(std::ranges::count(state.shots, 0u, &Shot::by));
		}
		return shots;
	};
	const auto away = [](const State &state) { return std::hypot(state.people[0].position[0] - state.player.position[0], state.people[0].position[2] - state.player.position[2]); };
	State state = begin();
	run(state, 60, 30);
	check(fastest == 0 && away(state) < 57, "stays at first");
	run(state, 90, 60);
	check(fastest > 30 && fastest < 67.1f && state.people[0].mind.going, "then follows, and runs to catch up");
	run(state, 400, 0);
	check(!state.people[0].mind.going && away(state) > 6 && away(state) < 52, "and rests not far off");
	const Vector rests = state.people[0].position;
	state.player.yaw = 2;
	run(state, 120, 0);
	check(state.people[0].position == rests, "does not move when the player turns");
	state.player.yaw = 0;
	run(state, 30, 20);
	run(state, 120, 0);
	check(away(state) < 55, "again");
	// Whoever goes slowly is followed at a walk.
	state = begin();
	state.people[0].mind.counted = true;
	run(state, 240, 15);
	check(fastest > 15 && fastest < 19, "at a walk");
	// To the player, if nobody can get to where they should be.
	const formats::AiGrid narrow = gridOf([](std::uint32_t x, std::uint32_t) { return x < 21; });
	state = begin();
	state.people[0].position = {-5, 0, -20};
	state.people[0].mind.counted = state.people[0].mind.placed = true;
	state.people[0].mind.place = {100, 100};
	state.player.position = {0, 0, 90};
	for (int i = 0; i < 400; ++i) {
		think(open, narrow, arsenal, state, {}, kName);
	}
	check(away(state) < 32 && !state.people[0].mind.placed, "to the player");
	// Stances, after a while, and upright to go.
	state = begin();
	state.player.stance = Stance::Crouching;
	run(state, 120);
	check(state.people[0].stance == Stance::Standing, "not at once");
	run(state, 30);
	check(state.people[0].stance == Stance::Crouching, "as the player");
	state.player.stance = Stance::Prone;
	run(state, 150);
	check(state.people[0].stance == Stance::Prone, "and lies");
	state.people[0].mind.counted = true;
	run(state, 90, 30);
	check(state.people[0].mind.going && state.people[0].stance == Stance::Standing, "upright to go");

	// Deploy: what it can throw, each once, where the player looks.
	{
		Arsenal throws = arsenal;
		throws.bodies[kMate].throws = {91, 92};
		throws.carried[91] = {91, 98, 110, 0};
		throws.carried[92] = {92, 98, 110, 0};
		State thrown = begin();
		check(!deploy(open, throws, thrown, kName, 2) && !deploy(open, throws, thrown, 99, 0) && thrown.thrown.empty(), "not what it does not carry, nor by someone else");
		const auto one = deploy(open, throws, thrown, kName, 1);
		check(one && thrown.thrown.size() == 1 && thrown.thrown[0].item == 92 && one->velocity[2] > 0 && thrown.people[0].deployed == 2, "the second, ahead");
		check(!deploy(open, throws, thrown, kName, 1) && thrown.thrown.size() == 1, "once");
		thrown.people[0].health = 0;
		check(!deploy(open, throws, thrown, kName, 0), "not by the dead");
	}

	// Orders.
	state = begin();
	state.people[0].mind.counted = true;
	tell(open, state, kName, Order::HoldPosition);
	run(state, 240, 60);
	check(away(state) > 200 && state.people[0].position[2] == -20, "holds position");
	tell(open, state, kName, Order::Follow);
	state.player.position[2] = 100;
	run(state, 400);
	check(away(state) < 40, "comes back");
	state = begin({someone(0, 100, 0)});
	tell(open, state, kName, Order::FireAtWill);
	check(run(state, 60) > 0, "fires at will, soon");
	run(state, 240);
	check(state.people[1].health <= 0, "and kills who has noticed nobody");
	state = begin({someone(0, 100, 0)});
	tell(open, state, kName, Order::FireAtWill);
	run(state, 5);
	tell(open, state, kName, Order::HoldFire);
	check(run(state, 300) == 0, "holds fire again");
	// Strikes who is within reach: they are thrown, not hurt.
	{
		state = begin({someone(20, -5, 0)});
		tell(open, state, kName, Order::FireAtWill);
		int blows = 0;
		std::size_t shots = 0;
		bool blown = false;
		for (int i = 0; i < 150; ++i) {
			state.shots.clear();
			Person &mate = state.people[0], &other = state.people[1];
			other.position = {20, 0, -5};
			other.mind = {};
			other.mind.wait = 100;
			const float before = mate.reels;
			think(open, kNowhere, arsenal, state, {}, kName);
			blows += mate.reels > before ? 1 : 0;
			blown = blown || (other.blown[2] > 90 && other.blown[1] > 0);
			mate.reels = std::max(mate.reels - rules::kStep, 0.0f);
			mate.flinch = mate.reels > 0 ? mate.flinch : Clip::None;
			other.reels = 0;
			shots += state.shots.size();
			check(other.health == 1, "unhurt");
		}
		check(blows == 1 && blown && shots == 0, "the teammate strikes: " + std::to_string(blows));
	}
	// Fills the magazine as enemies do, and stands meanwhile.
	{
		Arsenal few = arsenal;
		few.bodies[kMate].gun->rounds = 5;
		state = begin({someone(0, 100, 0)});
		tell(open, state, kName, Order::FireAtWill);
		std::vector<int> shots;
		for (int i = 0; i < 900 && shots.size() < 6; ++i) {
			state.shots.clear();
			state.people[1].health = 1;
			state.people[1].parts = few.bodies[kGuard].whole;
			state.people[1].mind = {};
			think(open, all, few, state, {}, kName);
			Person &one = state.people[0];
			one.reels = std::max(one.reels - rules::kStep, 0.0f);
			one.flinch = one.reels > 0 ? one.flinch : Clip::None;
			for (std::ptrdiff_t n = std::ranges::count(state.shots, 0u, &Shot::by); n > 0; --n) {
				shots.push_back(i);
			}
			check(one.reels <= 0 || !one.mind.going, "stands");
		}
		check(shots.size() == 6 && shots[5] - shots[4] >= 96, "after five rounds nothing for 1.6 s");
	}
	// To where the crosshair is, and stays there.
	state = begin();
	state.player.pitch = -0.2f;
	const auto aimed = aimedAt(open, state.player, 1000);
	const float far = aimed ? aimed->at[2] : 0;
	check(aimed && far > 60 && std::abs(aimed->at[1]) < 0.1f, "the ground ahead");
	tell(open, state, kName, Order::MoveTo);
	run(state, 30);
	check(state.people[0].mind.sent && fastest > 42 && fastest < 60, "goes");
	run(state, 60, 60);
	check(std::abs(state.people[0].mind.place[1] - far) < 4, "to there, whatever the player does");
	run(state, 400, 10);
	const Person &there = state.people[0];
	check(!there.mind.sent && std::hypot(there.position[0] - aimed->at[0], there.position[2] - far) < 20, "is there");
	const Vector stays = there.position;
	run(state, 300, 60);
	check(state.people[0].position == stays, "and stays");
	tell(open, state, kName, Order::MoveTo);
	tell(open, state, kName, Order::HoldPosition);
	run(state, 60);
	check(state.people[0].position == stays, "or stops on the way");
	// To plant a satchel: at a wall that is a node's.
	constexpr std::uint32_t kPlace = 55;
	const std::vector<formats::CollisionPolygon> walled{{{{-2000, 0, -2000}, {-2000, 0, 2000}, {2000, 0, 2000}, {2000, 0, -2000}}, 12}, {{{500, 0, 100}, {-500, 0, 100}, {-500, 200, 100}, {500, 200, 100}}, 12, kPlace}};
	const Ground place(walled);
	state = begin();
	state.player.pitch = -0.2f;
	const State asBefore = state;
	tell(open, state, kName, Order::Plant, 0);
	check(state == asBefore, "no place for a satchel");
	state.player.pitch = 0;
	tell(place, state, kName, Order::Plant, kPlace);
	check(state.people[0].mind.sent && state.people[0].mind.plants == kPlace && !state.people[0].mind.stays, "goes to plant");
	const auto planting = [&](State &s, const formats::AiGrid &grid) {
		for (int i = 0; i < 900 && s.satchels.empty(); ++i) {
			think(place, grid, arsenal, s, {}, kName);
			if (!s.people[0].mind.sent && s.people[0].mind.plants == 0) {
				return i;
			}
		}
		return s.satchels.empty() ? 900 : 0;
	};
	State planted = state;
	planting(planted, all);
	check(planted.satchels.size() == 1 && planted.satchels[0].node == kPlace && planted.satchels[0].left == rules::kSatchel && std::abs(planted.satchels[0].at[2] - 97) < 4, "has planted");
	State told = planted;
	tell(place, told, kName, Order::Plant, kPlace);
	check(told.people[0].mind.plants == 0, "not a second one there");
	const Vector beside = planted.people[0].position;
	think(place, all, arsenal, planted, {}, kName);
	check(planted.people[0].position == beside && !planted.people[0].mind.fled, "not at once");
	planted.satchels[0].left = 5;
	for (int i = 0; i < 600; ++i) {
		think(place, all, arsenal, planted, {}, kName);
	}
	const auto &at = planted.satchels[0].at;
	check(std::hypot(planted.people[0].position[0] - at[0], planted.people[0].position[2] - at[2]) > rules::kFlees - 2 * rules::kSentNear && planted.people[0].mind.fled, "and has run off");
	planted.satchels.clear();
	think(place, all, arsenal, planted, {}, kName);
	check(!planted.people[0].mind.fled && !planted.people[0].mind.stays, "until it has gone off");
	State follows = state;
	tell(place, follows, kName, Order::Follow);
	check(!follows.people[0].mind.sent && follows.people[0].mind.plants == 0, "called back");
	const formats::AiGrid nowhere = gridOf([](std::uint32_t, std::uint32_t) { return false; });
	planting(state, nowhere);
	check(state.satchels.empty() && state.people[0].mind.plants == 0, "cannot get there");
	// Nobody gets there.
	state = begin();
	state.player.pitch = -0.2f;
	tell(open, state, kName, Order::MoveTo);
	const formats::AiGrid none = gridOf([](std::uint32_t, std::uint32_t) { return false; });
	for (int i = 0; i < 60; ++i) {
		think(open, none, arsenal, state, {}, kName);
	}
	check(!state.people[0].mind.sent && state.people[0].mind.stays && state.people[0].position[2] == -20, "no way");
	// Turns to it.
	state = begin();
	state.player.pitch = -0.2f;
	state.player.yaw = 1.5f;
	state.people[0].yaw = -2;
	tell(open, state, kName, Order::Cover);
	run(state, 240, 60);
	check(state.people[0].position[2] == -20 && state.people[0].yaw > 1 && state.people[0].yaw < 2, "covers it, and stays");
	// Nothing there.
	state = begin();
	state.player.pitch = 0.4f;
	const State sky = state;
	tell(open, state, kName, Order::MoveTo);
	tell(open, state, kName, Order::Cover);
	check(state == sky, "nothing to go to");
	const State before = state;
	tell(open, state, 0, Order::FireAtWill);
	tell(open, state, 1234, Order::FireAtWill);
	check(state == before, "nobody to be told");

	// Holds fire until one of the two was hit.
	state = begin({someone(0, 100, 0)});
	state.player.position = {0, 0, -60};
	check(run(state, 360) == 0 && state.people[1].health == 1, "an enemy who has noticed nobody is not shot at");
	state.people[1].mind.alarmed = true;
	state.people[1].mind.wait = 100;
	check(run(state, 120) == 0, "nor who has not hit anybody");
	state = begin({someone(0, 100, 180)});
	int first = -1, answered = -1;
	for (int i = 0; i < 1200 && answered < 0 && state.people[1].health > 0; ++i) {
		state.player.health = 1;
		state.player.parts = arsenal.player.whole;
		state.people[0].health = 1;
		state.people[0].parts = arsenal.bodies[kMate].whole;
		state.shots.clear();
		think(open, all, arsenal, state, {}, kName);
		for (const Shot &shot : state.shots) {
			first = first < 0 && shot.by == 1 && (shot.who == kThePlayer || shot.who == 0) ? i : first;
			answered = answered < 0 && shot.by == 0 ? i : answered;
		}
	}
	check(first >= 0 && answered - first > 70 && answered - first < 160, "answers about a second and a half after a hit");
	for (int i = 0; i < 900 && state.people[1].health > 0; ++i) {
		state.player.health = state.people[0].health = 1;
		state.people[0].parts = arsenal.bodies[kMate].whole;
		state.shots.clear();
		think(open, all, arsenal, state, {}, kName);
	}
	check(state.people[1].health <= 0, "and kills");
	// Enemies see the teammate as well as the player, and the nearer one first.
	state = begin({someone(20, 60, 180)});
	state.player.position = {0, 0, -790};  // out of sight, within the leash
	state.people[1].asleep = false;
	run(state, 1);
	state.player.position = {0, 0, -300};
	bool atMate = false;
	for (int i = 0; i < 300; ++i) {
		state.shots.clear();
		think(open, all, arsenal, state, {}, kName);
		atMate = atMate || std::ranges::any_of(state.shots, [](const Shot &shot) { return shot.by == 1; });
	}
	check(atMate && state.people[0].health < 1 && state.player.health == 1, "they shoot at the teammate");
	state.people[0].health = 0;
	const Vector lies = state.people[0].position;
	run(state, 200, 60);
	check(state.people[0].position == lies, "the dead do not follow");
	// The same again from a saved state.
	state = begin({someone(0, 100, 180)});
	for (int i = 0; i < 400; ++i) {
		const auto copy = load(save(state, {}), {});
		State other = copy ? *copy : State{};
		run(other, 1, 20);
		run(state, 1, 20);
		check(copy && other == state, "and goes on the same");
	}
}

void put(std::vector<std::byte> &bytes, std::size_t at, std::uint32_t value) {
	if (bytes.size() < at + 4) {
		bytes.resize(at + 4);
	}
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

// Two maps, the second with another end.
std::vector<std::byte> entryOf() {
	std::vector<std::byte> out;
	put(out, 0, 2);
	std::size_t at = 0x40;
	for (std::uint32_t k = 0; k < 2; ++k) {
		put(out, 0x0C + 4 * k, static_cast<std::uint32_t>(at));
		const std::array<float, 6> box{0, 1, 2, 30, 4, 22};
		for (std::size_t i = 0; i < 6; ++i) {
			put(out, at + 4 * i, std::bit_cast<std::uint32_t>(box[i]));
		}
		put(out, at + 0x18, 3);
		put(out, at + 0x1C, 2);
		put(out, at + 0x70, 4);
		const auto here = [&](std::size_t from) { return static_cast<std::uint32_t>(at + from); };
		put(out, at + 0x110, here(0x160));
		put(out, at + 0x150, here(0x200));
		put(out, at + 0x160, here(0x170));
		put(out, at + 0x170 + 0x64, here(0x1E0));
		put(out, at + 0x170 + 0x68, here(0x1F0));
		const std::array<std::uint32_t, 4> cells{3u << 27 | 2u << 20 | 11u << 10 | 5, 10u << 10 | 0xFF, 31u << 27 | 0xFF, 1u << 27 | 1u << 26 | 3u << 20 | 1u << 10};
		for (std::size_t i = 0; i < 4; ++i) {
			put(out, at + 0x1E0 + 4 * i, cells[i]);
		}
		const std::array<std::uint32_t, 6> rows{3u << 16 | 1, 0, 0, 2u << 16, 2, 0};
		for (std::size_t i = 0; i < 6; ++i) {
			put(out, at + 0x200 + 4 * i, rows[i]);
		}
		at += 0x218;
		for (std::uint32_t i = 0; i < 2 * k; ++i) {
			put(out, at, 0xEEEEEEEE);
			at += 4;
		}
	}
	return out;
}

void testGrid() {
	const std::vector<std::byte> entry = entryOf();
	const auto grid = formats::parseAiGrid(entry);
	check(grid && grid->maps.size() == 2, "two maps");
	if (!grid) {
		return;
	}
	for (const formats::AiGrid::Map &map : grid->maps) {
		check(map.low == std::array<float, 3>{0, 1, 2} && map.high == std::array<float, 3>{30, 4, 22} && map.width == 3 && map.depth == 2, "its box");
		constexpr std::uint8_t kNo = formats::AiGrid::kBlocked;
		check(map.at(0, 0) == kNo && map.at(1, 0) == 3 && map.at(2, 0) == kNo && map.at(0, 1) == kNo && map.at(1, 1) == 1 && map.at(2, 1) == kNo, "its cells");
		check(map.kindAt(1, 0) == 11 && map.kindAt(1, 1) == 1 && map.kindAt(2, 0) == 10 && map.kindAt(0, 0) == 10 && map.kindAt(0, 9) == 10, "and their kinds");
		check(!map.roofedAt(1, 0) && map.roofedAt(1, 1) && map.roofedAt(0, 0) && map.roofedAt(0, 9) && map.roofedAt(-1, 0), "and roofs");
		check(map.shadeAt(1, 0) == 2 && map.shadeAt(1, 1) == 3 && map.shadeAt(2, 0) == 0 && !map.shadeAt(0, 0) && !map.shadeAt(-1, 0), "and how dark they are");
		check(map.at(-1, 0) == kNo && map.at(0, -1) == kNo && map.at(0, 2) == kNo && map.at(3, 0) == kNo, "and none beside them");
	}
	for (std::size_t size = 0; size < entry.size(); ++size) {
		const auto cut = formats::parseAiGrid(std::span(entry).first(size));
		check(!cut || cut->maps.size() < 3, "cut off");
	}
	check(!formats::parseAiGrid(std::span(entry).first(0x200)), "a map that is cut off");
	const auto refused = [&](std::size_t at, std::uint32_t value, const std::string &what) {
		std::vector<std::byte> bad = entry;
		put(bad, at, value);
		check(!formats::parseAiGrid(bad), what);
	};
	refused(0, 13, "too many maps");
	refused(0x0C, 0xFFFFFFF0, "a map outside");
	refused(0x10, 0x50, "maps over one another");
	refused(0x40, 0x7FC00000, "a box that is no number");
	refused(0x40 + 0x70, 0xFFFFFFFF, "more cells than there can be");
	refused(0x40 + 0x1C, 0xFFFFFFFF, "more rows than there can be");
	refused(0x40 + 0x70, 3, "fewer cells than the rows have");
	refused(0x40 + 0x200, 1u << 16 | 3, "a row that ends before it begins");
	refused(0x40 + 0x200, 9u << 16 | 1, "a row that is too wide");
	refused(0x40 + 0x204, 1, "a row that begins elsewhere");
	refused(0x40 + 0x110, 0xFFFFFFF0, "layers outside");
	refused(0x40 + 0x160, 0xFFFFFFF0, "a layer outside");
	refused(0x40 + 0x1D4, 0xFFFFFFF0, "cells outside");
	refused(0x40 + 0x1D8, 0x10, "cells that end before they begin");
	refused(0x40 + 0x150, 0xFFFFFFF0, "rows outside");
	const Ground floor = flat();
	std::mt19937 random(5);
	for (int i = 0; i < 20000; ++i) {
		std::vector<std::byte> noise = entry;
		for (int k = 0; k < 3; ++k) {
			noise[random() % noise.size()] = static_cast<std::byte>(random());
		}
		if (const auto made = formats::parseAiGrid(noise)) {
			for (const formats::AiGrid::Map &map : made->maps) {
				(void)map.at(1, 1);
			}
			(void)wayTo(*made, floor, {5, 2, 5}, {15, 2, 15});
		}
	}
}

}  // namespace

void testFriends() {
	const Ground open = flat();
	const Arsenal arsenal = makeArsenal();
	const auto ally = [](float x, float z, float degrees, std::uint32_t type = kGuard) {
		Person out = someone(x, z, degrees, type);
		out.side = kFriend | 0x04000000;
		out.group = 3;
		return out;
	};
	check(allied(arsenal, ally(0, 0, 0)) && !allied(arsenal, ally(0, 0, 0, kVillager)) && !allied(arsenal, someone(0, 0, 0)), "who does");
	// Far from a player behind a wall.
	const Ground walled = flat(30);
	const auto fought = [&](State &state, int most = 1800) {
		return until(walled, state, most, [](const State &s) { return s.people[0].health <= 0 || s.people[1].health <= 0; });
	};
	int friends = 0, enemies = 0;
	for (std::uint64_t seed = 1; seed <= 40; ++seed) {
		State state = scene(walled, {ally(0, 60, 0), someone(0, 140, 180)});
		state.random = seed * 7919;
		const int steps = fought(state);
		check(steps > 10, "they fight");
		check(state.player.health == 1, "not the player");
		for (const Person &person : state.people) {
			check(person.health == 0 || person.health == 0.5f || person.health == 1, "half at a time");
		}
		friends += state.people[1].health <= 0 ? 1 : 0;
		enemies += state.people[0].health <= 0 ? 1 : 0;
	}
	check(friends > 8 && enemies > 8, "as equals: " + std::to_string(friends) + " and " + std::to_string(enemies));
	State state = scene(walled, {ally(0, 60, 180), someone(0, 250, 180)});
	check(fought(state, 600) < 0, "too far");
	state = scene(walled, {ally(0, -60, 0), someone(0, 100, 180)});
	check(fought(state, 300) < 0, "not through a wall");
	// Who has surrendered is left alone, and a friend does not shoot a friend or the player.
	state = scene(open, {ally(0, 60, 0), someone(0, 140, 180)});
	state.people[1].surrendered = true;
	check(fought(state, 600) < 0 && state.people[1].health == 1, "surrendered");
	state = scene(open, {ally(0, 60, 180), ally(20, 100, 180)});
	check(until(open, state, 600, [](const State &s) { return !s.shots.empty(); }) < 0, "among friends");
	// Those who do not fight are counted among who is awake, and shot at by nobody.
	state = scene(open, {ally(0, 60, 180, kVillager), someone(0, 100, 180)});
	state.player.health = 0;
	state.people[0].asleep = true;
	settle(arsenal, state);
	check(state.people[0].side == (kFriend | sim::kEnemy | 0x04000000), "neither side");
	until(open, state, 300, never);
	check(!state.people[0].asleep && state.people[0].health == 1, "left alone");
	// And turn if they are told to look somewhere.
	state = scene(open, {ally(0, 60, 180, kVillager)});
	state.people[0].mind.heading = 0;
	state.people[0].mind.turning = true;
	until(open, state, 300, never);
	check(faces(state, 0), "a villager looks where they are told to");
	std::vector<Person> many(9, ally(0, 0, 0, kVillager));
	for (std::size_t i = 0; i < many.size(); ++i) {
		many[i].position[2] = 20 + 5 * static_cast<float>(i);
	}
	many.push_back(someone(0, 280, 180));
	state = scene(open, many);
	until(open, state, 2, never);
	check(std::ranges::count(state.people, false, &Person::asleep) == 8 && state.people.back().asleep, "eight of all");
}

int main() {
	testGrid();
	testWays();
	testRunning();
	testAwake();
	testPatrols();
	testSent();
	testReeling();
	testReloading();
	testDoors();
	testRound();
	testNarrow();
	testSlab();
	testWaking();
	testRise();
	testBoxSide();
	testCorner();
	testOutOfBehind();
	testLeaning();
	testBareEdges();
	testWalkBack();
	testSlopes();
	testPost();
	testUnstick();
	testDrop();
	testLeash();
	testStaysAtUse();
	testUnderFire();
	testRestsOnSteep();
	testMateGetsPast();
	testMateSight();
	testBlows();
	testMate();
	testFriends();
	testSight();
	testTurning();
	testShooting();
	return failures == 0 ? 0 : 1;
}
