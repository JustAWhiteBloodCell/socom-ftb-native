#include <algorithm>
#include <bit>
#include <cstdio>
#include <limits>
#include <random>
#include <string>

#include "formats/names.h"
#include "sim/rules.h"
#include "sim/save.h"
#include "sim/story.h"

using namespace socom;
using formats::Mission;
using formats::Script;
using sim::ScriptState;
using Bytes = std::vector<std::byte>;
using Words = std::vector<std::uint32_t>;
namespace command = formats::command;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

Words operator+(Words a, const Words &b) {
	a.insert(a.end(), b.begin(), b.end());
	return a;
}

// Commands.
Words made(std::uint32_t number, const Words &operands = {}, const Words &inside = {}) {
	return Words{static_cast<std::uint32_t>(1 + operands.size() + inside.size()) << 20 | number} + operands + inside;
}
std::uint32_t bits(float value) { return std::bit_cast<std::uint32_t>(value); }
enum : std::uint32_t { kEqual = 2, kSet = 0xB, kNumber = 0x200, kOther = 0x1A00, kOwn = 0x300 };
Words is(std::uint32_t symbol, std::uint32_t value) { return made(command::kVariable, {symbol, value, kNumber | kEqual}); }
Words set(std::uint32_t symbol, std::uint32_t value) { return made(command::kVariable, {symbol, value, kNumber | kSet}); }
Words join(std::uint32_t kind) { return made(command::kExpression, {kind}); }
Words when(const Words &conditions, const Words &then, const Words &otherwise = {}) {
	return made(command::kIf, {1}, conditions) + then + (otherwise.empty() ? Words{} : made(command::kElse, {1}) + otherwise) + made(command::kEndIf, {1});
}
Words loop(const Words &conditions, const Words &body) { return made(command::kWhile, {0}, conditions) + body + made(command::kEndWhile, {0}); }
Words seconds(float time) { return made(command::kWait, {9, bits(time)}); }
Words until(const Words &conditions) { return made(command::kWaitUntil, {0x300, 0}, conditions); }

// A story of one script, whose symbols are 100 and up, and whose blocks all start with it. Symbol i is variable 100 + i.
sim::Story storyOf(const std::vector<Words> &blocks) {
	sim::Story out;
	Script script{1, true, {}, {}};
	for (std::uint32_t i = 0; i < 20; ++i) {
		script.symbols.push_back(100 + i);
	}
	for (std::size_t i = 0; i < blocks.size(); ++i) {
		script.blocks.push_back({static_cast<std::uint32_t>(10 + i), false, blocks[i]});
	}
	out.scripts.push_back(script);
	return out;
}

struct Run {
	sim::Story story;
	sim::State state;
	sim::Skipped skipped;

	explicit Run(sim::Story of) : story(std::move(of)) { sim::begin(story, state); }
	explicit Run(const Words &block) : Run(storyOf({block})) {}
	Run &steps(int count) {
		for (int i = 0; i < count; ++i) {
			sim::step(story, state, skipped);
		}
		return *this;
	}
	std::uint32_t operator[](std::uint32_t symbol) const { return sim::value(state, 100 + symbol); }
};

