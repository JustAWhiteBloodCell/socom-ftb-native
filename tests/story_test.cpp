#include <algorithm>
#include <bit>
#include <cstdio>
#include <cmath>
#include <functional>
#include <limits>
#include <string>

#include "formats/names.h"
#include "sim/people.h"
#include "sim/rules.h"
#include "sim/save.h"
#include "sim/story.h"

using namespace socom;
using formats::Block;
using formats::Command;
using formats::Mission;
using formats::Op;
using formats::Script;
using Words = std::vector<std::uint32_t>;
using Code = std::vector<Command>;

namespace {

// Fireteam Bravo 2's, as the stories here are tested with.
const sim::Rules kRules = sim::rules::all();

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

template <typename T>
std::vector<T> operator+(std::vector<T> a, const std::vector<T> &b) {
	a.insert(a.end(), b.begin(), b.end());
	return a;
}

std::uint32_t bits(float value) { return std::bit_cast<std::uint32_t>(value); }
enum : std::uint32_t { kEqual = 2, kSet = 0xB, kNumber = 0x200, kOwn = 0x300 };
Code made(Op op, const Words &operands = {}, const Code &conditions = {}) { return {{static_cast<std::uint16_t>(op), operands, conditions, 0, 0}}; }
Code is(std::uint32_t symbol, std::uint32_t value) { return made(Op::Valve, {symbol, value, kNumber | kEqual}); }
Code set(std::uint32_t symbol, std::uint32_t value) { return made(Op::Valve, {symbol, value, kNumber | kSet}); }
Code until(const Code &conditions) { return made(Op::WaitUntil, {0x300, 0}, conditions); }
// The places an IF leads to are those after it: at the beginning of a block, or after one command.
Code when(const Code &conditions, const Code &then, std::uint32_t before = 0) {
	Code out = made(Op::If, {1}, conditions) + then + made(Op::EndIf, {1});
	out.front().next = before + static_cast<std::uint32_t>(out.size()) - 1;
	return out;
}
Code choose(const Code &conditions, const Code &then, const Code &otherwise, std::uint32_t before) {
	Code out = made(Op::If, {1}, conditions) + then + made(Op::Else, {1}) + otherwise + made(Op::EndIf, {1});
	const auto arm = before + 1 + static_cast<std::uint32_t>(then.size()), end = before + static_cast<std::uint32_t>(out.size()) - 1;
	out.front().next = arm;
	out[arm - before].next = out[arm - before].end = out.front().end = end;
	return out;
}

// A story of one script, which symbols 100 and up.
sim::Story storyOf() {
	sim::Story out;
	Script script{1, true, {}, {}};
	for (std::uint32_t i = 0; i < 20; ++i) {
		script.symbols.push_back(100 + i);
	}
	out.program.scripts.push_back(script);
	return out;
}

// A story with one map of 100 by 100 cells, a region of number 64 in cells 1 to 2 along x and 0 to 4 along z, and a player at 15 0 5.
sim::Story plot() {
	sim::Story out = storyOf();
	out.regions.maps = {{{0, -10, 0}, {1000, 50, 1000}}};
	out.regions.regions = {{"place", 64, 0, {1, 0}, {2, 5}}};
	return out;
}

sim::Person someone(const std::string &name, std::uint32_t group = sim::kNoGroup) {
	sim::Person out;
	out.name = formats::nameHash(name);
	out.group = group;
	return out;
}

void testCharacters() {
	sim::Story story = plot();
	const sim::Ground *ground = nullptr;
	std::function<void(sim::State &)> change = [](sim::State &) {};
	const auto run = [&](const Code &code, const sim::Vector &at = {15, 0, 5}) {
		Script &script = story.program.scripts[0];
		script.blocks = {{10, true, code}};
		script.symbols[8] = formats::nameHash("player");
		script.symbols[9] = formats::nameHash("guard");
		script.symbols[10] = formats::nameHash("nobody");
		sim::State state;
		state.player.position = at;
		state.people = {someone("guard"), someone("other")};
		state.people[0].position = {500, 0, 500};
		change(state);
		sim::begin(story, state);
		sim::Skipped skipped;
		sim::step(story, kRules, state, skipped, ground);
		return state;
	};
	constexpr std::uint32_t kFriendBit = sim::kFriend;
	const auto truth = [&](const Code &conditions, const sim::Vector &at = {15, 0, 5}) { return sim::value(run(when(conditions, set(3, 1)), at), 103) == 1; };
	const Words player{8u << 16 | 1, 0xFFFFFFFF}, guard{9u << 16 | 1, 0xFFFFFFFF}, nobody{10u << 16 | 1, 0xFFFFFFFF};
	const auto region = [](const Words &who, std::uint32_t number = 64) { return made(Op::InRegion, Words{0, 0, 0, number, 0} + who + Words{0x100}); };
	check(truth(region(player)) && !truth(region(guard)) && !truth(region(nobody)) && !truth(region(player, 65)), "in a region, by name");
	check(truth(region({2, 0})) && !truth(region({2, 1})) && !truth(region({2, 9})) && !truth(region({3, 0})), "by index");
	check(!truth(region(player), {9.9f, 0, 5}) && truth(region(player), {29.9f, 0, 49.9f}) && !truth(region(player), {30.1f, 0, 5}) && !truth(region(player), {15, 0, 50.1f}) && !truth(region(player), {15, 0, -1}), "the sides of a region");
	check(truth(region(player), {15, 59, 5}) && !truth(region(player), {15, 61, 5}) && !truth(region(player), {15, -21, 5}), "and how high");
	enum : std::uint32_t { kHealth = 2, kAsleep = 5 };
	const auto parameter = [](std::uint32_t operation, std::uint32_t which, std::uint32_t value, const Words &who) { return made(Op::Parameter, Words{0, operation << 16 | which, value} + who); };
	check(truth(parameter(3, kHealth, bits(0.9f), guard)) && !truth(parameter(2, kHealth, bits(0), guard)) && truth(parameter(2, kHealth, bits(1), player)) && truth(parameter(2, kHealth, bits(0), nobody)) && truth(parameter(2, kHealth, bits(1), nobody)), "health; of who is not there all is true");
	check(truth(parameter(2, kAsleep, 1, guard)) && truth(parameter(3, kHealth, bits(0), {99u << 16 | 1, 0xFFFFFFFF})) && truth(parameter(2, kAsleep, 1, player)) && truth(parameter(2, kAsleep, 0, player)) && truth(parameter(2, kAsleep, 0, nobody)) && !truth(parameter(2, 99, 2, guard)), "asleep");
	enum : std::uint32_t { kAlert = 7 };
	const auto changed = [&](const Code &code, std::function<void(sim::State &)> how) {
		std::swap(change, how);
		const sim::State out = run(code);
		std::swap(change, how);
		return out;
	};
	const auto alert = [&](std::uint32_t operation, std::uint32_t level, const std::function<void(sim::State &)> &how) {
		return sim::value(changed(when(parameter(operation, kAlert, level, guard), set(3, 1)), how), 103) == 1;
	};
	const auto roused = [](sim::State &of) { of.people[0].mind.alarmed = true; };
	const auto forgot = [](sim::State &of) { of.people[0].mind.roused = true; };
	const auto startled = [](sim::State &of) { of.people[0].mind.startled = 0.5f; };
	const auto mate = [](sim::State &of) { of.people[0].side = sim::kMateSide; };
	check(alert(2, 0, change) && !alert(5, 2, change) && alert(2, 4, roused) && alert(2, 4, forgot) && alert(2, 2, startled) && alert(2, 2, mate), "how alert");
	check(changed({}, roused).people[0].mind.roused, "which stays");
	check(changed({}, roused).tally.noticed == 1 && changed({}, forgot).tally.noticed == 0, "an enemy who notices is counted once");
	check(truth(parameter(2, kAlert, 4, player)) && truth(parameter(2, kAlert, 4, nobody)), "of the player and of who is not there all is true");
	const sim::State after = run(parameter(kSet, kHealth, bits(0), guard) + parameter(kSet, kHealth, bits(0.5f), player) + parameter(kSet, kAsleep, 0, {2, 1}) + parameter(kSet, kHealth, bits(-3), {2, 2}));
	check(after.people[0].health == 0 && after.player.health == 0.5f && !after.people[0].asleep && after.people[1].health == 0 && after.people[1].asleep, "set");
	const sim::State odd = run(parameter(kSet, kHealth, bits(std::numeric_limits<float>::infinity()), guard) + parameter(kSet, kAsleep, 1, player) + parameter(kSet, kHealth, 0, nobody));
	check(odd.people[0].health == 0 && sim::load(sim::save(odd, {}), {}).has_value(), "set to what cannot be");
	check(run(parameter(0xC, kHealth, bits(0), guard)).people[0].health == 1, "another change of health is not known");
	// A name in 32 bytes, and on or off.
	const auto mark = [](std::uint32_t on) { return made(Op::Mark, Words{0x4F574F54, 0, 0, 0, 0, 0, 0, 0, on}); };
	check(run(mark(1)).hidden == std::vector<std::uint32_t>{formats::nameHash("TOWO")} && run(mark(1) + mark(1)).hidden.size() == 1, "a mark that is hidden");
	check(run(mark(1) + mark(0)).hidden.empty() && run(mark(0)).hidden.empty(), "and shown again");
	const Code restrained = made(Op::InState, Words{0, 0x16} + guard);
	check(!truth(restrained) && !truth(made(Op::InState, Words{0, 0x16} + player)), "nobody is restrained");
	// What the player sees: a wedge, whose point is 3.99 to the right and 45 behind, and no wall between.
	const auto view = [](const Words &from, const Words &to) { return made(Op::InView, Words{0, 0, 0} + from + to); };
	const std::vector<formats::CollisionPolygon> floor{{{{-900, 0, -900}, {-900, 0, 900}, {900, 0, 900}, {900, 0, -900}}, 12}}, wall{{{{500, 0, 50}, {-500, 0, 50}, {-500, 100, 50}, {500, 100, 50}}, 12}};
	const sim::Ground open(floor), closed([&] { auto both = floor; both.push_back(wall.front()); return both; }());
	const auto seen = [&](float x, float z, float yaw = 0) {
		change = [=](sim::State &state) {
			state.people[0].position = {x, 0, z};
			state.player.yaw = yaw;
		};
		return truth(view(player, guard), {0, 0, 0});
	};
	check(!seen(0, 100), "not known without a ground");
	ground = &open;
	check(seen(0, 100) && seen(0, 387) && !seen(0, -60) && seen(0, -100, 3.14159f), "before the player");
	check(seen(-90, 72) && !seen(-112, 72) && seen(90, 72) && !seen(112, 72), "to the sides of the wedge");
	ground = &closed;
	check(seen(0, 45) && !seen(0, 55), "not through walls");
	change = [](sim::State &state) { state.people[0].mind.alarmed = true; };
	check(truth(view(guard, player)) && !truth(view({10u << 16 | 1, 0xFFFFFFFF}, player)) && !truth(view(player, nobody)), "who has noticed the player");
	change = [](sim::State &) {};
	check(!truth(view(guard, player)), "or not");
	ground = nullptr;
	// Nodes of the level, by the objects that stand for them.
	story.nodes = {{501, {0, true}}, {502, {501, true}}, {503, {502, false}}};
	const auto active = [](std::uint32_t object, std::uint32_t on) { return made(Op::Active, {object << 16 | on}); };
	story.program.scripts[0].objects = {0, 501, 503, 504};
	const auto left = [&](const Code &code) { return sim::unseen(story, run(code)); };
	check(left({}) == std::set<std::uint32_t>{503}, "as it begins");
	check(left(active(1, 0)) == std::set<std::uint32_t>{501, 502, 503}, "hidden, with what is below");
	check(left(active(2, 1)).empty() && left(active(2, 1) + active(1, 0) + active(1, 1)).empty(), "shown");
	const auto switched = run(active(2, 1) + active(1, 0) + active(2, 0)).switched;
	check(switched == std::vector<sim::Switched>{{501, false}, {503, false}}, "kept in order, once each");
	check(run(active(3, 0) + active(0, 0) + active(0xF9, 0) + active(9, 1)).switched.empty(), "no node of the level");
	(void)run(active(1, 0) + active(3, 1) + active(0, 1) + active(0xF9, 1));
	check(sim::switchable(story.mission, story.program) == std::set<std::uint32_t>{501, 504}, "those that can be");
	Mission::Task choice;
	choice.kind = 5;
	choice.node = 503;
	choice.title = 9;
	choice.variable = 777;
	story.mission.tasks = {choice};
	sim::State chosen;
	chosen.scripts.set(777, 0);
	check(sim::unseen(story, chosen).empty() && sim::unseen(story, {}) == std::set<std::uint32_t>{503}, "of a choice the one that is in the run");
	chosen.handled = {0};
	check(sim::unseen(story, chosen) == std::set<std::uint32_t>{503}, "until it is taken");
	story.mission.tasks.clear();
	// What is used turns itself, as a door, from where it is, in a time.
	const auto turn = [](std::uint32_t what, float by, float time) { return made(Op::FromTo, {what, 0, 0, 0, 0, 0, bits(1), 0, bits(std::sin(by / 2)), 0, bits(std::cos(by / 2)), 0, bits(time), 0, 0}); };
	const auto opened = [&](const Code &code, int steps, int times = 1) {
		sim::Story door = story;
		door.nodes.at(501).frame.at = {1, 2, 3};
		door.usables = {{501, 120, 0, 30, -1, 1}};
		door.program.scripts[0].starts = false;
		door.program.scripts[0].blocks = {{10, true, code}};
		sim::State state;
		sim::begin(door, state);
		sim::Skipped skipped;
		for (int k = 0; k < times; ++k) {
			sim::use(door, state, 0);
			for (int i = 0; i < steps; ++i) {
				sim::step(door, kRules, state, skipped);
			}
		}
		return sim::turns(door, state);
	};
	const auto quarter = turn(0xFA0061, 1.5707963f, 0.2f);
	const auto half = opened(quarter, 8), whole = opened(quarter, 30);
	check(whole.size() == 1 && whole[0].node == 501 && whole[0].at == sim::Vector{1, 2, 3} && std::abs(whole[0].angle - 1.5707963f) < 1e-3f, "a quarter");
	check(half.size() == 1 && half[0].angle > 0.6f && half[0].angle < 1.2f, "at a steady rate");
	check(std::abs(std::abs(opened(quarter, 30, 2).at(0).angle) - 3.14159f) < 1e-3f && std::abs(opened(quarter + turn(0xFA0061, -1.5707963f, 0), 30).at(0).angle) < 1.6f, "relative to how it is");
	check(opened(turn(0xFA0060, 1, 1), 5).empty() && opened(turn(0x10061, 1, 1), 5).empty() && opened(turn(0xFA0061, 1, -1), 5).empty() && opened(turn(0xFA0061, 1, std::numeric_limits<float>::infinity()), 5).empty(), "other ways are not known");
	story.usables.clear();
	check(sim::switchable({}, {}, {{501, 120, 0, 30, -1, 1}, {502, 121, 2, 30, -1, 1}, {503, 122, 0, 30, -1, 0}}) == std::set<std::uint32_t>{501}, "doors can be turned");
	story.nodes.clear();
	// Whose side someone is on.
	const auto team = [](std::uint32_t bits, std::uint32_t how, const Words &who) { return made(Op::Team, Words{0, bits, how} + who); };
	check(run(team(kFriendBit, 0, guard)).people[0].side == 0xC0000000 && run(team(0xC0000000, 1, guard)).people[0].side == 0 && run(team(kFriendBit, 1, guard)).people[0].side == 0x40000000, "sides are set and cleared");
	check(run(team(kFriendBit, 2, guard)).people[0].side == 0x40000000 && run(team(kFriendBit, 3, guard)).people == run({}).people && run(team(kFriendBit, 0, player) + team(kFriendBit, 0, nobody)).people == run({}).people, "or not");
	check(truth(team(0xC0000000, 2, guard)) && !truth(team(kFriendBit, 2, guard)) && truth(team(kFriendBit, 2, player)) && !truth(team(0x40000000, 2, player)) && !truth(team(0x40000000, 2, nobody)), "and asked for");
	// To surrender, of who is awake.
	const auto surrender = [](const Words &who) { return made(Op::State, Words{0, 6} + who); };
	const Code wake = parameter(kSet, kAsleep, 0, guard), surrendered = made(Op::InState, Words{0, 6} + guard);
	check(!run(surrender(guard)).people[0].surrendered && run(wake + surrender(guard)).people[0].surrendered, "surrender, awake");
	check(!run(wake + made(Op::State, Words{0, 8} + guard)).people[0].surrendered, "another state");
	check(!run(wake + parameter(kSet, kHealth, bits(0), guard) + surrender(guard)).people[0].surrendered, "the dead do not");
	check(run(surrender(player) + surrender(nobody)) .people == run({}).people, "nor others");
	// SIGNAL: 2 holds someone, 3 lets them go.
	const auto signal = [](std::uint32_t value, const Words &who) { return made(Op::Signal, Words{0, value} + who + Words{0, 0, 0, 0}); };
	check(run(signal(2, guard)).people[0].mind.held && !run(signal(2, guard) + signal(3, guard)).people[0].mind.held, "SIGNAL 2 holds, and 3 lets go");
	check(run(signal(4, guard)).people == run({}).people && run(signal(2, player) + signal(2, nobody)).people == run({}).people, "but no other value, nor the player or nobody");
	check(!truth(surrendered) && sim::value(run(wake + surrender(guard) + when(surrendered, set(3, 1))), 103) == 1 && sim::value(run(surrender(guard) + when(surrendered, set(3, 1))), 103) != 1, "it is asked for");
	check(sim::value(run(wake + surrender(guard) + parameter(kSet, kHealth, bits(0), guard) + when(surrendered, set(3, 1))), 103) != 1, "and not of the dead");
}

// Objectives: kill the groups of an area, be somewhere, restrain two, and a script's; the last is a way out.
sim::Story tasks() {
	sim::Story out = plot();
	Mission &m = out.mission;
	m.groups = {{"foe", {}, {}, 0}, {"friend", {}, {}, 0}, {"other", {}, {}, 0}, {"absent", {}, {}, 0}};
	m.areas = {{{1, 0, 0}, {0}}};
	m.tasks = {{11, 1000, 0, 0, 0, 0, 0, {}, {0}}, {12, 1001, 0, 0, 0, 0, 0, {63, 64}, {}}, {3, 1002, 0, 700, 0, 0, 1, {}, {}}, {3, 1003, 0, 0, 0, 0, 2, {}, {}}, {3, 1004, 0, 0, 0, 0, 3, {}, {}}, {0, 1005, 500, 0, 0, 0, 0xFFFF, {}, {}}, {12, 1006, 0, 0, 0, 0, 0, {64}, {}}, {8, 1007, 0, 0, 0, 0, 0xFFFF, {}, {}}};
	const auto objective = [](std::uint32_t number, bool primary, bool last, bool fromStart, const std::vector<std::size_t> &after, const std::vector<std::vector<std::size_t>> &sets) {
		return Mission::Objective{2000 + number, 3000 + number, number == 0 ? 700u : 0u, 0u, false, primary, last, fromStart, after, sets};
	};
	m.objectives = {objective(0, true, false, true, {}, {{0}}), objective(1, true, false, true, {}, {{1}}), objective(2, true, false, false, {}, {{2, 4}, {3}}),
					objective(3, false, false, true, {}, {{5}}), objective(4, true, true, false, {0, 1, 2}, {{6}}), objective(5, false, false, true, {}, {{4}})};
	out.program.scripts[0].starts = false;
	out.program.scripts[0].blocks.clear();
	// Called when the first is done; counts, and looks at what it is for.
	out.program.scripts.push_back({700, false, {600, 601}, {{0, true, made(Op::Valve, {0, 1, kNumber | 0xC}) + choose(made(Op::Valve, {0, 1, kOwn | kEqual}), set(1, 1), set(1, 2), 1)}}});
	out.program.scripts.push_back({500, false, {600, 602, 603}, {{0, true, until(is(2, 1)) + made(Op::Valve, {0, 1, kOwn | kSet}) + set(1, 1)}}});
	return out;
}

// A text that a script names, as words.
Words keyOf(const std::string &key) {
	Words out(key.size() / 4 + 1);
	for (std::size_t i = 0; i < key.size(); ++i) {
		out[i / 4] |= static_cast<std::uint32_t>(static_cast<unsigned char>(key[i])) << 8 * (i % 4);
	}
	return out;
}

void testTold() {
	sim::Story story = plot();
	const Words plain{1, 0, 0, 0, bits(5), 0, 0, 0, 0, 0};
	// Names come after the key, at bytes from the command's own word.
	const auto numbered = [&](std::uint32_t count, std::uint32_t first, std::uint32_t second) {
		Words out = Words{1, 0, count << 8, 0, bits(5), first, second, 0, 0, 0} + keyOf("_1_One_MSG");
		out.resize(14);
		out = out + keyOf("first_variable");
		out.resize(18);
		return out + keyOf("other");
	};
	const auto told = [&](const Code &code) {
		story.program.scripts[0].blocks = {{10, true, code}};
		sim::State state;
		sim::begin(story, state);
		sim::Skipped skipped;
		sim::step(story, kRules, state, skipped);
		Words texts;
		for (const sim::Told &each : state.told) {
			texts.push_back(each.text);
		}
		return std::pair(texts, skipped.size());
	};
	const std::uint32_t one = formats::nameHash("_1_One_MSG"), two = formats::nameHash("_2_Four");
	check(told(made(Op::Message, plain + keyOf("_1_One_MSG")) + made(Op::Message, plain + keyOf("_2_Four"))) == std::pair(Words{one, two}, std::size_t{0}), "what scripts tell");
	constexpr std::uint32_t kFirst = 0x3C, kOther = 0x4C;
	{
		sim::Story with = plot();
		with.program.scripts[0].blocks = {{10, true, made(Op::Message, numbered(2, kFirst, kOther))}};
		with.variables = {{formats::nameHash("first_variable"), 80}, {formats::nameHash("other"), 180}};
		sim::State state;
		sim::begin(with, state);
		sim::Skipped skipped;
		sim::step(with, kRules, state, skipped);
		check(state.told == std::vector<sim::Told>{{one, {80, 180, 0, 0}, 5, false}}, "with numbers in it");
		check(sim::load(sim::save(state, {}), {}) == state, "which are saved");
	}
	for (const auto &[count, first, second] : {std::array<std::uint32_t, 3>{5, kFirst, kOther}, {2, kFirst, 0x5000}, {2, 3, kOther}, {2, kFirst, 0xFFFFFFFF}}) {
		check(told(made(Op::Message, numbered(count, first, second))) == std::pair(Words{}, std::size_t{1}), "not with numbers of nowhere");
	}
	check(told(made(Op::Message, plain)) == std::pair(Words{}, std::size_t{1}) && told(made(Op::Message, {1})).first.empty(), "nor nothing");
	{
		Words top = plain;
		top[0] = 0;
		top[4] = bits(2.5f);
		sim::Story with = plot();
		with.program.scripts[0].blocks = {{10, true, made(Op::Message, top + keyOf("_1_One_MSG"))}};
		sim::State state;
		sim::begin(with, state);
		sim::Skipped skipped;
		sim::step(with, kRules, state, skipped);
		check(state.told == std::vector<sim::Told>{{one, {}, 2.5f, true}}, "at the top, and how long");
		for (const std::uint32_t seconds : {bits(-1), bits(1000), 0x7FC00000u}) {
			top[4] = seconds;
			check(told(made(Op::Message, top + keyOf("_1_One_MSG"))) == std::pair(Words{}, std::size_t{1}), "not for so long");
		}
		top[4] = bits(1);
		top[0] = 2;
		check(told(made(Op::Message, top + keyOf("_1_One_MSG"))) == std::pair(Words{}, std::size_t{1}), "nor in another place");
	}
	Words endless = plain;
	endless.resize(200, 0x41414141);
	check(told(made(Op::Message, endless)).first.size() == 1, "a text without an end");
	Code many;
	for (int i = 0; i < 40; ++i) {
		many = many + made(Op::Message, plain + keyOf("_2_Four"));
	}
	check(told(many).first.size() == sim::kMostTold, "not more than that");
	// Only for a step.
	story.program.scripts[0].blocks = {{10, true, made(Op::Message, plain + keyOf("_2_Four"))}};
	sim::State state;
	sim::begin(story, state);
	sim::Skipped skipped;
	sim::step(story, kRules, state, skipped);
	check(state.told.size() == 1, "told");
	sim::step(story, kRules, state, skipped);
	check(state.told.empty(), "once");

	// The result that scripts set ends a mission soon, and one that fails by an objective has a script say why.
	constexpr std::uint32_t kResult = 0x9DBE0F56, kTellsWhy = 0x9DDAC750;
	story = plot();
	story.program.scripts[0].symbols[0] = kResult;
	story.program.scripts[0].blocks = {{10, true, set(0, 2)}};
	story.program.scripts.push_back({kTellsWhy, false, {}, {{11, true, made(Op::Message, plain + keyOf("_2_Four"))}}});
	const auto run = [&](int steps) {
		sim::State out;
		sim::begin(story, out);
		Words all;
		for (int i = 0; i < steps; ++i) {
			sim::step(story, kRules, out, skipped);
			for (const sim::Told &each : out.told) {
				all.push_back(each.text);
			}
		}
		return std::pair(out, all);
	};
	check(run(80).first.failure == sim::Failure::Objective && !sim::lost(run(80).first) && sim::lost(run(100).first) && run(100).second.empty(), "a result");
	story.program.scripts[0].blocks = {{10, true, set(1, 1) + set(2, 2)}};
	formats::Mission::Objective objective;
	objective.primary = true;
	objective.active = 101;
	objective.variable = 102;
	story.mission.objectives = {objective};
	check(run(340).second.empty() && run(380).second == Words{two}, "and a reason, when it has failed");
}

// What is done earns once: a task and its objective.
void testEarning() {
	sim::Story story = tasks();
	for (std::size_t i = 0; i < story.mission.tasks.size(); ++i) {
		story.mission.tasks[i].points = 10;
		story.mission.tasks[i].influence = 1;
	}
	for (Mission::Objective &one : story.mission.objectives) {
		one.points = 100;
		one.influence = -20;
	}
	sim::State state;
	state.player.position = {500, 0, 500};
	state.people = {someone("foe_Dyn_0"), someone("foe_Dyn_1"), someone("friend_Dyn_0"), someone("other_Dyn_0"), someone("able2")};
	sim::begin(story, state);
	sim::Skipped skipped;
	const auto earned = [&](int steps = 3) {
		for (int i = 0; i < steps; ++i) {
			sim::step(story, kRules, state, skipped);
		}
		return sim::earned(state).value_or(0);
	};
	check(earned() == 0 && !sim::earned(state), "nothing at first");
	state.people[0].health = 0;
	check(earned() == 0, "nothing for a part");
	check(sim::influenceEarned(state) == 0, "nor of influence");
	state.people[1].health = 0;
	check(earned() == 110 && earned(100) == 110, "a task and its objective, once");
	check(sim::influenceEarned(state) == -19, "influence the same, also less than none");
	state.people[2].restrained = true;
	check(earned() == 120, "who is restrained is worth what their task is");
	const auto copy = sim::load(sim::save(state, {}), {});
	check(copy && sim::earned(*copy) == 120 && sim::influenceEarned(*copy) == sim::influenceEarned(state), "saved");
	sim::State lost = state;
	lost.people[3].health = 0;
	for (int i = 0; i < 5; ++i) {
		sim::step(story, kRules, lost, skipped);
	}
	check(sim::standing(story, lost, 2) == sim::Standing::Failed && sim::earned(lost) == 120 && sim::influenceEarned(lost) == sim::influenceEarned(state), "nothing for one that fails");
}

void testObjectives() {
	const sim::Story story = tasks();
	sim::State state;
	state.player.position = {500, 0, 500};
	state.people = {someone("foe_Dyn_0"), someone("foe_Dyn_1"), someone("friend_Dyn_0"), someone("other_Dyn_0"), someone("able2")};
	sim::begin(story, state);
	sim::Skipped skipped;
	const auto go = [&](int steps = 1) {
		for (int i = 0; i < steps; ++i) {
			sim::step(story, kRules, state, skipped);
		}
	};
	const auto stands = [&](std::size_t objective, sim::Standing wanted, const std::string &what) { check(sim::standing(story, state, objective) == wanted, what); };
	using enum sim::Standing;
	check(state.people[1].group == 0 && state.people[2].group == 1 && state.people[4].group == sim::kNoGroup, "groups by name");
	check(state.scripts.variables.contains(1000) && state.scripts.variables.contains(1003) && !state.scripts.variables.contains(1004), "a task of somebody who is not there has no variable");
	check(state.scripts.threads.size() == 1 && state.scripts.threads[0].script == 2 && state.scripts.threads[0].self == 1005, "a task's script runs");
	go(5);
	stands(0, Active, "active from the start");
	stands(2, Waiting, "waiting");
	stands(4, Waiting, "the way out is closed");
	stands(5, Active, "one whose people are all absent is not done");
	state.people[0].health = 0;
	go();
	stands(0, Active, "one of two");
	state.people[1].health = 0;
	go(3);
	stands(0, Done, "with the last");
	check(sim::value(state, 1000) == 1 && sim::value(state, 600) == 1 && sim::value(state, 601) == 1, "its script is called, once, for what is done");
	state.player.position = {15, 0, 5};
	go();
	stands(1, Done, "there, in one of its regions");
	stands(4, Waiting, "a place counts only when it is asked for");
	go(700);
	check(!sim::over(state), "not over: there is a way out");
	state.people[2].restrained = true;
	go(3);
	stands(2, Active, "with the first, one is to find all");
	check(sim::value(state, 600) == 2, "its script called");
	state.people[3].restrained = true;
	state.player.position = {500, 0, 500};
	go(2);
	stands(2, Done, "all that are in this run, of all sets");
	go();
	stands(4, Active, "the way out, with those done that come first");
	go(700);
	check(!sim::over(state), "nor when it is open");
	state.player.position = {15, 0, 5};
	go(2);
	stands(4, Done, "out");
	check(!sim::over(state), "a while after");
	go(590);
	check(!sim::over(state), "not yet");
	go(15);
	check(sim::over(state), "over");
	stands(3, Active, "what does not count");
	state.scripts.set(603, 1);
	go(2);
	stands(3, Done, "a script's own");
	check(sim::fits(story, state) && sim::load(sim::save(state, {}), {}) == state, "all of it is saved");

	// Places, what is put out of use, and what is done for one that is not asked for. docs/re/gameplay-missions.md
	const auto judged = [&](const std::vector<std::vector<std::size_t>> &sets, const std::function<void(sim::Story &, sim::State &)> &then) {
		sim::Story one = story;
		one.mission.tasks.push_back({7, 1008, 0, 0, 77, 0, 0xFFFF, {}, {}});
		one.usables = {formats::Usable{77, 1009, 2}};
		one.mission.objectives = {one.mission.objectives[0]};
		one.mission.objectives[0].possible = 4000;
		one.mission.objectives[0].possibleFromStart = true;
		one.mission.objectives[0].sets = sets;
		sim::State of;
		of.player.position = {15, 0, 5};
		of.people = {someone("foe_Dyn_0"), someone("friend_Dyn_0"), someone("other_Dyn_0")};
		sim::begin(one, of);
		then(one, of);
		for (int i = 0; i < 3; ++i) {
			sim::step(one, kRules, of, skipped);
		}
		return sim::standing(one, of, 0);
	};
	const auto nothing = [](sim::Story &, sim::State &) {};
	check(judged({{1, 0}}, nothing) == Done, "a place is enough, whoever is there");
	check(judged({{1}, {0}}, nothing) == Active, "but not for another set");
	check(judged({{1}}, [](sim::Story &, sim::State &of) { of.scripts.set(4000, 0); }) == Active, "nor as long as it cannot be done");
	check(judged({{8}}, nothing) == Active && judged({{8}}, [](sim::Story &, sim::State &of) { of.scripts.set(1009, 1); }) == Done, "put out of use");
	const auto asleep = [](sim::State &of) { of.scripts.set(3000, 0); };
	check(judged({{0}}, [&](sim::Story &, sim::State &of) { asleep(of); }) == Waiting, "not asked for");
	check(judged({{0}}, [&](sim::Story &, sim::State &of) { asleep(of); of.people[0].health = 0; }) == Done, "done all the same");
	check(judged({{2}, {3}}, [&](sim::Story &, sim::State &of) { asleep(of); of.people[1].health = 0; }) == Failed, "or failed");
	check(judged({{2}, {3}}, [&](sim::Story &, sim::State &of) { asleep(of); of.people[1].restrained = true; }) == Active, "or begun");
	check(judged({{1}}, [&](sim::Story &, sim::State &of) { asleep(of); }) == Waiting, "but a place is not found");
	{
		sim::Story same = story;
		same.mission.objectives[2].possible = same.mission.objectives[2].active;
		same.mission.objectives[2].possibleFromStart = true;
		sim::State of;
		sim::begin(same, of);
		check(sim::value(of, 3002) == 0, "what can be done but is not asked for, by one variable");
	}

	// Failing.
	sim::State lost;
	lost.player.position = {500, 0, 500};
	lost.people = {someone("friend_Dyn_0"), someone("other_Dyn_0")};
	sim::begin(story, lost);
	check(!lost.scripts.variables.contains(1000), "nobody to kill, no task");
	lost.scripts.set(3002, 1);
	lost.people[0].health = 0;
	for (int i = 0; i < 3; ++i) {
		sim::step(story, kRules, lost, skipped);
	}
	check(sim::standing(story, lost, 2) == Failed && sim::value(lost, 1002) == 2 && sim::value(lost, 601) == 2, "one who is to be found dies, and the script is told");

	// What ends a mission badly, and when.
	const auto begun = [&](sim::Story &of) {
		sim::State made;
		made.player.position = {500, 0, 500};
		made.people = {someone("friend_Dyn_0"), someone("mate")};
		of.teammate = formats::nameHash("mate");
		sim::begin(of, made);
		return made;
	};
	const auto times = [&](const sim::Story &of, sim::State &going, int most, const sim::Rules &rules = kRules) {
		std::pair<int, int> out{-1, -1};  // of being told, and of the end
		for (int i = 1; i <= most; ++i) {
			sim::step(of, rules, going, skipped);
			if (out.first < 0 && sim::failed(going)) {
				out.first = i;
			}
			if (out.second < 0 && sim::lost(going)) {
				out.second = i;
			}
		}
		return out;
	};
	const auto near = [](std::pair<int, int> got, int told, int end) { return std::abs(got.first - told) <= 3 && std::abs(got.second - end) <= 3; };
	sim::Story losing = story;
	sim::State dead = begun(losing);
	check(times(losing, dead, 60) == std::pair(-1, -1), "nothing has failed");
	dead.player.health = 0;
	check(near(times(losing, dead, 600), 1, 457), "the player's death");
	check(dead.failure == sim::Failure::Player && !sim::over(dead), "and why");
	dead = begun(losing);
	dead.people[1].health = 0;
	check(near(times(losing, dead, 1800), 1140, 1596) && dead.failure == sim::Failure::Teammate, "the teammate's, after a while");
	dead = begun(losing);
	dead.people[1].health = 0;
	(void)times(losing, dead, 1000);
	dead.people[1].health = 1;
	check(near(times(losing, dead, 1000), 140, 596), "even with the health back");
	// docs/open-items.md O43: Fireteam Bravo 1 has no helping up, and its teammate at 0 is killed.
	sim::Rules killing = kRules;
	killing.mateWaits = 0;
	dead = begun(losing);
	check(times(losing, dead, 60, killing) == std::pair(-1, -1), "a game that kills its teammate: nothing while they live");
	dead.people[1].health = 0;
	check(near(times(losing, dead, 600, killing), 1, 457) && dead.failure == sim::Failure::Teammate, "and at once when they are at 0");
	dead = begun(losing);
	losing.teammate = 0;
	dead.people[1].health = 0;
	dead.people[1].name = 0;
	check(times(losing, dead, 1800) == std::pair(-1, -1), "nor anyone else's");
	losing.mission.objectives[2].primary = true;
	dead = begun(losing);
	dead.scripts.set(losing.mission.objectives[2].active, 1);
	dead.scripts.set(losing.mission.objectives[2].variable, 2);
	check(near(times(losing, dead, 1000), 361, 817) && dead.failure == sim::Failure::Objective, "an objective's");
	dead = begun(losing);
	dead.scripts.set(losing.mission.objectives[2].active, 1);
	dead.scripts.set(losing.mission.objectives[2].variable, 2);
	(void)times(losing, dead, 60);
	dead.player.health = 0;
	check(near(times(losing, dead, 600), 1, 457) && dead.failure == sim::Failure::Player, "the sooner of two");
	dead = begun(losing);
	dead.scripts.set(losing.mission.objectives[2].variable, 2);
	dead.scripts.set(losing.mission.objectives[2].active, 0);
	check(near(times(losing, dead, 1000), 361, 817), "also of one that is not active yet");
	dead = begun(losing);
	losing.mission.objectives[2].primary = false;
	dead.scripts.set(losing.mission.objectives[2].active, 1);
	dead.scripts.set(losing.mission.objectives[2].variable, 2);
	check(times(losing, dead, 1000) == std::pair(-1, -1), "not of one that does not count");
	losing.mission.objectives[2].primary = true;
	losing.mission.objectives[2].primary = false;
	dead = begun(losing);
	dead.scripts.set(losing.mission.objectives[2].active, 1);
	dead.scripts.set(losing.mission.objectives[2].variable, 2);
	check(times(losing, dead, 1000) == std::pair(-1, -1), "nor of a secondary one");
	dead = begun(losing);
	dead.done = 1;
	dead.player.health = 0;
	sim::step(losing, kRules, dead, skipped);
	check(dead.failure == sim::Failure::None, "nor of a mission that is done");

	// Without a way out it is over with the last that is active.
	sim::Story open = story;
	open.mission.objectives.resize(2);
	sim::State quick;
	quick.player.position = {15, 0, 5};
	quick.people = {someone("foe_Dyn_0")};
	quick.people[0].health = 0;
	sim::begin(open, quick);
	for (int i = 0; i < 620; ++i) {
		sim::step(open, kRules, quick, skipped);
	}
	check(sim::over(quick), "over without a way out");
	open.mission.objectives.clear();
	sim::begin(open, quick);
	for (int i = 0; i < 700; ++i) {
		sim::step(open, kRules, quick, skipped);
	}
	check(!sim::over(quick), "nothing to do is not done");
	// Saved at any time, it goes on the same.
	sim::State once;
	once.people = {someone("foe_Dyn_0")};
	sim::begin(story, once);
	for (int i = 0; i < 200; ++i) {
		const auto copy = sim::load(sim::save(once, {}), {});
		check(copy.has_value(), "saved on the way");
		if (copy) {
			sim::State other = *copy;
			sim::step(story, kRules, other, skipped);
			sim::step(story, kRules, once, skipped);
			check(other == once, "and goes on the same");
		}
	}
}

// What a dynamic mission is made of. docs/re/gameplay-missions.md
void testMakeUp() {
	Mission all;
	const auto add = [&](const std::vector<std::uint32_t> &kinds, std::size_t sets, std::size_t of, bool bonus = false, bool starts = true, bool last = false) {
		Mission::Objective objective;
		const auto number = static_cast<std::uint32_t>(all.objectives.size());
		objective.variable = 2000 + number;
		objective.active = 3000 + number;
		objective.possible = last ? objective.active : 4000 + number;
		objective.possibleFromStart = starts;
		objective.primary = !bonus;
		objective.fromStart = starts && !bonus;
		objective.last = last;
		objective.amount = kinds[0] == 1 || kinds[0] == 2 ? Mission::Amount{1, 0} : sets > 1 ? Mission::Amount{3, 3} : Mission::Amount{};
		for (std::size_t k = 0; k < sets; ++k) {
			std::vector<std::size_t> set;
			for (std::size_t n = 0; n < of; ++n) {
				Mission::Task task;
				task.kind = kinds[k % kinds.size()];
				task.variable = 1000 + static_cast<std::uint32_t>(all.tasks.size());
				task.group = all.tasks.size();
				if (task.kind == 1 || task.kind == 2 || task.kind == 3) {
					if (n == 0) {
						all.singles.emplace_back();
					}
					all.singles.back().push_back({all.tasks.size(), task.group, 0});
				}
				set.push_back(all.tasks.size());
				all.tasks.push_back(task);
			}
			objective.sets.push_back(set);
		}
		all.objectives.push_back(objective);
	};
	for (int half = 0; half < 2; ++half) {
		add({1}, 5, 3);
		add({2}, 5, 3);
		add({3}, 5, 3);
		add({5}, 5, 3);
		add({6}, 4, 3);
		add({7}, 5, 3);
		add({7}, 5, 3);
		add({11}, 1, 3);
		add({8}, 1, 2);
		add({5}, 5, 3, false, false);
		add({8}, 1, 5, true);
		add({12}, 1, 1, false, true, true);
	}
	constexpr std::size_t kWayOut = 11;
	std::set<std::size_t> primaries, secondaries, bonuses;
	std::set<std::size_t> counts;
	for (std::uint64_t seed = 0; seed < 300; ++seed) {
		const Mission made = sim::makeUp(all, seed);
		check(made.objectives.size() == all.objectives.size() && made.tasks.size() == all.tasks.size(), "all keep their places");
		check(made.madeUp && !all.madeUp, "it is known to be made up");
		std::vector<std::size_t> primary;
		std::size_t people = 0;
		for (std::size_t i = 0; i < made.objectives.size(); ++i) {
			const Mission::Objective &one = made.objectives[i];
			if (one.variable == 0) {
				check(one.sets.empty() && !one.primary && !one.fromStart && !one.last && one.active == 0, "what is not of it is nothing");
				continue;
			}
			check(i <= kWayOut && i != 9, "of the first, and without the joke");
			if (i == kWayOut) {
				continue;
			}
			check(one.possibleFromStart, "can be done");
			(one.primary ? primaries : one.fromStart ? secondaries : bonuses).insert(i);
			if (one.primary) {
				primary.push_back(i);
			}
			std::size_t filled = 0;
			for (const auto &set : one.sets) {
				filled += set.empty() ? 0u : 1u;
				check(one.sets.size() == 1 || set.size() <= 2, "one or two of a set");
			}
			people += i < 2 ? filled : 0;
			check(i < 2 ? filled == 1 : one.sets.size() == 1 || filled >= 3, "enough of them");
		}
		check(!primary.empty() && primary.size() <= 2 && people <= 1, "one or two, and one person at most");
		counts.insert(primary.size());
		const Mission::Objective &out = made.objectives[kWayOut];
		check(out.last && out.primary && !out.fromStart && !out.possibleFromStart && out.after == primary, "a way out after them");
		std::size_t there = 0;
		for (const Mission::Task &task : made.tasks) {
			there += task.variable != 0 && task.kind <= 3 ? 1u : 0u;
		}
		check(made.singles.size() == there && std::ranges::all_of(made.singles, [&](const auto &set) { return set.size() == 1 && made.tasks[set[0].task].variable != 0; }), "whom they are about, once");
		const Mission again = sim::makeUp(all, seed);
		check(again.objectives.size() == made.objectives.size() && std::ranges::equal(again.objectives, made.objectives, {}, &Mission::Objective::sets, &Mission::Objective::sets), "the same by the same seed");
	}
	check(primaries == std::set<std::size_t>{0, 1, 2, 5, 6, 8} && secondaries == std::set<std::size_t>{2, 3, 4, 6, 7} && bonuses == std::set<std::size_t>{2, 3, 6, 10} && counts.size() == 2, "what can be what");
	check(sim::makeUp({}, 1).objectives.empty(), "of nothing");
	// One without the rest, and an objective of it that has nothing.
	Mission bare;
	bare.objectives.resize(2);
	check(sim::makeUp(bare, 1).objectives.size() == 2, "of nearly nothing");
}

void testFits() {
	sim::Story story = storyOf();
	story.program.scripts[0].blocks = {{10, true, until(is(1, 1)) + set(0, 1)}};
	sim::State state;
	sim::begin(story, state);
	sim::Skipped skipped;
	sim::step(story, kRules, state, skipped);
	check(sim::fits(story, state) && state.scripts.threads.size() == 1, "it fits");
	const auto refused = [&](std::uint32_t script, std::uint32_t block, std::uint32_t at) {
		sim::State bad = state;
		bad.scripts.threads[0].script = script;
		bad.scripts.threads[0].block = block;
		bad.scripts.threads[0].at = at;
		return !sim::fits(story, bad);
	};
	check(!refused(0, 0, 2) && refused(0, 0, 3) && refused(0, 1, 0) && refused(1, 0, 0), "another script, block or place");
	story.variables = {{5, 6}, {5, 8}, {0x17C97491, 0}};
	state.scripts.random = 99;
	sim::begin(story, state);
	check(sim::value(state, 5) == 8 && sim::value(state, 6) == 0 && sim::value(state, 0x17C97491) == 1 && state.scripts.random == 99, "they start with it, but for what is always so");
	Command told = made(Op::Debug)[0];
	told.operands = {0, 0xFFFFFFFF, 0x41};
	story.program.scripts[0].blocks = {{10, true, Code{told} + made(Op::Region, {1}) + set(0, 1)}};
	sim::begin(story, state);
	sim::step(story, kRules, state, skipped);
	check(sim::value(state, 100) == 1 && skipped == sim::Skipped{{0x5A, 1}}, "what is not known is counted, a text is not");
}

void testEarned() {
	sim::State state;
	check(!sim::earned(state), "nothing is counted");
	state.scripts.set(0xD68ACFE2, 280);
	check(sim::earned(state) == 280, "what is earned");
}

void testSounds() {
	sim::Story story = storyOf();
	Script &script = story.program.scripts[0];
	script.symbols[8] = formats::nameHash("FadeAllSounds");
	script.objects = {900, 901};
	story.places = {{901, {1, 2, 3}}};
	constexpr auto kSound = Op::Sound;
	std::vector<sim::Told> words;
	const auto place = [](float value) { return std::bit_cast<std::uint32_t>(value); };
	const auto run = [&](const Code &code) {
		script.blocks = {{10, true, code}};
		sim::State state, other;
		sim::begin(story, state);
		sim::begin(story, other);
		sim::Skipped skipped;
		std::vector<sim::Sounded> sounded;
		sim::step(story, kRules, state, skipped, nullptr, &sounded);
		sim::step(story, kRules, other, skipped);
		check(state == other, "the same state whether anyone listens or not");
		check(skipped.empty(), "nothing skipped");
		words = state.told;
		return sounded;
	};
	using Heard = std::vector<sim::Sounded>;
	check(run(made(kSound, Words{0x80, 5, 0, 0, 0, 0, 0, 0})) == Heard{{105, false, {}}}, "a sound");
	check(run(made(kSound, Words{0x84, 5, 0, 0, 0, place(4), place(5), place(6)})) == Heard{{105, false, sim::Vector{4, 5, 6}}}, "at a place");
	check(run(made(kSound, Words{0x84, 5, 0, 0, 0, 0x7FC00000, 0, 0})) == Heard{{105, false, {}}}, "at no place");
	check(run(made(kSound, Words{0x82, 5, 0, 0, 1, 0, 0, 0})) == Heard{{105, false, sim::Vector{1, 2, 3}}}, "at an object");
	check(run(made(kSound, Words{0x82, 5, 0, 0, 7, 0, 0, 0}) + made(kSound, Words{0x82, 6, 0, 0, 0xFA, 0, 0, 0})) == Heard{{105, false, {}}, {106, false, {}}}, "at none that is known");
	check(run(made(kSound, Words{0x80200, 5, 0, 0, 0, 0, 0, 0})).empty(), "changes one that plays, which is not known");
	check(run(made(kSound, Words{0x100, 5, 0, 0, 0, 0, 0, 0})) == Heard{{105, true, {}}}, "ends one");
	check(run(made(Op::Program, Words{8, 0, 0, 0})) == Heard{{0, true, {}}}, "ends all");
	check(run(made(kSound, Words{0x80, 99}) + made(kSound, Words{})).size() <= 1, "symbols that are not there");
	Code many;
	for (int i = 0; i < 200; ++i) {
		many = many + made(kSound, Words{0x80, 5});
	}
	check(run(many).size() == sim::kMostSounded, "no more than so many");
	// Those that have words.
	story.program.lines = {{105, {105, 2, 305, 3}}, {106, {106, 2}}};
	(void)run(made(kSound, Words{0x80, 5}) + made(kSound, Words{0x80, 6}));
	check(words == std::vector<sim::Told>{{305, {}, 3, true}}, "its words");
	(void)run(made(kSound, Words{0x100, 5}));
	check(words.empty(), "not as it ends");
	check(run(many) == Heard{{105, false, {}}} && words.size() == 1, "and one at a time");
	story.program.lines = {{105, {105, 0, 305, 3}}};
	(void)run(many);
	check(words.size() == sim::kMostTold, "nor more of those");
}

void testSays() {
	constexpr std::uint32_t kPlaces = 5, kWaits = 1, kRadio = 4;
	const auto say = [](std::uint32_t flags, const Words &lines) {
		const auto twice = static_cast<std::uint32_t>(2 * lines.size());
		Words halves((lines.size() + 1) / 2);
		for (std::size_t i = 0; i < lines.size(); ++i) {
			halves[i / 2] |= lines[i] << 16 * (i % 2);
		}
		return made(Op::Say, Words{0, twice << 16 | twice << 8 | 0x20 | flags, 0, 9u << 16 | 1, 0xFFFFFFFF} + halves);
	};
	struct Run {
		std::vector<sim::Sounded> heard;
		int steps = 0;  // until the script went on
		sim::Skipped skipped;
		std::vector<sim::Told> told;
	};
	const auto run = [&](const Code &code, const std::function<void(sim::State &)> &change = {}, std::uint64_t random = 1) {
		sim::Story story = plot();
		story.program.scripts[0].blocks = {{10, true, code + set(3, 1)}};
		story.program.scripts[0].symbols[9] = formats::nameHash("guard");
		story.program.lines = {{105, {205, 1}}, {106, {206, 2, 306, 4}}, {107, {207, 0}}};
		sim::State state;
		state.random = random;
		state.people = {someone("guard")};
		state.people[0].position = {5, 6, 7};
		state.people[0].asleep = false;
		if (change) {
			change(state);
		}
		sim::begin(story, state);
		Run out;
		for (; out.steps < 300 && sim::value(state, 103) != 1; ++out.steps) {
			sim::step(story, kRules, state, out.skipped, nullptr, &out.heard);
			out.told.insert(out.told.end(), state.told.begin(), state.told.end());
		}
		return out;
	};
	const auto near = [](int steps, int wanted) { return std::abs(steps - wanted) <= 2; };
	const Run radio = run(say(kRadio | kWaits, {kPlaces}));
	check(radio.heard == std::vector<sim::Sounded>{{205, false, {}}} && near(radio.steps, 60), "waits until it is said");
	check(near(run(say(kRadio, {kPlaces})).steps, 1), "or does not");
	check(radio.told.empty() && run(say(kRadio, {kPlaces + 1})).told == std::vector<sim::Told>{{306, {}, 4, true}}, "with its text, where it has one");
	const Run there = run(say(kWaits, {kPlaces}));
	check(there.heard == std::vector<sim::Sounded>{{205, false, sim::Vector{5, 6, 7}}} && near(there.steps, 60), "by someone");
	for (const auto &gone : std::vector<std::function<void(sim::State &)>>{[](sim::State &s) { s.people[0].health = 0; }, [](sim::State &s) { s.people[0].asleep = true; }, [](sim::State &s) { s.people.clear(); }}) {
		const Run quiet = run(say(kWaits, {kPlaces}), gone);
		check(quiet.heard.empty() && near(quiet.steps, 1), "who cannot");
		check(run(say(kRadio | kWaits, {kPlaces}), gone).heard.size() == 1, "unless by radio");
	}
	// One after the other, unless all is to be quiet.
	const Run both = run(say(kRadio, {kPlaces}) + say(kRadio | kWaits, {kPlaces + 1}));
	check(both.heard.size() == 2 && both.told.size() == 1 && near(both.steps, 180), "what is said later waits: " + std::to_string(both.steps));
	const Run others = run(say(kRadio, {kPlaces + 1}) + made(Op::Sound, {0x100, 8, 0, 0, 0, 0, 0, 0}) + say(kRadio | kWaits, {kPlaces}));
	check(others.heard.size() == 3 && others.steps > 100, "another that ends is nothing to it");
	std::set<std::uint32_t> picked;
	for (std::uint64_t random = 1; random < 40; ++random) {
		const Run one = run(say(kRadio | kWaits, {kPlaces, kPlaces + 1, kPlaces + 2}), {}, random * 0x9E3779B97F4A7C15);
		check(one.heard.size() == 1 && near(one.steps, one.heard.empty() || one.heard[0].name == 207 ? 1 : one.heard[0].name == 205 ? 60 : 120), "one of them, for its time");
		picked.insert(one.heard.empty() ? 0 : one.heard[0].name);
	}
	check(picked == std::set<std::uint32_t>{205, 206, 207}, "by chance");
	const Run unknown = run(say(kRadio | kWaits, {1}));
	check(unknown.heard.empty() && unknown.skipped.at(0x98) == 1 && near(unknown.steps, 1), "a line that is not there");
	const Code cut = made(Op::Say, {0, 0xFF0000 | kRadio, 0, 1, 0, 0xFFFFFFFF});
	check(run(cut).heard.empty() && run(made(Op::Say, {0, 0x20220})).heard.empty() && run(made(Op::Say)).heard.empty(), "odd operands");
}

void testParticles() {
	constexpr Op kParticles = static_cast<Op>(0x1E);  // PARTICLE_SOURCE
	// A source at an object of the script, at the place of the last call, or at what the run is for.
	const auto with = [](std::uint32_t where) {
		sim::Story story = storyOf();
		Script &script = story.program.scripts[0];
		script.objects = {0, 900};
		script.blocks = {{10, true, made(kParticles, {0, 0, 0x10000 | where << 8 | 5, 0})}};
		story.places[900] = {1, 2, 3};
		return story;
	};
	const auto lit = [](const sim::Story &story) {
		sim::State state;
		sim::Skipped skipped;
		sim::begin(story, state);
		state.called.place = {7, 8, 9};
		std::vector<sim::Lit> out;
		sim::step(story, kRules, state, skipped, nullptr, nullptr, &out);
		return out;
	};
	check(lit(with(1)) == std::vector<sim::Lit>{{1, 0, 0, {1, 2, 3}}}, "at an object");
	check(lit(with(0xF9)) == std::vector<sim::Lit>{{1, 0, 0, {7, 8, 9}}}, "where the last call was");
	check(lit(with(0xFA)).empty() && lit(with(2)).empty(), "nothing without a place");
	sim::State state;
	sim::Skipped skipped;
	const sim::Story story = with(1);
	sim::begin(story, state);
	sim::step(story, kRules, state, skipped);
	check(state.scripts.threads.empty(), "and the script goes on all the same");
}

void testStrikes() {
	constexpr std::uint32_t kGunship = 0x6DD5113E, kBombs = 0x0332B307;
	const auto fire = [](float x, float z, std::uint32_t symbol = 5) { return made(Op::Fire, {symbol << 16 | 1, 0xF9, 0, 0, bits(x), 0, bits(z), 0x80000000}); };
	const auto storyWith = [&](std::uint32_t name, const Code &code) {
		sim::Story story = storyOf();
		story.program.scripts[0].name = name;
		story.program.scripts[0].starts = false;
		story.program.scripts[0].blocks = {{10, true, code}};
		return story;
	};
	const std::vector<formats::CollisionPolygon> flat{{{{-900, 0, -900}, {-900, 0, 900}, {900, 0, 900}, {900, 0, -900}}, 12}};
	const sim::Ground floor(flat);
	const auto after = [&](const sim::Story &story, sim::Skipped &skipped, std::uint64_t random = 1) {
		sim::State state;
		state.random = random;
		sim::begin(story, state);
		sim::callStrike(story, state, {100, 20, 200});
		sim::step(story, kRules, state, skipped, &floor);
		sim::step(story, kRules, state, skipped, &floor);
		return state;
	};
	sim::Skipped skipped;
	const sim::Story bombs = storyWith(kBombs, fire(0, 0) + fire(80, -150));
	check(sim::strikeOf(bombs) == kBombs && !sim::strikeOf(storyWith(7, {})), "a mission has a script for it, or none");
	check(after(bombs, skipped).fired == std::vector<sim::Fired>{{105, {100, 0, 200}}, {105, {180, 0, 50}}}, "round the place, on the ground");
	check(after(storyWith(7, fire(0, 0)), skipped).fired.empty() && skipped.empty(), "nothing is called without one");
	std::set<std::pair<float, float>> places;
	for (std::uint64_t random = 1; random < 30; ++random) {
		const sim::State state = after(storyWith(kGunship, fire(0, 0)), skipped, random * 0x9E3779B97F4A7C15);
		check(state.fired.size() == 1 && std::hypot(state.fired[0].place[0] - 100, state.fired[0].place[2] - 200) <= sim::rules::kScattered, "near it, as its way is not there");
		places.emplace(state.fired[0].place[0], state.fired[0].place[2]);
	}
	check(places.size() > 20, "at places of their own");
	for (const Code &odd : {fire(5000, 0), fire(std::numeric_limits<float>::quiet_NaN(), 0), fire(0, 0, 99), made(Op::Fire)}) {
		check(after(storyWith(kBombs, odd), skipped).fired.empty(), "odd operands");
	}
	check(skipped[0x40] == 4, "are counted");
	Code many;
	for (std::size_t i = 0; i < sim::kMostFired + 5; ++i) {
		many = many + fire(0, 0);
	}
	check(after(storyWith(kBombs, many), skipped).fired.size() == sim::kMostFired, "no more than so many");
	sim::Story under = storyOf();
	check(!sim::underSky(under, {0, 0, 0}), "no sky is known");
	under.regions.skies = {{{-10, -10}, 2, 2, {true, false, false, true}}};
	check(sim::underSky(under, {-5, 99, -5}) && !sim::underSky(under, {5, 0, -5}) && !sim::underSky(under, {-5, 0, 5}) && sim::underSky(under, {5, 0, 5}), "of its cell");
	check(!sim::underSky(under, {15, 0, 5}) && !sim::underSky(under, {-15, 0, -5}) && !sim::underSky(under, {std::numeric_limits<float>::quiet_NaN(), 0, 0}), "or of none");
	under.regions.skies[0].open = {true};
	check(!sim::underSky(under, {5, 0, 5}), "too few cells");
}

void testScenes() {
	constexpr std::uint32_t kOver = 0xD86F06CD, kOpens = 900, kCinema = 901, kShow = 902;
	const auto call = [](std::uint32_t symbol) { return made(Op::CallAnimation, {symbol << 24 | 0x200, 0, 0, 0}); };
	const auto motion = [](std::uint32_t track, std::uint32_t object) {
		Words words(16);
		words[0] = 1;
		words[1] = 0xF00000;
		words[2] = track << 16 | object << 8;
		return made(Op::Motion, words);
	};
	const auto forever = [] {
		Code out = made(Op::While, {0}, {}) + made(Op::EndWhile, {0});
		out[0].next = out[0].end = 1;
		return out;
	};
	const auto track = [](float seconds) {
		formats::Motion out;
		out.places = {{0, seconds, {}}};
		return out;
	};
	sim::Story story = storyOf();
	Script &opens = story.program.scripts[0];
	opens.name = kOpens;
	opens.starts = true;
	opens.symbols[5] = kCinema;
	opens.blocks = {{10, true, made(Op::Cinema, {5, 1}) + set(3, 1)}};
	Script cinema = opens, show = opens;
	cinema.name = kCinema;
	cinema.starts = show.starts = false;
	cinema.symbols[6] = kShow;
	cinema.symbols[7] = kOver;
	cinema.objects = {0, 0x98197A65, formats::nameHash("able2")};
	// Shows it and is over, or waits; and what comes at its end.
	const auto put = [](Op op, std::uint32_t object, float x, float y, float z) { return made(op, {object << 16 | 1, bits(x), bits(y), bits(z)}); };
	Code loop = forever();
	cinema.blocks = {{10, true, call(6) + set(7, 1)},
					 {12, true, loop},
					 {11, false, put(Op::Place, 1, 5, 6, 7) + put(Op::Rotate, 1, 0, -0.5f, 0) + put(Op::Place, 2, 8, 9, 10) + put(Op::Place, 1, 1e9f, 0, 0)}};
	show.name = kShow;
	show.objects = {0, 77};
	show.blocks = {{10, true, motion(0, 1) + motion(1, 1)}};
	cinema.motions = show.motions = opens.motions = 1;
	cinema.scenes = show.scenes = 2;
	// Another scene has something else of that name.
	Script other = show;
	other.scenes = 1;
	other.motions = 0;
	story.program.scripts.push_back(other);
	story.program.scripts.push_back(cinema);
	story.program.scripts.push_back(show);
	story.program.motions = {track(99), track(1), track(0.5f)};
	const auto begun = [&] {
		sim::State state;
		state.people = {someone("able2")};
		sim::begin(story, state);
		return state;
	};
	sim::Skipped skipped;
	const auto step = [&](sim::State &state, int count = 1) {
		for (int i = 0; i < count; ++i) {
			sim::step(story, kRules, state, skipped);
		}
	};
	sim::State state = begun();
	step(state, 10);
	check(state.scene.script == kCinema && !state.scene.ends && state.moving.size() == 1 && state.moving[0].owner == kShow && state.moving[0].object == 77 && state.moving[0].motion == 1 && state.moving[0].steps > 5, "a scene, and what moves in it");
	check(sim::load(sim::save(state, {}), {}) == state, "can be saved");
	step(state, 60);
	check(state.moving.size() == 1 && state.moving[0].motion == 2 && state.moving[0].steps < 20, "one after the other");
	check(sim::value(state, 103) == 0, "who shows it waits");
	step(state, 40);
	check(state.scene == sim::Scene{} && state.moving.empty() && state.scripts.threads.empty() && sim::value(state, 103) == 1, "over");
	check(state.player.position == sim::Vector{5, 6, 7} && std::abs(state.player.yaw - (sim::rules::kHalfTurn - 0.5f)) < 1e-5f && state.people[0].position == sim::Vector{8, 9, 10}, "and everyone is where they begin");
	{
		// Put 0.7 under the face there, as MOUNTAIN's script puts the teammate (O38): they stand on it.
		const sim::Ground lip(std::vector<formats::CollisionPolygon>{{{{-900, 9.7f, -900}, {-900, 9.7f, 900}, {900, 9.7f, 900}, {900, 9.7f, -900}}, 12}});
		sim::State over = begun();
		for (int i = 0; i < 110; ++i) {
			sim::step(story, kRules, over, skipped, &lip);
		}
		check(over.people[0].position == sim::Vector{8, 9.7f, 10}, "who is put under the face there stands on it: " + std::to_string(over.people[0].position[1]));
	}
	sim::State skips = begun();
	step(skips, 10);
	sim::skipScene(story, skips);
	check(skips.scene.ends, "skipped");
	sim::skipScene(story, skips);
	step(skips, 3);
	check(skips.scene == sim::Scene{} && skips.moving.empty() && sim::value(skips, 103) == 1 && skips.player.position == sim::Vector{5, 6, 7}, "is as at its end");
	sim::skipScene(story, skips);
	check(skips.scene == sim::Scene{}, "nothing to skip");
	// What cannot be shown is passed by.
	story.program.scripts[0].symbols[5] = 12345;
	sim::State none = begun();
	step(none, 3);
	check(none.scene == sim::Scene{} && sim::value(none, 103) == 1, "no such scene");
	for (const Code &odd : {made(Op::Cinema), made(Op::Motion), made(Op::Motion, {0xFFFFFFFF, 0, 0xFFFF0000}), made(Op::Motion, {1, 0, 1u << 16 | 0xFF00}), made(Op::Place, {1})}) {
		story.program.scripts[0].blocks = {{10, true, odd + set(3, 1)}};
		sim::State passed = begun();
		step(passed, 3);
		check(sim::value(passed, 103) == 1 && passed.moving.empty(), "odd operands");
	}
}

void testPlaced() {
	const std::array<float, 3> kAt{10, 20, 30};
	constexpr float kQuarter = 1.5707963f;
	sim::Story story = storyOf();
	formats::Apart node;
	node.frame.at = kAt;
	formats::Apart second = node, inside = node, turned = node;
	second.alone = false;
	inside.above = 500;
	inside.parent.at = kAt;
	inside.frame.at = {12, 20, 30};
	// Turned by a quarter about its y: x to -z, z to x.
	turned.frame.x = {0, 0, -1};
	turned.frame.z = {1, 0, 0};
	story.nodes = {{500, node}, {501, second}, {502, inside}, {503, turned}, {formats::partOf(500, 505), inside}};
	Script &script = story.program.scripts[0];
	script.starts = true;
	script.objects = {0, 500, 501, 503, 504, 505};
	script.motions = 0;
	formats::Motion track;
	track.places = {{0, 1, {{{{1, 60, 0, 0}}, {{2, 0, 0, 0}}, {{3, 0, 0, 0}}}}}};
	story.program.motions = {track};
	const auto run = [&](const Code &code, int steps) {
		script.blocks = {{10, true, code}};
		sim::State state;
		sim::begin(story, state);
		sim::Skipped skipped;
		for (int i = 0; i < steps; ++i) {
			sim::step(story, kRules, state, skipped);
		}
		return state;
	};
	const auto put = [](Op op, std::uint32_t object, float x, float y, float z) { return made(op, {object << 16 | 1, bits(x), bits(y), bits(z)}); };
	const auto seen = [&](const sim::State &state, std::uint32_t which, const sim::Vector &point) {
		for (const auto &turn : sim::turns(story, state)) {
			if (turn.node == which) {
				return sim::Ground::turned(turn, point);
			}
		}
		return point;
	};
	const std::array<float, 4> turnAboutY{0, std::sin(kQuarter / 2), 0, std::cos(kQuarter / 2)};
	const auto near = [](const sim::Vector &a, const sim::Vector &b) { return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]) < 1e-3f; };
	const sim::State placed = run(put(Op::Place, 1, 100, 200, 300), 2);
	check(placed.placed.size() == 1 && near(seen(placed, 500, {11, 20, 30}), {101, 200, 300}) && near(seen(placed, 502, {11, 20, 30}), {101, 200, 300}), "a node is put elsewhere, with what is below it");
	check(seen(placed, 503, {1, 2, 3}) == sim::Vector{1, 2, 3}, "and no other");
	const sim::State about = run(put(Op::Rotate, 1, kQuarter, kQuarter, 0), 2);
	// About x takes y to z, then about y z to x.
	check(near(seen(about, 500, {10, 21, 30}), {11, 20, 30}), "turned about x, and then about y");
	const sim::State back = run(put(Op::Rotate, 3, 0, 0, 0), 2);
	check(near(seen(back, 503, {10, 20, 29}), {11, 20, 30}), "not from how it is in the level");
	check(near(seen(run(put(Op::Rotate, 3, 0, kQuarter, 0), 2), 503, {10, 20, 29}), {10, 20, 29}), "as it is there already");
	Words words(16);
	words[0] = 1;
	words[1] = 0xF00000;
	words[2] = 1u << 8;
	const Code goes = made(Op::Motion, words);
	const sim::State on = run(goes, 31), over = run(goes, 90);
	check(on.placed.size() == 1 && on.placed[0].at[0] > 25 && on.placed[0].at[0] < 32 && on.placed[0].at[1] == 2 && on.placed[0].turn == std::array<float, 4>{0, 0, 0, 1}, "goes along a track");
	check(over.moving.empty() && near(over.placed[0].at, {61, 2, 3}), "and is left at its end");
	// A part turns on what it hangs from, and goes with it.
	Words both(31);
	both[0] = 2;
	both[2] = 1u << 8;
	both[17] = 1u << 16 | 5u << 8;
	formats::Motion spin;
	spin.turns = {{0, 1, turnAboutY, {}}};
	story.program.motions.push_back(spin);
	const sim::State whole = run(made(Op::Motion, both), 90);
	check(whole.placed.size() == 2 && near(seen(whole, formats::partOf(500, 505), {13, 20, 30}), {63, 2, 2}) && near(seen(whole, 500, {13, 20, 30}), {64, 2, 3}), "parts of a thing");
	check(near(seen(whole, 502, {13, 20, 30}), {64, 2, 3}), "and not others of their name");
	for (const std::uint32_t object : {2u, 4u}) {
		check(run(put(Op::Place, object, 1, 2, 3), 2).placed.empty(), "one of several, and one that is not there");
	}
	check(sim::switchable({}, [&] { script.blocks = {{10, true, goes + put(Op::Place, 3, 0, 0, 0)}}; return story.program; }()) == std::set<std::uint32_t>{500, 503}, "they are kept apart");
}

void testFades() {
	sim::Story story = storyOf();
	Script &script = story.program.scripts[0];
	script.starts = true;
	const auto fade = [](float goes, float comes, std::uint32_t flags) { return made(Op::Fade, {0xFF102030, 0, bits(goes), bits(comes), bits(9), flags}); };
	const auto run = [&](const Code &code, int steps) {
		script.blocks = {{10, true, code + set(3, 1)}};
		sim::State state;
		sim::begin(story, state);
		sim::Skipped skipped;
		for (int i = 0; i < steps; ++i) {
			sim::step(story, kRules, state, skipped);
		}
		return state;
	};
	const auto share = [&](const Code &code, int steps) { return sim::shareOf(run(code, steps).fade); };
	const auto near = [](float a, float b) { return std::abs(a - b) < 0.05f; };
	check(near(share(fade(0, 1, 1), 30), 0.5f) && share(fade(0, 1, 1), 70) == 1 && share(fade(0, 1, 1), 700) == 1, "comes, and stays");
	check(near(share(fade(0, 1, 5), 30), 0.5f) && share(fade(0, 1, 5), 70) == 0, "or is gone then");
	check(near(share(fade(1, 0, 2), 15), 0.75f) && share(fade(1, 0, 2), 70) == 0 && near(share(fade(1, 1, 3), 15), 0.25f), "goes");
	check(share(fade(0, 0, 1), 2) == 1 && share(fade(0, 0, 5), 2) == 0, "at once");
	check(sim::value(run(fade(0, 1, 1), 50), 103) == 0 && sim::value(run(fade(0, 1, 1), 70), 103) == 1 && sim::value(run(fade(0, 0, 1), 3), 103) == 1, "the script waits for that");
	for (const Code &odd : {fade(0, 1, 0), fade(0, 1, 4), fade(0, -1, 1), fade(0, std::numeric_limits<float>::quiet_NaN(), 1), fade(0, 1e9f, 1), made(Op::Fade, {1, 2}), made(Op::Fade)}) {
		const sim::State state = run(odd, 3);
		check(state.fade == sim::Fade{} && sim::value(state, 103) == 1, "odd operands of a fade");
	}
}