void testControl() {
	const auto arm = [](std::uint32_t value) {
		const Words code = made(command::kIf, {1}, is(0, 1)) + set(1, 11) + made(command::kElseIf, {1}, is(0, 2)) + set(1, 12) + made(command::kElse, {1}) + when(is(0, 3), set(1, 13), set(1, 14)) +
						   made(command::kEndIf, {1}) + set(2, 1);
		Run run(set(0, value) + code);
		run.steps(1);
		return run[2] == 1 ? run[1] : 0;
	};
	check(arm(1) == 11 && arm(2) == 12 && arm(3) == 13 && arm(4) == 14, "arms of an IF");
	Run none(when(is(0, 1), set(1, 1)) + set(2, 1));
	none.steps(1);
	check(none[1] == 0 && none[2] == 1, "no arm holds");
	Run nested(when(is(0, 1), when(is(0, 2), set(1, 1), set(1, 2)), set(1, 3)));
	check(nested.steps(1)[1] == 3, "the ELSE of an IF inside is not its own");

	// Counts to three, and leaves from within an IF and another loop's end.
	const Words add = made(command::kVariable, {0, 1, kNumber | 0xC});
	Run counted(loop(made(command::kVariable, {0, 3, kNumber | 4}), add) + set(1, 1));
	check(counted.steps(1)[0] == 1 && counted.state.scripts[0].blocks[0].position == 0, "once around in a step, and back at the WHILE");
	counted.steps(3);
	check(counted[0] == 3 && counted[1] == 1, "a loop with a condition");
	Run broken(loop({}, add + loop(is(5, 1), add) + when(is(0, 4), made(command::kBreak) + set(2, 9))) + set(1, 1));
	broken.steps(4);
	check(broken[0] == 4 && broken[1] == 1 && broken[2] == 0, "BREAK leaves the loop it is in");
	Run never(loop({}, add));
	check(never.steps(10)[0] == 10, "a loop without end or wait");
	Run again(add + seconds(0.5f) + made(command::kLoop, {1, 0xFFFFFFFF}));
	check(again.steps(1)[0] == 1 && again.steps(60)[0] == 2 && again.state.scripts[0].running, "LOOP, for ever");
	Run thrice(made(command::kLoop, {1, 3}) + set(1, 1));
	check(thrice.steps(1)[1] == 1 && thrice.skipped[command::kLoop] == 1, "LOOP, another way: not known");

	// Blocks run side by side, and a script ends with the last.
	Run both(storyOf({set(0, 1) + seconds(1), seconds(2) + set(1, 1)}));
	both.steps(90);
	check(both[0] == 1 && both[1] == 0 && both.state.scripts[0].running, "blocks side by side");
	both.steps(40);
	check(both[1] == 1 && !both.state.scripts[0].running, "and the end of a script");
}

void testConditions() {
	// Symbols 0 to 2 are x, y and z.
	const auto truth = [](std::uint32_t x, std::uint32_t y, std::uint32_t z, const Words &conditions) {
		Run run(set(0, x) + set(1, y) + set(2, z) + when(conditions, set(3, 1)));
		return run.steps(1)[3] == 1;
	};
	enum : std::uint32_t { kNot = 1, kAnd, kOr, kOpen, kClose };
	const Words x = is(0, 1), y = is(1, 1), z = is(2, 1);
	for (std::uint32_t i = 0; i < 8; ++i) {
		const bool a = (i & 1) != 0, b = (i & 2) != 0, c = (i & 4) != 0;
		const auto same = [&](const Words &conditions, bool wanted, const std::string &what) { check(truth(i & 1, i >> 1 & 1, i >> 2 & 1, conditions) == wanted, what + " " + std::to_string(i)); };
		same(x + join(kOr) + y + join(kAnd) + z, (a || b) && c, "left to right");
		same(x + join(kAnd) + y + join(kOr) + z, (a && b) || c, "left to right, the other way");
		same(x + y, a && b, "no join is AND");
		same(join(kNot) + x + join(kOr) + y, !a || b, "NOT of what follows");
		same(x + join(kOr) + join(kOpen) + y + join(kAnd) + z + join(kClose), a || (b && c), "parentheses");
		same(join(kNot) + join(kOpen) + x + join(kOr) + y + join(kClose) + join(kAnd) + z, !(a || b) && c, "NOT of parentheses");
	}
	// Very deep.
	Words deep;
	for (int i = 0; i < 2000; ++i) {
		deep = deep + join(kOpen);
	}
	(void)truth(1, 1, 1, deep + x);
	const auto compare = [](std::uint32_t operation, std::uint32_t with) {
		Run run(set(0, 5) + when(made(command::kVariable, {0, with, kNumber | operation}), set(3, 1)));
		return run.steps(1)[3] == 1;
	};
	const std::array<std::array<bool, 3>, 7> wanted{{{true, false, true}, {false, true, false}, {true, false, false}, {false, false, true}, {true, true, false}, {false, true, true}, {}}};
	for (std::uint32_t operation = 1; operation <= 6; ++operation) {
		check(compare(operation, 4) == wanted[operation - 1][0] && compare(operation, 5) == wanted[operation - 1][1] && compare(operation, 6) == wanted[operation - 1][2], "comparing " + std::to_string(operation));
	}
	check(compare(8, 4) && !compare(8, 2) && !compare(9, 5), "a shared bit, and one that is not known");
	Run other(set(0, 5) + set(1, 5) + when(made(command::kVariable, {0, 1, kOther | kEqual}), set(3, 1)));
	check(other.steps(1)[3] == 1, "with another variable");
	Run none(when(made(command::kVariable, {0, 0, kOwn | kEqual}), set(3, 1)) + made(command::kVariable, {0, 1, kOwn | kSet}));
	check(none.steps(1)[3] == 0 && none.skipped[command::kVariable] == 2, "the variable of a script that is for nothing");
	Run odd(when(made(command::kVariable, {0, 0, 0x700 | kEqual}), set(3, 1)) + when(made(0xA9), set(4, 1)));
	odd.steps(1);
	check(odd[3] == 0 && odd[4] == 0 && odd.skipped[command::kVariable] == 1 && odd.skipped[0xA9] == 1, "what is not known is not true, and is counted");

	const auto changed = [](std::uint32_t operation, std::uint32_t with) {
		Run run(set(0, 5) + made(command::kVariable, {0, with, kNumber | operation}));
		return run.steps(1)[0];
	};
	check(changed(0xB, 0x1000007) == 7 && changed(0xC, 3) == 8 && changed(0xC, 0xFFFFFF) == 4 && changed(0xD, 3) == 2 && changed(0xD, 9) == 0 && changed(0xE, 4) == 20 && changed(0xF, 10) == 15, "changes, of 24 bits");
	check(changed(0xE, 0x800000) == ((5ull * 0x800000) & 0xFFFFFF), "a product of 24 bits");
	Run strange(made(command::kVariable, {99, 1, kNumber | kSet}) + made(command::kVariable) + made(command::kParameter) + made(command::kCallScript) + set(1, 1));
	check(strange.steps(1)[1] == 1 && strange.state.variables.size() < 10, "symbols and operands that are not there");

	int hits = 0;
	for (std::uint64_t i = 0; i < 400; ++i) {
		Run run(when(made(command::kRandom, {bits(0.25f)}), set(3, 1)));
		run.state.random = i * 7919;
		hits += run.steps(1)[3] == 1 ? 1 : 0;
	}
	check(hits > 60 && hits < 140, "chance " + std::to_string(hits));
}

void testWaits() {
	const auto after = [](const Words &wait, int least, int most, const std::string &what) {
		Run run(wait + set(0, 1));
		int steps = 0;
		while (run[0] == 0 && steps < 1000) {
			run.steps(1);
			++steps;
		}
		check(steps >= least && steps <= most, what + " took " + std::to_string(steps));
	};
	after(seconds(1), 60, 62, "a second");
	after(made(command::kWait, {0xA, bits(0.5f)}), 30, 32, "half a second");
	after(made(command::kWait, {0x10, 20}), 20, 22, "twenty frames");
	after(made(command::kWait, {0x29, bits(9), bits(1), bits(0)}), 60, 62, "a second and a share of none");
	after(made(command::kWait, {0x29, bits(9), bits(1), bits(2)}), 60, 182, "a second and a share of two");
	after(seconds(0), 1, 1, "none");
	std::vector<float> lengths;
	for (std::uint64_t i = 0; i < 20; ++i) {
		Run run(made(command::kWait, {0x29, bits(9), bits(1), bits(2)}));
		run.state.random = i;
		lengths.push_back(run.steps(1).state.scripts[0].blocks[0].length);
	}
	check(std::ranges::min(lengths) >= 1 && std::ranges::max(lengths) <= 3 && std::ranges::max(lengths) - std::ranges::min(lengths) > 1, "a share that differs");
	after(made(command::kWait, {77, 0}), 1, 1, "an unknown one");
	Run forever(seconds(std::numeric_limits<float>::quiet_NaN()) + set(0, 1));
	forever.steps(100);
	check(forever[0] == 0 && sim::load(sim::save(forever.state, {}), {}).has_value(), "a wait that is no number");
	Run until_(until(is(1, 1)) + set(0, 1));
	check(until_.steps(50)[0] == 0, "until something is so");
	until_.state.variables[101] = 1;
	check(until_.steps(1)[0] == 1, "then it goes on");
	// Two waits in a row are both waited for.
	after(seconds(0.5f) + seconds(0.5f), 60, 64, "two waits");
}