void testMacros() {
	sim::Story story = storyOf();
	Script macro = story.program.scripts[0];
	macro.name = formats::nameHash("RAIDMACRO");
	macro.starts = false;
	macro.symbols[6] = 0xFEEE8227;  // itself, by the name "this"
	const Words who{0xFFFF0000, 0xFFFFFFFF};
	// Kills whom it runs for, unless that is the second; then waits for ever.
	macro.blocks = {{10, true, made(Op::Parameter, Words{0, kSet << 16 | 2, 0} + who) + made(Op::StopAnimation, {6})}, {11, true, made(Op::While, {0}, {}) + made(Op::EndWhile, {0})}};
	macro.blocks[1].commands[0].next = 1;
	macro.blocks[1].commands[0].end = 1;
	story.program.scripts.push_back(macro);
	const auto call = [](const std::string &name, const Words &whom) {
		Words text(4);
		for (std::size_t i = 0; i < name.size(); ++i) {
			text[i / 4] |= static_cast<std::uint32_t>(static_cast<unsigned char>(name[i])) << 8 * (i % 4);
		}
		return made(Op::Macro, Words{0} + whom + Words{0, 0} + text);
	};
	const auto after = [&](const Code &code, int steps = 3) {
		story.program.scripts[0].symbols[9] = formats::nameHash("guard");
		story.program.scripts[0].blocks = {{10, true, code + set(3, 1)}};
		sim::State state;
		state.people = {someone("guard"), someone("other"), someone("third")};
		sim::begin(story, state);
		sim::Skipped skipped;
		for (int i = 0; i < steps; ++i) {
			sim::step(story, kRules, state, skipped);
		}
		return state;
	};
	const sim::State two = after(call("RAIDMACRO", {9u << 16 | 1, 0xFFFFFFFF}) + call("RAIDMACRO", {2, 3}));
	check(two.people[0].health == 0 && two.people[1].health == 1 && two.people[2].health == 0, "for two at once");
	check(sim::value(two, 103) == 1 && two.scripts.threads.empty(), "the caller goes on, and each run stops itself");
	check(after(call("RAIDMACRO", {2, 0})).player.health == 0, "or the player");
	check(after(call("NOMACRO", {2, 1})).people[0].health == 1 && after(call("", {2, 1})).people[0].health == 1 && after(call("RAIDMACRO", {2, 9})).people[0].health == 1, "what is not there");
	check(after(made(Op::Macro)).people[0].health == 1 && after(made(Op::Parameter, Words{0, kSet << 16 | 2, 0} + who)).people[0].health == 1, "for nobody");
	// The state between.
	sim::State between = after(call("RAIDMACRO", {2, 2}), 1);
	check(sim::load(sim::save(between, {}), {}) == between, "can be saved");
	const auto timer = [&](std::uint32_t sort, float left, float whole) { return after(made(Op::Timer, {0, sort, bits(left), bits(whole)}), 1).timer; };
	check(timer(2, 60, 90) == sim::Timer{60, 90, 2} && timer(9, 1, 1).sort == 2, "a timer");
	check(after(made(Op::Timer, {0, 1, bits(10), bits(10)}), 61).timer.left < 9.01f, "goes down");
	check(timer(1, -1, 5) == sim::Timer{} && timer(1, 6, 5) == sim::Timer{} && timer(1, std::numeric_limits<float>::quiet_NaN(), 5) == sim::Timer{} && timer(1, 5, 1e9f) == sim::Timer{}, "odd ones");
}