void testCalls() {
	sim::Story story = storyOf({made(command::kCallScript, {5u << 24}) + set(0, 1) + made(command::kCallBlock, {20}) + made(command::kCallBlock, {55}) + made(command::kCallScript, {250u << 24})});
	story.scripts[0].blocks.push_back({20, true, set(1, 1) + seconds(1)});
	story.scripts.push_back({105, false, {100, 101, 102, 103}, {{0, false, set(2, 1) + seconds(1)}}});
	story.scripts.push_back({105, false, {100, 101, 102, 103}, {{0, false, set(3, 1)}}});
	Run run(story);
	check(!run.state.scripts[1].running && run.state.scripts[0].blocks[1].status == ScriptState::Status::Waiting, "what is called waits");
	check(run.steps(1)[0] == 1 && run[2] == 0, "what is called starts in the next step");
	run.steps(1);
	check(run[0] == 1 && run[1] == 1 && run[2] == 1 && run[3] == 0, "a called block, and the first script of the name");
	check(run.skipped[command::kCallBlock] == 1 && run.skipped[command::kCallScript] == 1, "calls of what is not there");
	run.steps(70);
	check(!run.state.scripts[1].running, "a called script ends");
	sim::Story block = storyOf({made(command::kCallBlock, {20}) + seconds(0.5f) + made(command::kCallBlock, {20})});
	block.scripts[0].blocks.push_back({20, true, made(command::kVariable, {0, 1, kNumber | 0xC}) + seconds(1)});
	check(Run(block).steps(50)[0] == 1 && Run(block).steps(200)[0] == 1, "nor is a block that runs");
	// A call that waits, and what else scripts do to each other. The other one counts in 0 and takes a second.
	const auto with = [](const Words &code) {
		sim::Story of = storyOf({code});
		of.scripts[0].symbols[6] = 1;
		of.scripts.push_back({105, false, {100, 106}, {{0, false, made(command::kVariable, {0, 1, kNumber | 0xC}) + seconds(1) + set(1, 1)}}});
		return Run(of);
	};
	const Words call = made(command::kCallScript, {5u << 24});
	Run patient = with(made(command::kCallScript, {5u << 24 | 0x200}) + set(1, 1));
	check(patient.steps(50)[0] == 1 && patient[1] == 0 && patient.steps(20)[1] == 1, "a caller that waits");
	Run lone = with(made(command::kCallScript, {6u << 24 | 0x200}) + set(1, 1));
	check(lone.steps(3)[1] == 1, "one does not wait for oneself");
	Run stopped = with(call + seconds(0.5f) + made(command::kStopScript, {5}) + seconds(1) + call + seconds(2) + set(1, 1));
	check(stopped.steps(80)[0] == 1 && stopped[6] == 0 && !stopped.state.scripts[1].running, "a script that is stopped");
	check(stopped.steps(60)[0] == 2 && stopped.steps(60)[6] == 1, "and called again");
	Run invalid = with(call + seconds(0.5f) + made(command::kInvalidate, {5}) + seconds(1) + made(command::kCallScript, {5u << 24 | 0x200}) + set(1, 1));
	check(invalid.steps(80)[6] == 1 && invalid.steps(60)[0] == 1 && invalid[1] == 1, "one that is invalid goes on, but does not start, and nobody waits for it");
	Run itself = with(made(command::kStopScript, {6}) + set(1, 1));
	check(itself.steps(5)[1] == 0 && !itself.state.scripts[0].running, "a script that stops itself");
	Run nobody = with(made(command::kStopScript, {7}) + made(command::kInvalidate, {7}) + made(command::kStopScript, {99}) + set(1, 1));
	check(nobody.steps(1)[1] == 1 && nobody.skipped[command::kStopScript] == 2 && nobody.skipped[command::kInvalidate] == 1, "and of those that are not there");
	// One that runs is not started anew.
	Run twice([] {
		sim::Story of = storyOf({made(command::kCallScript, {5u << 24}) + seconds(0.5f) + made(command::kCallScript, {5u << 24}) + seconds(1) + made(command::kCallScript, {5u << 24})});
		of.scripts.push_back({105, false, {100}, {{0, false, made(command::kVariable, {0, 1, kNumber | 0xC}) + seconds(1)}}});
		return of;
	}());
	check(twice.steps(80)[0] == 1 && twice.steps(60)[0] == 2, "a script that runs is not started again, one that has ended is");
}