void testCounts() {
	constexpr std::uint32_t kCounts = 0x766D9AA6, kShares = 8;
	sim::Story story = storyOf();
	Script &script = story.program.scripts[0];
	script.name = kCounts;
	script.starts = false;
	// Of each kind of thing that happens, how often: a variable of the bit's number.
	script.blocks = {{10, true, {}}};
	for (std::uint32_t i = 0; i < 12; ++i) {
		script.symbols.push_back(500 + i);
		Code &code = script.blocks[0].commands;
		const Code one = when(made(Op::Valve, {0, 1u << (12 + i), kOwn | kShares}), made(Op::Valve, {20 + i, 1, kNumber | 0xC}), static_cast<std::uint32_t>(code.size()));
		code.insert(code.end(), one.begin(), one.end());
	}
	sim::State state;
	state.people = {someone("enemy"), someone("second"), someone("friend"), someone("neither")};
	state.people[2].side = sim::kFriend;
	state.people[3].side = sim::kFriend | sim::kEnemy;
	sim::begin(story, state);
	sim::Skipped skipped;
	const auto counts = [&] {
		sim::step(story, kRules, state, skipped);
		sim::step(story, kRules, state, skipped);
		Words out;
		for (std::uint32_t i = 0; i < 12; ++i) {
			out.push_back(sim::value(state, 500 + i));
		}
		return out;
	};
	check(counts() == Words(12), "nothing");
	for (sim::Person &person : state.people) {
		person.mind.alarmed = true;
	}
	check(counts() == Words{1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0}, "noticed the player, all in one step");
	for (std::size_t i = 0; i < 4; ++i) {
		state.people[i].restrained = true;
		(void)counts();
	}
	check(counts() == Words{1, 1, 1, 0, 0, 0, 2, 1, 1, 0, 0, 0}, "restrained, one after the other");
	for (std::size_t i = 0; i < 4; ++i) {
		state.people[i].health = 0;
		(void)counts();
	}
	check(counts() == Words{1, 1, 1, 2, 1, 1, 2, 1, 1, 0, 0, 0}, "killed");
	state.people[2].health = 1;
	(void)counts();
	check(counts() == Words{1, 1, 1, 2, 1, 1, 2, 1, 1, 0, 1, 0}, "and helped up");
	state.people[2].health = 0;
	check(counts() == Words{1, 1, 1, 2, 2, 1, 2, 1, 1, 0, 1, 0} && sim::load(sim::save(state, {}), {}) == state, "and killed again");
}

// Fireteam Bravo 1's: each named one's own script begins with the mission, for them (missions-ftb1.md, "Routes").
void testOwnScripts() {
	constexpr std::uint32_t kAlong = 0x20000;
	sim::Story story = plot();
	story.regions.routes = {{1, 0, {{0, 0}, {50, 0}}}, {2, 0, {{0, 0}, {0, 50}}}};
	Script own = story.program.scripts[0];
	own.name = formats::nameHash("guard_start");
	own.starts = false;
	// GOTO for whom it runs for, along the second route of map 0.
	own.blocks = {{10, true, made(Op::GoTo, Words{0, 0xFFFF0000, 0xFFFFFFFF, bits(0.3f), kAlong | 1u << 24})}};
	story.program.scripts = {own};
	const auto begun = [&](std::uint32_t script) {
		story.mission.named = {{formats::nameHash("other"), 0, {}, {}, 0, 0, 0}, {formats::nameHash("guard"), 0, {}, {}, 0, 0, script}};
		sim::State state;
		state.people = {someone("other"), someone("guard")};
		sim::begin(story, state);
		sim::Skipped skipped;
		sim::step(story, kRules, state, skipped);
		return state;
	};
	const sim::State state = begun(formats::nameHash("guard_start"));
	check(state.people[1].mind.route == 1 && std::abs(state.people[1].mind.bidSpeed - 0.3f * 65) < 1e-3f && state.people[0].mind.route != 1, "it runs, for them: they take the route");
	check(begun(0).people[1].mind.route != 1, "who has none does nothing");
}