// A story with one map of 100 by 100 cells, a region of number 64 in cells 1 to 2 along x and 0 to 4 along z, and a player at 15 0 5.
sim::Story plot() {
	sim::Story out = storyOf({});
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
	const auto run = [&](const Words &code, const sim::Vector &at = {15, 0, 5}) {
		Script &script = story.scripts[0];
		script.blocks = {{10, false, code}};
		script.symbols[8] = formats::nameHash("player");
		script.symbols[9] = formats::nameHash("guard");
		script.symbols[10] = formats::nameHash("nobody");
		sim::State state;
		state.player.position = at;
		state.people = {someone("guard"), someone("other")};
		state.people[0].position = {500, 0, 500};
		sim::begin(story, state);
		sim::Skipped skipped;
		sim::step(story, state, skipped);
		return state;
	};
	const auto truth = [&](const Words &conditions, const sim::Vector &at = {15, 0, 5}) { return sim::value(run(when(conditions, set(3, 1)), at), 103) == 1; };
	const Words player{8u << 16 | 1, 0xFFFFFFFF}, guard{9u << 16 | 1, 0xFFFFFFFF}, nobody{10u << 16 | 1, 0xFFFFFFFF};
	const auto region = [](const Words &who, std::uint32_t number = 64) { return made(command::kInRegion, Words{0, 0, 0, number, 0} + who + Words{0x100}); };
	check(truth(region(player)) && !truth(region(guard)) && !truth(region(nobody)) && !truth(region(player, 65)), "in a region, by name");
	check(truth(region({2, 0})) && !truth(region({2, 1})) && !truth(region({2, 9})) && !truth(region({3, 0})), "by index");
	check(!truth(region(player), {9.9f, 0, 5}) && truth(region(player), {29.9f, 0, 49.9f}) && !truth(region(player), {30.1f, 0, 5}) && !truth(region(player), {15, 0, 50.1f}) && !truth(region(player), {15, 0, -1}), "the sides of a region");
	check(truth(region(player), {15, 59, 5}) && !truth(region(player), {15, 61, 5}) && !truth(region(player), {15, -21, 5}), "and how high");
	enum : std::uint32_t { kHealth = 2, kAsleep = 5 };
	const auto parameter = [](std::uint32_t operation, std::uint32_t which, std::uint32_t value, const Words &who) { return made(command::kParameter, Words{0, operation << 16 | which, value} + who); };
	check(truth(parameter(3, kHealth, bits(0.9f), guard)) && !truth(parameter(2, kHealth, bits(0), guard)) && truth(parameter(2, kHealth, bits(1), player)) && !truth(parameter(2, kHealth, bits(0), nobody)), "health");
	check(truth(parameter(2, kAsleep, 1, guard)) && !truth(parameter(3, kHealth, bits(0), {99u << 16 | 1, 0xFFFFFFFF})) && !truth(parameter(2, kAsleep, 1, player)) && !truth(parameter(2, 7, 2, guard)), "asleep");
	const sim::State after = run(parameter(kSet, kHealth, bits(0), guard) + parameter(kSet, kHealth, bits(0.5f), player) + parameter(kSet, kAsleep, 0, {2, 1}) + parameter(kSet, kHealth, bits(-3), {2, 2}));
	check(after.people[0].health == 0 && after.player.health == 0.5f && !after.people[0].asleep && after.people[1].health == 0 && after.people[1].asleep, "set");
	const sim::State odd = run(parameter(kSet, kHealth, bits(std::numeric_limits<float>::infinity()), guard) + parameter(kSet, kAsleep, 1, player) + parameter(kSet, kHealth, 0, nobody));
	check(odd.people[0].health == 0 && sim::load(sim::save(odd, {}), {}).has_value(), "set to what cannot be");
	check(run(parameter(0xC, kHealth, bits(0), guard)).people[0].health == 1, "another change of health is not known");
	const Words restrained = made(command::kInState, Words{0, 0x16} + guard);
	check(!truth(restrained) && !truth(made(command::kInState, Words{0, 0x16} + player)), "nobody is restrained");
}