// The game's team counts, aiteam_00 to aiteam_31 (missions-ftb1.md, Team counts): how many of each bit of a side there are, the
// player and the teammate by their records, and counted again from the living at each death, the player's too.
void testTeams() {
	sim::Story story = plot();
	const auto team = [](int n) { return formats::nameHash((n < 10 ? "aiteam_0" : "aiteam_") + std::to_string(n)); };
	const auto named = [](const std::string &name, std::uint32_t side) { return formats::Mission::Named{formats::nameHash(name), 0, {}, {}, 0, side, 0, formats::nameHash(name + "_valve_alive")}; };
	const auto lives = [](const sim::State &of, const std::string &name) { return of.scripts.variable(formats::nameHash(name + "_valve_alive")); };
	story.mission.named = {named("player", 0x80000006), named("other", 0), named("mate", 0x80000006), named("other2", 0), named("a", 0x40000020),
						   named("b", 0x40000020), named("civilian", 0xD0001000)};
	story.teammate = formats::nameHash("mate");
	sim::State state;
	state.people = {someone("mate"), someone("a"), someone("b"), someone("civilian")};
	state.people[0].side = sim::kMateSide;
	state.people[1].side = state.people[2].side = 0x40000020;
	state.people[3].side = 0xD0001000 | sim::kWithFriends;
	sim::begin(story, state);
	const auto left = [&](int n) { return state.scripts.variable(team(n)); };
	check(left(5) == 2 && left(30) == 3 && left(12) == 1 && left(1) == 2 && left(31) == 3, "each is how many have its bit");
	check(left(26) == 3, "friends, the player too, are in team 26");
	check(left(21) == 0 && left(20) == 0, "the player and the teammate by their records, not the engine's sides");
	check(left(0) == 0 && state.scripts.variables.contains(team(0)), "and every team has one, also of none");
	check(lives(state, "player") == 1 && lives(state, "mate") == 1 && lives(state, "a") == 1 && lives(state, "civilian") == 1, "each who is there lives");
	check(!state.scripts.variables.contains(formats::nameHash("other_valve_alive")), "not those of the team who are not");
	sim::Skipped skipped;
	state.people[1].health = 0;
	sim::step(story, kRules, state, skipped);
	check(left(5) == 1 && left(30) == 2 && left(12) == 1 && left(31) == 3, "a death takes one off each team of the dead");
	check(lives(state, "a") == 0 && lives(state, "b") == 1, "and they no longer live");
	sim::step(story, kRules, state, skipped);
	check(left(5) == 1, "and once");
	state.people[0].health = 0;
	sim::step(story, kRules, state, skipped);
	check(left(1) == 1 && left(26) == 2 && left(21) == 0 && lives(state, "mate") == 0, "the teammate's, by their record");
	state.people[3].side &= ~0x40000000u;  // as restraining a villager does
	sim::step(story, kRules, state, skipped);
	check(left(30) == 2, "a side that changes changes no count by itself");
	state.player.health = 0;
	sim::step(story, kRules, state, skipped);
	check(left(30) == 1, "a death counts the teams again, from the sides as they now are");
	check(left(1) == 0 && left(26) == 1 && lives(state, "player") == 0, "the player's death takes them off their teams, and they no longer live");
	state.scripts.set(team(26), 7);
	sim::step(story, kRules, state, skipped);
	check(left(26) == 7 && state.player.notedDead, "and once");
}