// Objectives: kill the groups of an area, be somewhere, restrain two, and a script's; the last is a way out.
sim::Story tasks() {
	sim::Story out = plot();
	Mission &m = out.mission;
	m.groups = {{"foe", {}, {}, 0}, {"friend", {}, {}, 0}, {"other", {}, {}, 0}, {"absent", {}, {}, 0}};
	m.areas = {{{1, 0, 0}, {0}}};
	m.tasks = {{11, 1000, 0, 0, 0, {}, {0}}, {12, 1001, 0, 0, 0, {63, 64}, {}}, {3, 1002, 0, 700, 1, {}, {}}, {3, 1003, 0, 0, 2, {}, {}}, {3, 1004, 0, 0, 3, {}, {}}, {0, 1005, 500, 0, 0xFFFF, {}, {}}, {12, 1006, 0, 0, 0, {64}, {}}, {8, 1007, 0, 0, 0xFFFF, {}, {}}};
	const auto objective = [](std::uint32_t number, bool primary, bool last, bool fromStart, bool atEnd, const std::vector<std::vector<std::size_t>> &sets) {
		return Mission::Objective{2000 + number, 3000 + number, number == 0 ? 700u : 0u, primary, last, fromStart, atEnd, sets};
	};
	m.objectives = {objective(0, true, false, true, false, {{0}}), objective(1, true, false, true, false, {{1}}), objective(2, true, false, false, false, {{2, 4}, {3}}),
					objective(3, false, false, true, false, {{5}}), objective(4, true, true, false, true, {{6}}), objective(5, false, false, true, false, {{4}})};
	out.scripts[0].automatic = false;
	out.scripts[0].blocks.clear();
	// Called when the first is done; counts, and looks at what it is for.
	out.scripts.push_back({700, false, {600, 601}, {{0, false, made(command::kVariable, {0, 1, kNumber | 0xC}) + when(made(command::kVariable, {0, 1, kOwn | kEqual}), set(1, 1), set(1, 2))}}});
	out.scripts.push_back({500, false, {600, 602, 603}, {{0, false, until(is(2, 1)) + made(command::kVariable, {0, 1, kOwn | kSet}) + set(1, 1)}}});
	return out;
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
			sim::step(story, state, skipped);
		}
	};
	const auto stands = [&](std::size_t objective, sim::Standing wanted, const std::string &what) { check(sim::standing(story, state, objective) == wanted, what); };
	using enum sim::Standing;
	check(state.people[1].group == 0 && state.people[2].group == 1 && state.people[4].group == sim::kNoGroup, "groups by name");
	check(state.variables.contains(1000) && state.variables.contains(1003) && !state.variables.contains(1004), "a task of somebody who is not there has no variable");
	check(state.scripts[2].running && !state.scripts[1].running && state.scripts[2].self == 1005, "a task's script runs");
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
	check(sim::value(state, 0xFFAF352A) == 1 && sim::value(state, 600) == 2, "counted, and its script called");
	state.people[3].restrained = true;
	state.player.position = {500, 0, 500};
	go(2);
	stands(2, Done, "all that are in this run, of all sets");
	go();
	stands(4, Active, "the way out, with nothing else left");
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
	state.variables[603] = 1;
	go(2);
	stands(3, Done, "a script's own");
	check(sim::fits(story, state) && sim::load(sim::save(state, {}), {}) == state, "all of it is saved");

	// Failing.
	sim::State lost;
	lost.player.position = {500, 0, 500};
	lost.people = {someone("friend_Dyn_0"), someone("other_Dyn_0")};
	sim::begin(story, lost);
	check(!lost.variables.contains(1000), "nobody to kill, no task");
	lost.variables[3002] = 1;
	lost.people[0].health = 0;
	for (int i = 0; i < 3; ++i) {
		sim::step(story, lost, skipped);
	}
	check(sim::standing(story, lost, 2) == Failed && sim::value(lost, 1002) == 2 && sim::value(lost, 601) == 2, "one who is to be found dies, and the script is told");

	// Without a way out it is over with the last that is active.
	sim::Story open = story;
	open.mission.objectives.resize(2);
	sim::State quick;
	quick.player.position = {15, 0, 5};
	quick.people = {someone("foe_Dyn_0")};
	quick.people[0].health = 0;
	sim::begin(open, quick);
	for (int i = 0; i < 620; ++i) {
		sim::step(open, quick, skipped);
	}
	check(sim::over(quick), "over without a way out");
	open.mission.objectives.clear();
	sim::begin(open, quick);
	for (int i = 0; i < 700; ++i) {
		sim::step(open, quick, skipped);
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
			sim::step(story, other, skipped);
			sim::step(story, once, skipped);
			check(other == once, "and goes on the same");
		}
	}
}

void testFits() {
	Run run(set(0, 1) + seconds(1));
	run.steps(1);
	check(sim::fits(run.story, run.state) && run.state.scripts[0].blocks[0].position == 4, "it fits");
	sim::State bad = run.state;
	bad.scripts[0].blocks[0].position = 3;
	check(!sim::fits(run.story, bad), "inside of a command");
	bad.scripts[0].blocks[0].position = 8;
	check(!sim::fits(run.story, bad), "after the end");
	bad.scripts[0].blocks[0].position = 7;
	check(sim::fits(run.story, bad), "at the end");
	bad.scripts[0].blocks.clear();
	check(!sim::fits(run.story, bad), "another number of blocks");
	bad.scripts.clear();
	check(!sim::fits(run.story, bad), "another number of scripts");
}

// A ZANM entry of one script with two blocks.
Bytes makeEntry(std::size_t shift = 0, const Words &code = set(0, 1) + when(is(1, 1), set(1, 2)), std::uint32_t more = 0) {
	Bytes out(0x200);
	const auto put = [&](std::size_t at, std::uint32_t value, std::size_t size = 4) {
		if (out.size() < at + size) {
			out.resize(at + size);
		}
		for (std::size_t i = 0; i < size; ++i) {
			out[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	};
	put(4, shift != 0 ? 0x18 : 0x14);
	put(0x20 + shift, 0x60);
	put(0x60, 0x68);
	put(0x64, 3);
	put(0x68, 0x111);
	put(0x6C, 0x222);
	put(0x70, 0x333);
	put(0x40 + shift, 0x80);
	put(0x44 + shift, 0x84);
	put(0x80, 0x100);
	put(0x100, 0x01000101);
	put(0x104, 0x200021);
	put(0x128, 0x190);
	put(0x12C, 2);
	put(0x190, 2, 2);
	put(0x192, 0, 2);
	put(0x160, 0x200);
	std::size_t at = 0x200;
	for (const auto &[flags, words] : {std::pair{0x102u, code}, std::pair{0x104u, loop(is(0, 1), seconds(1))}}) {
		put(at, flags == 0x102 ? 0 : 1);
		put(at + 4, flags);
		put(at + 0xC, static_cast<std::uint32_t>(0x1C + 4 * words.size()));
		at += 0x1C;
		for (const std::uint32_t word : words) {
			put(at, word);
			at += 4;
		}
	}
	put(0x164, static_cast<std::uint32_t>(at - 0x200) + more);
	out.resize(at + more);
	if (more != 0) {
		// Of the second block too.
		const std::size_t second = 0x200 + 0x1C + 4 * code.size();
		put(second + 0xC, static_cast<std::uint32_t>(at - second) + more);
	}
	return out;
}

void testParse() {
	for (const std::size_t shift : {0u, 4u}) {
		const auto read = formats::parseScripts(makeEntry(shift));
		check(read.has_value(), read ? "" : read.error().message);
		check(read && read->size() == 1 && (*read)[0].name == 0x111 && (*read)[0].automatic && (*read)[0].symbols == Words{0x333, 0x111}, "a script");
		check(read && (*read)[0].blocks.size() == 2 && !(*read)[0].blocks[0].called && (*read)[0].blocks[1].called && (*read)[0].blocks[1].symbol == 1, "its blocks");
		check(read && (*read)[0].blocks[0].words == set(0, 1) + when(is(1, 1), set(1, 2)), "its words");
	}
	const auto code = [](const Words &words, std::uint32_t more = 0) { return formats::parseScripts(makeEntry(0, words, more)).has_value(); };
	check(code(set(0, 1)) && !code(set(0, 1), 2), "a block that is no whole number of words");
	check(!code({0x100004, 0x100007}), "an IF of one word");
	check(!code(made(command::kWhile, {0}) + made(command::kElse, {1}) + made(command::kEndWhile, {0})) && !code(made(command::kWhile, {0}) + made(command::kElseIf, {1}) + made(command::kEndWhile, {0})), "an ELSE of a loop");
	check(!code(made(command::kEndWhile, {0})) && !code(made(command::kWhile, {0}) + made(command::kEndIf, {0})), "loops that are not whole");
	check(!code(when(made(command::kEndIf), {})) && !code(when(made(command::kElse), {})) && !code(when(made(command::kEndWhile), {})) && !code(when(made(command::kWhile, {0}), {})) && !code(when(until(is(1, 1)), {})), "what cannot be a condition");
	const Bytes good = makeEntry();
	const auto changed = [&](std::size_t at, std::uint32_t value, std::size_t size = 4) {
		Bytes bad = good;
		for (std::size_t i = 0; i < size; ++i) {
			bad[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
		return formats::parseScripts(bad);
	};
	check(changed(0x104, 0x200022) && !(*changed(0x104, 0x200022))[0].automatic, "one that is called");
	check(changed(0x44, 0x80) && changed(0x44, 0x80)->empty(), "no scripts");
	const auto refused = [&](std::size_t at, std::uint32_t value, const std::string &what, std::size_t size = 4) { check(!changed(at, value, size), what); };
	refused(0x100, 0x01000102, "a name that is not there");
	refused(0x190, 3, "a symbol that is not there", 2);
	refused(0x12C, 0x7FFFFFFF, "symbols outside");
	refused(0x64, 0x7FFFFFFF, "symbols of the entry outside");
	refused(0x164, 0x10000, "code outside");
	refused(0x80, 0x3F0, "a script outside");
	refused(0x200, 2, "a block's name that is not there");
	refused(0x20C, 0x1B, "a block shorter than its header");
	refused(0x20C, 0x1000, "a block longer than the code");
	refused(0x20C, 0x1E, "a block of no whole words");
	// Set is four words, then IF, its condition, set and ENDIF.
	const std::size_t first = 0x21C, if_ = first + 16, inner = if_ + 8, closing = inner + 32;
	refused(first, 0x63, "a command of no words");
	refused(first, 0xFFF00063, "a command longer than its block");
	refused(if_, 0x100004, "an IF without room for its conditions");
	refused(inner, 0x500063, "a condition longer than its IF");
	refused(inner, 0x400004, "an IF as a condition");
	refused(closing, 0x20002D, "an IF that is closed as a loop");
	refused(closing, 0x200063, "an IF that is not closed");
	refused(first, 0x400007, "a close without an open");
	refused(first, 0x400006, "an ELSE without an IF");
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!formats::parseScripts(std::span(good).first(size)) || size >= 0x84, "cut off at " + std::to_string(size));
	}
	check(!formats::parseScripts(std::span(good).first(good.size() - 1)), "cut off at the end");
	// Many scripts with the same code.
	Bytes many = good;
	many.resize(0x2000);
	for (std::size_t i = 0; i < 0x200; ++i) {
		many[0x1000 + 4 * i + 1] = std::byte{1};
	}
	many[0x40] = std::byte{0};
	many[0x41] = std::byte{0x10};
	many[0x44] = std::byte{0};
	many[0x45] = std::byte{0x18};
	check(!formats::parseScripts(many), "scripts that share their code");
	std::mt19937 random(5);
	for (int i = 0; i < 20000; ++i) {
		Bytes bad = good;
		for (unsigned k = random() % 4 + 1; k > 0; --k) {
			bad[random() % bad.size()] = static_cast<std::byte>(random());
		}
		// What is read can be run.
		if (const auto read = formats::parseScripts(bad)) {
			sim::Story story;
			story.scripts = *read;
			sim::State state;
			sim::begin(story, state);
			sim::Skipped skipped;
			for (int step = 0; step < 3; ++step) {
				sim::step(story, state, skipped);
			}
			check(sim::fits(story, state) && sim::load(sim::save(state, {}), {}).has_value(), "what is read can be run and saved");
		}
	}
	const Bytes variables{std::byte{1}, std::byte{0}, std::byte{0}, std::byte{0}, std::byte{7}, std::byte{0}, std::byte{0}, std::byte{9}};
	const auto read = formats::parseVariables(variables);
	check(read && read->size() == 1 && (*read)[0] == std::pair<std::uint32_t, std::uint32_t>{1, 7}, "a variable, without its tag");
	check(!formats::parseVariables(std::span(variables).first(7)), "half a variable");
	sim::Story story;
	story.variables = {{5, 6}, {5, 8}};
	sim::State state;
	sim::begin(story, state);
	check(sim::value(state, 5) == 8 && sim::value(state, 6) == 0, "they start with it");
}

}  // namespace

int main() {
	testControl();
	testConditions();
	testWaits();
	testCalls();
	testCharacters();
	testObjectives();
	testFits();
	testParse();
	return failures == 0 ? 0 : 1;
}