// PAINT sets the kind of a region's cells, both ends of its rectangle included. docs/re/gameplay-ai.md
void testPaint() {
	sim::Story story = plot();
	formats::AiGrid::Map map;
	for (std::uint32_t z = 0; z < 5; ++z) {
		const std::uint32_t first = z == 3 ? 2 : 0, last = z == 3 ? 6 : 10;
		map.rows.push_back({first, last, map.kinds.size()});
		map.kinds.resize(map.kinds.size() + last - first, 1);
	}
	map.cells.assign(map.kinds.size(), 5);
	map.kinds[map.rows[1].index + 2] = 3;
	map.kinds[map.rows[2].index + 3] = 11;
	story.ways.maps = {map};
	const auto painted = [&](std::uint32_t flags, std::uint32_t last, std::uint32_t region = 64) {
		story.program.scripts[0].blocks = {{10, true, made(Op::Paint, {0, region, flags, last})}};
		sim::State state;
		sim::begin(story, state);
		sim::Skipped skipped;
		sim::step(story, kRules, state, skipped);
		return std::pair(state, skipped[static_cast<std::uint16_t>(Op::Paint)]);
	};
	const auto [plain, none] = painted(4, 1u << 16 | 9);
	const formats::AiGrid now = sim::painted(story.ways, plain);
	const auto kind = [&](std::int64_t x, std::int64_t z) { return now.maps[0].kindAt(x, z); };
	check(none == 0 && plain.painted.size() == 12, "x 1 to 3 and z 0 to 4, but for the cell row 3 lacks and those of other kinds");
	check(kind(1, 0) == 9 && kind(3, 4) == 9 && kind(0, 0) == 1 && kind(4, 2) == 1 && kind(2, 1) == 3 && kind(3, 2) == 11, "only open cells, both ends in");
	check(painted(6, 1u << 16 | 9).first.painted.size() == 13, "with bit 1, kind 11 too");
	const auto forced = painted(5, 1u << 16 | 9).first;
	check(forced.painted.size() == 14 && sim::painted(story.ways, forced).maps[0].kindAt(2, 1) == 9, "forced, any kind");
	check(painted(5, 1u << 16 | 1).first.painted.size() == 2, "a cell that has the kind is left");
	check(painted(5, 1u << 24 | 1u << 16 | 9).second == 1 && painted(5, 3u << 16 | 9).second == 1 && painted(0x15, 1u << 16 | 9).second == 1, "the node form, mode 3 and the other cell routines are not run");
	check(painted(5, 1u << 16 | 9, 65).first.painted.empty(), "no region, nothing");
	sim::State again;
	story.program.scripts[0].blocks = {{10, true, made(Op::Paint, {0, 64, 5, 1u << 16 | 1})}};
	sim::begin(story, again);
	again.painted = plain.painted;
	sim::Skipped skipped;
	sim::step(story, kRules, again, skipped);
	check(sim::painted(story.ways, again).maps[0].kindAt(1, 0) == 1 && again.painted.size() == 14, "painted back, the list keeps the cell");
	check(sim::load(sim::save(plain, {}), {}) == plain, "saved");
}

// FALSE is never true, and is not a command the engine does not know.
void testFalse() {
	sim::Story story = storyOf();
	story.program.scripts[0].blocks = {{10, true, when(made(Op::False), set(3, 1))}};
	sim::State state;
	sim::begin(story, state);
	sim::Skipped skipped;
	sim::step(story, kRules, state, skipped);
	check(state.scripts.variable(103) == 0 && skipped.empty(), "FALSE: not true, and not skipped");
}

// Which state INSTATE asks of one who is restrained is the game's: 16 in the second, 17 in the first (missions-ftb1.md, Scripts).
void testRestrainedState() {
	const auto asks = [](std::uint32_t asked, std::uint32_t restrained) {
		sim::Story story = storyOf();
		story.program.scripts[0].symbols[9] = formats::nameHash("guard");
		story.program.scripts[0].blocks = {{10, true, when(made(Op::InState, Words{0, asked, 9u << 16 | 1, 0xFFFFFFFF}), set(3, 1))}};
		sim::State state;
		state.people = {someone("guard")};
		state.people[0].restrained = true;
		sim::begin(story, state);
		sim::Rules rules = kRules;
		rules.restrainedState = restrained;
		sim::Skipped skipped;
		sim::step(story, rules, state, skipped);
		return state.scripts.variable(103) == 1;
	};
	check(asks(0x16, 0x16) && !asks(0x17, 0x16), "the second game's number");
	check(asks(0x17, 0x17) && !asks(0x16, 0x17), "and the first's, by its rules");
}

// INSTATE of the task the teammate does on an order to use something: true from the order until that use's script ends (missions-ftb1.md, Scripts).
void testUsing() {
	sim::Story story = storyOf();
	story.teammate = formats::nameHash("mate");
	story.program.scripts[0].symbols[9] = story.teammate;
	story.program.scripts[0].blocks = {{10, true, when(made(Op::InState, Words{0, 11, 9u << 16 | 1, 0xFFFFFFFF}), set(3, 1))}};
	story.program.scripts.push_back({50, false, {300}, {{0, true, made(Op::Wait, {0, bits(1)})}}});
	story.usables = {{7, 300, 2, 20, -1, 50, false, 0, 0, 0x200000}};
	sim::Rules rules = kRules;
	rules.usingState = 11;
	const auto asks = [&](const std::function<void(sim::State &)> &how, std::size_t steps = 1) {
		sim::State state;
		state.people = {someone("guard"), someone("mate")};
		sim::begin(story, state);
		how(state);
		sim::Skipped skipped;
		for (std::size_t i = 0; i < steps; ++i) {
			state.scripts.set(103, 0);
			sim::step(story, rules, state, skipped);
		}
		return state.scripts.variable(103) == 1;
	};
	check(!asks([](sim::State &) {}), "not while it follows");
	check(asks([](sim::State &s) { s.people[1].mind.plants = 7; }), "sent to it");
	check(asks([&](sim::State &s) { sim::use(story, s, 0, 3); }), "while the use's script runs for it");
	check(!asks([&](sim::State &s) { sim::use(story, s, 0, 3); }, 90), "not once that has ended");
	check(!asks([&](sim::State &s) { sim::use(story, s, 0, 1); }), "nor for the player's use");
	story.program.scripts[0].symbols[9] = formats::nameHash("guard");
	check(!asks([](sim::State &s) { s.people[0].mind.plants = 7; }), "only of the teammate");
	story.program.scripts[0].symbols[9] = story.teammate;
	rules.usingState.reset();
	check(!asks([](sim::State &s) { s.people[1].mind.plants = 7; }), "nor where the game's number is not known");
}

// COMM makes a team dormant (24) or active (23), one a frame; where the game's sleep is that alone, it is who sleeps (animsets.md,
// Kinds of character).
void testComm() {
	const auto run = [](bool teams, const Code &code) {
		sim::Story story = storyOf();
		story.program.scripts[0].blocks = {{10, true, code + set(3, 1)}};
		sim::State state;
		state.people = {someone("a"), someone("b")};
		state.people[0].side = 1u << 6;
		state.people[1].side = 1u << 7;
		for (sim::Person &one : state.people) {
			one.asleep = false;
		}
		sim::begin(story, state);
		sim::Rules rules = kRules;
		rules.waking.teams = teams;
		sim::Skipped skipped;
		std::vector<std::pair<bool, bool>> asleep;
		for (int i = 0; i < 3; ++i) {
			sim::step(story, rules, state, skipped);
			asleep.emplace_back(state.people[0].asleep, state.people[1].asleep);
		}
		return std::pair{asleep, skipped.empty() && state.scripts.variable(103) == 1};
	};
	const Code both = made(Op::Comm, {0, 6, 0x24}) + made(Op::Comm, {0, 7, 0x24});
	const auto [slept, done] = run(true, both);
	check(done && slept[0] == std::pair{true, false} && slept[1] == std::pair{true, true}, "each team dormant, one command a frame");
	check(run(true, both + made(Op::Comm, {0, 6, 0x23})).first[2] == std::pair{false, true}, "and active again");
	check(run(false, both).first[1] == std::pair{false, false}, "where the game wakes by other rules, it does not put anyone to sleep");
	check(!run(true, made(Op::Comm, {0, 6, 0x25})).second, "the second word's operations are skipped");
}

void testGoTo() {
	const auto go = [](std::uint32_t flags, const Words &cells, float speed = 0.5f, const Words &who = {9u << 16 | 1, 0xFFFFFFFF}) { return made(Op::GoTo, Words{0} + who + Words{bits(speed), flags} + cells); };
	constexpr std::uint32_t kGo = 1, kPut = 0x10000, kAlong = 0x20000;
	constexpr auto cell = [](std::uint32_t x, std::uint32_t z) { return x << 13 | z; };
	const auto points = [](std::uint32_t count) { return count << 2; };
	const std::vector<formats::CollisionPolygon> flat{{{{-900, 0, -900}, {-900, 0, 900}, {900, 0, 900}, {900, 0, -900}}, 12}};
	const sim::Ground floor(flat);
	sim::Story story = plot();
	story.regions.routes = {{1, 0, {{0, 0}}}, {2, 1, {{0, 0}}}, {3, 1, {{5, 5}, {6, 6}}}};
	const auto begun = [&](const Code &code, const Code &other = {}) {
		story.program.scripts[0].symbols[9] = formats::nameHash("guard");
		story.program.scripts[0].blocks = {{10, true, code + set(3, 1)}};
		story.program.scripts.resize(1);
		if (!other.empty()) {
			Script second = story.program.scripts[0];
			second.name = 2;
			second.blocks = {{11, true, other + set(4, 1)}};
			story.program.scripts.push_back(second);
		}
		sim::State state;
		state.people = {someone("guard")};
		state.people[0].position = {500, 0, 500};
		sim::begin(story, state);
		return state;
	};
	sim::Skipped skipped;
	const auto step = [&](sim::State &state, int count = 1) {
		for (int i = 0; i < count; ++i) {
			sim::step(story, kRules, state, skipped, &floor);
		}
	};
	const auto done = [](const sim::State &state, std::uint32_t variable = 103) { return sim::value(state, variable) == 1; };
	const Code sent = go(kGo | points(1), {cell(3, 7)});
	for (const sim::Bid end : {sim::Bid::Arrived, sim::Bid::NoWay}) {
		sim::State state = begun(sent);
		step(state, 100);
		const sim::Mind &mind = state.people[0].mind;
		check(!done(state) && mind.bid == sim::Bid::Going && mind.bidTo == std::array<float, 2>{35, 75} && mind.bidSpeed == 32.5f, "goes, and is waited for");
		check(sim::load(sim::save(state, {}), {}) == state, "and can be saved");
		state.people[0].mind.bid = end;
		step(state);
		check(done(state) && mind.bid == sim::Bid::None, "until it is over");
	}
	for (const auto &stop : std::vector<std::function<void(sim::Person &)>>{[](sim::Person &p) { p.health = 0; }, [](sim::Person &p) { p.restrained = true; }, [](sim::Person &p) { p.surrendered = true; }}) {
		sim::State state = begun(sent);
		step(state, 3);
		stop(state.people[0]);
		step(state);
		check(done(state) && state.people[0].mind.bid == sim::Bid::None, "or it cannot be");
	}
	// The later one counts, and who was waiting for the other goes on.
	sim::State both = begun(sent, made(Op::Wait, {9, bits(1)}) + go(kGo | points(1), {cell(1, 1)}));
	step(both, 30);
	check(both.people[0].mind.bidTo == std::array<float, 2>{35, 75}, "the first");
	step(both, 60);
	check(both.people[0].mind.bidTo == std::array<float, 2>{15, 15} && both.people[0].mind.bid == sim::Bid::Going && done(both) && !done(both, 104), "the second");
	both.people[0].mind.bid = sim::Bid::Arrived;
	step(both);
	check(done(both, 104), "is there");
	// What is left of one that was stopped does not count for the next.
	sim::State left = begun(sent);
	left.people[0].mind.bid = sim::Bid::Arrived;
	step(left, 5);
	check(!done(left) && left.people[0].mind.bid == sim::Bid::Going, "nor does what was before");
	std::set<float> picked;
	for (std::uint64_t random = 1; random < 40; ++random) {
		sim::State state = begun(go(kGo | points(3), {cell(1, 1), cell(2, 1), cell(3, 1)}));
		state.random = random * 0x9E3779B97F4A7C15;
		step(state);
		picked.insert(state.people[0].mind.bidTo[0]);
	}
	check(picked == std::set<float>{15, 25, 35}, "one of several");
	sim::State put = begun(go(kPut | kGo | points(1), {cell(3, 7)}));
	step(put);
	check(done(put) && put.people[0].position == sim::Vector{35, 0, 75}, "put there at once");
	// Beside a desk 5 high whose edge the sphere of a body there would rest on, on the floor right under the cell, as everyone stands
	// (Ground::stand), not 0.7 under it as MOUNTAIN's teammate was put by the fuzz (seeds 5 and 6, O38).
	{
		std::vector<formats::CollisionPolygon> desk = flat;
		desk.push_back({{{-900, 5, -900}, {-900, 5, 900}, {32, 5, 900}, {32, 5, -900}}, 12});
		desk.push_back({{{32, 5, -900}, {32, 5, 900}, {32, 0, 900}, {32, 0, -900}}, 12});
		desk.push_back({{{32, 0, -900}, {32, 0, 900}, {32, 5, 900}, {32, 5, -900}}, 12});
		const sim::Ground beside(desk);
		sim::State there = begun(go(kPut | kGo | points(1), {cell(3, 7)}));
		sim::step(story, kRules, there, skipped, &beside);
		check(beside.support(35, 75, 6.5f)->feet > 0.5f && there.people[0].position == sim::Vector{35, 0, 75},
			  "put beside a desk on the floor, not on its edge: " + std::to_string(there.people[0].position[1]));
	}
	sim::State along = begun(go(1u << 24 | 1u << 18 | kAlong | kGo, {0}, 1));
	step(along);
	check(done(along) && along.people[0].mind.route == 2 && along.people[0].mind.bidSpeed == 65, "along a route of a map");
	// The next order waits until they are at its end.
	sim::State chain = begun(go(1u << 18 | kAlong | kGo, {0}) + sent);
	step(chain, 50);
	check(!done(chain) && chain.people[0].mind.bid == sim::Bid::None && chain.people[0].mind.route == 1, "one after the other");
	chain.people[0].mind.stop = 2;
	step(chain);
	check(chain.people[0].mind.stop == 0, "without a stop");
	chain.people[0].mind.back = true;  // at the last point
	step(chain, 2);
	check(chain.people[0].mind.bid == sim::Bid::Going, "and then goes");
	sim::State fights = begun(go(1u << 18 | kAlong | kGo, {0}) + sent);
	step(fights, 5);
	fights.people[0].mind.alarmed = true;
	step(fights, 2);
	check(fights.people[0].mind.bid == sim::Bid::Going, "or fights on it");
	sim::State dies = begun(go(1u << 18 | kAlong | kGo, {0}) + sent);
	step(dies, 5);
	dies.people[0].health = 0;
	step(dies, 2);
	check(done(dies), "or dies on it");
	sim::State nowhere = begun(go(9u << 24 | kAlong | kGo, {0}));
	step(nowhere);
	check(done(nowhere) && nowhere.people[0].mind.route == sim::kNobody, "there is no such route");
	sim::State many = begun(go(kPut | 0x8000 | kGo | points(1), {cell(3, 7)}));
	many.people.push_back(someone("other"));
	many.people[1].position = {35, 0, 75};
	step(many);
	check(done(many) && std::hypot(many.people[0].position[0] - 35, many.people[0].position[2] - 75) < 15 && many.people[0].position != many.people[1].position, "put near, where nobody is");
	for (const auto &[seconds, steps] : {std::pair{0.5f, 30}, {0.0f, 0}, {-1.0f, 0}, {1e9f, 0}, {std::numeric_limits<float>::quiet_NaN(), 0}}) {
		sim::State state = begun(made(Op::Play, {0, 0, 0, bits(seconds), 0, 0, 0, 0x4040401, 9u << 16 | 1, 0xFFFFFFFF, 0, 1}));
		int count = 0;
		for (; count < 100 && !done(state); ++count) {
			step(state);
		}
		check(std::abs(count - steps) <= 2, "a clip takes its time");
	}
	// What it is, of one or of several, and when it is over.
	story.acts = {{1, {77, 0.5f}}, {2, {78, sim::kOnAndOn}}};
	const auto plays = [&](std::uint32_t count, const Words &actions) {
		Words words{0, 0, 0, 0, 0, 0, 0, 0x4040400 | count, 9u << 16 | 1, 0xFFFFFFFF, 0};
		words.insert(words.end(), actions.begin(), actions.end());
		return made(Op::Play, words);
	};
	sim::State once = begun(plays(1, {1}));
	step(once);
	check(once.people[0].act == 77 && done(once), "an action is begun, and nobody waits for it");
	for (int i = 0; i < 40; ++i) {
		step(once);
	}
	check(once.people[0].act == 0 && once.people[0].acts == 0, "and is over");
	sim::State on = begun(plays(1, {2}));
	for (int i = 0; i < 400; ++i) {
		step(on);
	}
	check(on.people[0].act == 78 && on.people[0].acted > 6, "one that repeats goes on");
	for (const auto &change : std::initializer_list<void (*)(sim::Person &)>{[](sim::Person &p) { p.health = 0; }, [](sim::Person &p) { p.reels = 1; }, [](sim::Person &p) { p.mind.alarmed = true; }, [](sim::Person &p) { p.mind.going = true; }, [](sim::Person &p) { p.surrendered = true; }, [](sim::Person &p) { p.restrained = true; }}) {
		sim::State ends = on;
		change(ends.people[0]);
		step(ends);
		check(ends.people[0].act == 0, "until something else");
	}
	std::set<std::uint16_t> chosen;
	for (std::uint32_t seed = 0; seed < 40; ++seed) {
		sim::State state = begun(plays(2, {1, 2}));
		state.random = seed;
		step(state);
		chosen.insert(state.people[0].act);
	}
	check(chosen == std::set<std::uint16_t>{77, 78}, "one of several, by chance");
	for (const Code &odd : {plays(1, {}), plays(0, {1}), plays(1, {3}), plays(200, {3, 3}), made(Op::Play)}) {
		sim::State state = begun(odd);
		step(state);
		check(state.people[0].act == 0 && done(state), "nothing to do");
	}
	story.program.scripts[0].blocks = {{10, true, plays(9, {1, 2})}};
	check(sim::actions(story.program) == std::set<std::uint32_t>{1, 2}, "which they are");
	// Where they look: a place, somebody, one of eight ways.
	const auto looks = [&](std::uint32_t flags, float x = 0, float z = 0, std::uint32_t whom = 0xFFFF0000) {
		return made(Op::LookAt, {0, bits(1), 0, bits(-1), bits(0.85f), flags, bits(x), 0, bits(z), 9u << 16 | 1, 0xFFFFFFFF, whom, 0});
	};
	const auto heading = [&](const Code &code) {
		sim::State state = begun(code);
		step(state);
		return done(state) && state.people[0].mind.turning ? state.people[0].mind.heading : 99;
	};
	constexpr float kQuarterTurn = sim::rules::kHalfTurn / 2;
	check(std::abs(heading(looks(0x4000103))) < 1e-4f && std::abs(heading(looks(0x2000103)) - kQuarterTurn) < 1e-4f && std::abs(heading(looks(0x6000103)) + kQuarterTurn) < 1e-4f, "one of eight ways");
	check(std::abs(heading(looks(0x101, 600, 500)) - kQuarterTurn) < 1e-4f && std::abs(heading(looks(0x102, 0, 0, 2)) - std::atan2(-500.0f, -500.0f)) < 1e-4f, "a place, and the player");
	sim::State waits = begun(looks(0x4000133));
	step(waits);
	check(!done(waits) && waits.people[0].mind.turning, "the script waits for it");
	waits.people[0].mind.turning = false;
	step(waits);
	check(done(waits), "until they do");
	for (const Code &odd : {looks(0x8000103), looks(0x104), looks(0x102), looks(0x101, 1e9f), looks(0x101, 500, 500), looks(0x101, std::numeric_limits<float>::quiet_NaN()), made(Op::LookAt)}) {
		sim::State state = begun(odd);
		step(state);
		check(done(state) && !state.people[0].mind.turning, "nowhere to look");
	}
	for (const Code &odd : {go(kGo | points(1), {}), go(kGo, {cell(1, 1)}), go(kGo | points(60), {}), go(kGo | points(1), {1}, -1), go(kGo | points(1), {1}, std::numeric_limits<float>::quiet_NaN()), go(0x4000 | kGo | points(1), {1}), made(Op::GoTo),
							go(kGo | points(1), {1}, 1, {10u << 16 | 1, 0xFFFFFFFF}), go(kGo | points(1), {1}, 1, {2, 0}), go(kGo | points(1), {1}, 1, {2, 77})}) {
		sim::State state = begun(odd);
		step(state);
		check(done(state) && state.people[0].mind.bid == sim::Bid::None && state.people[0].position == sim::Vector{500, 0, 500}, "odd operands");
	}
}

}  // namespace

int main() {
	testSounds();
	testEarning();
	testCharacters();
	testSays();
	testParticles();
	testStrikes();
	testScenes();
	testPlaced();
	testFades();
	testMacros();
	testCounts();
	testGoTo();
	testOwnScripts();
	testTeams();
	testPaint();
	testFalse();
	testRestrainedState();
	testUsing();
	testComm();
	testTold();
	testObjectives();
	testEarned();
	testMakeUp();
	testFits();
	return failures == 0 ? 0 : 1;
}
