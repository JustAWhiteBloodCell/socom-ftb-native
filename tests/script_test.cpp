// Scripts that are made here: how they are read, and how they run.
#include <bit>
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include <string>

#include "formats/bytes.h"
#include "script/runner.h"

using namespace socom;
using formats::Command;
using formats::Op;
using script::Runner;
using script::State;

namespace {

using Bytes = std::vector<std::byte>;
using Words = std::vector<std::uint32_t>;

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

void put(Bytes &out, std::size_t at, std::uint32_t value, std::size_t size = 4) {
	for (std::size_t i = 0; i < size; ++i) {
		out[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

// Words of one command.
Words make(Op op, const Words &operands, const std::vector<Words> &inside = {}) {
	Words out{0};
	out.insert(out.end(), operands.begin(), operands.end());
	for (const Words &one : inside) {
		out.insert(out.end(), one.begin(), one.end());
	}
	out[0] = static_cast<std::uint32_t>(op) | static_cast<std::uint32_t>(out.size()) << 20;
	return out;
}

constexpr std::uint32_t kSet = 0x20B, kAdd = 0x20C, kLess = 0x20D, kTimes = 0x20E, kBits = 0x20F, kFrom = 0x1A0B;

// Symbols of all scripts here: NA, the script's name, and then these variables and names.
constexpr std::uint32_t kA = 2, kB = 3, kC = 4, kFirst = 5, kSecond = 6, kExtra = 7, kSymbols = 8;
constexpr std::uint32_t kHashes = 0x1000;  // and the number of the symbol
std::uint32_t hash(std::uint32_t symbol) { return kHashes + symbol; }
std::uint32_t seconds(float value) { return std::bit_cast<std::uint32_t>(value); }

Words valve(std::uint32_t symbol, std::uint32_t value, std::uint32_t how = kSet) { return make(Op::Valve, {symbol, value, how}); }
Words is(std::uint32_t symbol, std::uint32_t value, std::uint32_t how = 0x202) { return valve(symbol, value, how); }
Words join(std::uint32_t kind) { return make(Op::Expression, {kind}); }
Words when(const std::vector<Words> &conditions) { return make(Op::If, {1}, conditions); }
Words orWhen(const std::vector<Words> &conditions) { return make(Op::ElseIf, {1}, conditions); }
const Words kElse = make(Op::Else, {1}), kEndIf = make(Op::EndIf, {1}), kEndWhile = make(Op::EndWhile, {0}), kBreak = make(Op::Break, {});
Words wait(float value) { return make(Op::Wait, {9, seconds(value)}); }
Words frames(std::uint32_t value) { return make(Op::Wait, {0x10, value}); }
Words during(const std::vector<Words> &conditions) { return make(Op::While, {0}, conditions); }
Words call(std::uint32_t symbol, bool waits = false) { return make(Op::CallAnimation, {symbol << 24 | (waits ? 0x200u : 0), 0, 0, 0}); }

struct BlockDef {
	std::uint32_t name = 2;  // a symbol
	std::uint32_t flags = 0x102;
	std::vector<Words> commands;
};
struct ScriptDef {
	std::uint32_t name = kFirst;
	std::vector<BlockDef> blocks;
	bool starts = false;
};

// An entry, with a word more in its header or not.
Bytes entry(const std::vector<ScriptDef> &scripts, std::size_t shift = 0) {
	Bytes out(0x200);
	const auto word = [&](std::uint32_t value) {
		out.resize(out.size() + 4);
		put(out, out.size() - 4, value);
	};
	put(out, 4, shift != 0 ? 0x18 : 0x14);
	put(out, 0x20 + shift, 0x60);
	put(out, 0x60, 0x68);
	put(out, 0x64, kSymbols);
	for (std::uint32_t i = 0; i < kSymbols; ++i) {
		put(out, 0x68 + 4 * i, hash(i));
	}
	put(out, 0x40 + shift, 0x100);
	put(out, 0x44 + shift, 0x100 + 4 * static_cast<std::uint32_t>(scripts.size()));
	for (std::size_t i = 0; i < scripts.size(); ++i) {
		const std::size_t at = out.size();
		put(out, 0x100 + 4 * i, static_cast<std::uint32_t>(at));
		out.resize(at + 0x68);
		put(out, at, 0x01000001);  // its name is symbol 1
		put(out, at + 4, scripts[i].starts ? 0x21 : 0x22);
		put(out, at + 0x28, static_cast<std::uint32_t>(out.size()));
		put(out, at + 0x2C, kSymbols);
		for (std::uint32_t k = 0; k < kSymbols; ++k) {
			const std::uint32_t number = k == 1 ? scripts[i].name : k;
			out.resize(out.size() + 2);
			put(out, out.size() - 2, number, 2);
		}
		// Two objects, which stand for symbols.
		put(out, at + 0x38, 2 << 16);
		put(out, at + 0x44, static_cast<std::uint32_t>(out.size()));
		for (const std::uint32_t object : {0x300u, 0x500u}) {
			word(object);
			word(0);
		}
		const std::size_t code = out.size();
		put(out, at + 0x60, static_cast<std::uint32_t>(code));
		for (const BlockDef &block : scripts[i].blocks) {
			const std::size_t begin = out.size();
			out.resize(begin + 0x1C);
			put(out, begin, block.name);
			put(out, begin + 4, block.flags);
			for (const Words &command : block.commands) {
				for (const std::uint32_t value : command) {
					word(value);
				}
			}
			put(out, begin + 0xC, static_cast<std::uint32_t>(out.size() - begin));
		}
		put(out, at + 0x64, static_cast<std::uint32_t>(out.size() - code));
	}
	return out;
}

ScriptDef plain(const std::vector<Words> &commands, std::uint32_t name = kFirst) { return {name, {{2, 0x102, commands}}, false}; }

class TestMachine final : public script::Machine {
public:
	std::vector<std::uint16_t> asked;
	int notYet = 0;
	bool answer = true;
	Done run(State &, const formats::Script &, const Command &command) override {
		if (notYet > 0) {
			--notYet;
			return Done::NotYet;
		}
		asked.push_back(command.number);
		return Done::Yes;
	}
	bool test(State &, const formats::Script &, const Command &) override { return answer; }
};

struct Run {
	explicit Run(const std::vector<ScriptDef> &scripts) : program(read(scripts)), runner(program) {}
	static formats::Program read(const std::vector<ScriptDef> &scripts) {
		auto program = formats::parseProgram(entry(scripts));
		check(program.has_value(), "program" + (program ? std::string() : ": " + program.error().message));
		return program ? std::move(*program) : formats::Program{};
	}
	void step(int count = 1) {
		for (int i = 0; i < count; ++i) {
			runner.step(state, machine);
		}
	}
	std::uint32_t value(std::uint32_t symbol) const { return state.variable(hash(symbol)); }
	formats::Program program;
	Runner runner;
	State state;
	TestMachine machine;
};

// What a, b and c are after a script ran for some steps.
std::array<std::uint32_t, 3> after(const std::vector<Words> &commands, int steps = 1, std::uint32_t problems = 0, bool answer = true) {
	Run run({plain(commands)});
	run.machine.answer = answer;
	run.runner.start(run.state, hash(kFirst));
	run.step(steps);
	check(run.state.problems == problems, "problems: " + std::to_string(run.state.problems));
	return {run.value(kA), run.value(kB), run.value(kC)};
}

using Values = std::array<std::uint32_t, 3>;

void testParse() {
	for (const std::size_t shift : {0u, 4u}) {
		const auto program = formats::parseProgram(entry({{kFirst, {{kA, 0x102, {valve(kA, 7)}}, {kB, 0x104, {}}}, true}, plain({})}, shift));
		check(program && program->scripts.size() == 2, "two scripts");
		if (program && program->scripts.size() == 2) {
			const auto &first = program->scripts[0];
			check(first.objects.size() == 2 && first.objects[0] == first.symbols[3] && first.objects[1] == first.symbols[5], "objects that stand for symbols");
			check(first.name == hash(kFirst) && first.starts && !program->scripts[1].starts && first.blocks.size() == 2, "a script");
			check(first.blocks[0].name == hash(kA) && first.blocks[0].starts && !first.blocks[1].starts, "blocks");
			check(first.blocks[0].commands.size() == 1 && first.blocks[0].commands[0].operands == Words{kA, 7, kSet}, "a command");
		}
	}
	// Which of its symbols is the name.
	Bytes named = entry({plain({})});
	const std::size_t script = formats::le32(named, formats::le32(named, 0x40));
	for (const std::uint32_t number : {0u, 2u}) {
		put(named, script, 0x01000100 | number);
		const auto program = formats::parseProgram(named);
		check(program && program->scripts[0].name == hash(number), "another symbol is the name");
	}
	put(named, script, 0x010001FF);
	check(!formats::parseProgram(named), "a name that is not there");
	const Bytes variables{std::byte{1}, std::byte{0}, std::byte{0}, std::byte{0}, std::byte{7}, std::byte{0}, std::byte{0}, std::byte{9}};
	const auto read = formats::parseVariables(variables);
	check(read && read->size() == 1 && (*read)[0] == std::pair<std::uint32_t, std::uint32_t>{1, 7}, "a variable, without its tag");
	check(!formats::parseVariables(std::span(variables).first(7)), "half a variable");
	const auto refused = [](const std::vector<Words> &commands) { return !formats::parseProgram(entry({plain(commands)})); };
	const Words yes = when({is(kA, 0)}), round = during({is(kA, 0)});
	check(refused({kEndIf}) && refused({kElse}) && refused({kEndWhile}) && refused({yes}) && refused({round}), "ends without a beginning, or the other way round");
	check(refused({yes, kElse, kElse, kEndIf}) && refused({yes, kElse, orWhen({}), kEndIf}), "arms after the last");
	check(refused({round, kElse, kEndWhile}) && refused({yes, round, kEndWhile, kEndWhile}) && refused({yes, round, kEndIf, kEndIf}), "an arm outside an If, and ends of the wrong kind");
	check(!refused({yes, round, kEndIf, kEndWhile}), "an If may end inside a While begun after it, as the game matches each kind apart");
	check(refused({when({when({})})}), "conditions in conditions");
	check(refused({make(Op::WaitUntil, {1})}), "a wait for no more than a word");
	std::vector<Words> deep;
	for (int i = 0; i < 40; ++i) {
		deep.push_back(yes);
	}
	for (int i = 0; i < 40; ++i) {
		deep.push_back(kEndIf);
	}
	check(refused(deep), "too deep");
	check(refused({{0}}) && refused({{0x00200063}}), "a command of no words, or of more than there are");

	// Scripts that share what they are made of.
	Bytes many = entry({plain({valve(kA, 1), valve(kA, 2)})});
	put(many, 0x44, 0x1C0);
	const std::uint32_t at = 0x200;
	for (std::size_t i = 0x100; i < 0x1C0; i += 4) {
		put(many, i, at);
	}
	check(!formats::parseProgram(many), "the same one many times");

	const Bytes whole = entry({{kFirst, {{kA, 0x102, {yes, valve(kB, 1), kElse, call(kSecond), kEndIf, wait(1)}}}, true}, plain({round, kBreak, kEndWhile}, kSecond)});
	for (std::size_t n = 0; n < whole.size(); ++n) {
		(void)formats::parseProgram(std::span(whole).first(n));
	}
	check(!formats::parseProgram(std::span(whole).first(whole.size() - 1)), "cut");
	std::mt19937 random(5);
	int survived = 0;
	for (int i = 0; i < 20'000; ++i) {
		Bytes bad = whole;
		for (int k = 0; k < 1 + i % 3; ++k) {
			bad[random() % bad.size()] = static_cast<std::byte>(random());
		}
		const auto program = formats::parseProgram(bad);
		if (program) {
			++survived;
			const Runner runner(*program);
			State state;
			TestMachine machine;
			runner.load(state);
			runner.start(state, hash(kSecond));
			for (int k = 0; k < 4; ++k) {
				runner.step(state, machine);
			}
			check(runner.load(runner.save(state)) == state, "what damaged scripts do can be saved");
		}
	}
	check(survived > 100, "damaged scripts that are read: " + std::to_string(survived));
}

void testValves() {
	check(after({valve(kA, 5), valve(kB, 3), valve(kB, 4, kAdd)}) == Values{5, 7, 0}, "set and add");
	check(after({valve(kA, 5), valve(kA, 3, kLess), valve(kB, 5), valve(kB, 9, kLess)}) == Values{2, 0, 0}, "subtract, not below 0");
	check(after({valve(kA, 5), valve(kA, 3, kTimes), valve(kB, 5), valve(kB, 0xA, kBits)}) == Values{15, 15, 0}, "multiply, or");
	check(after({valve(kA, 0x1000005), valve(kB, 0xFFFFFF), valve(kB, 2, kAdd)}) == Values{5, 1, 0}, "24 bits");
	check(after({valve(kA, 5), valve(kB, kA, kFrom)}) == Values{5, 5, 0}, "from a variable");
	check(after({valve(kA, 5, 0x20A), valve(kA, 5, 0x30B), valve(99, 1), valve(kA, 99, kFrom), make(Op::Valve, {kA})}, 1, 5) == Values{0, 0, 0}, "what is not known");
	const auto holds = [](std::uint32_t now, std::uint32_t how, std::uint32_t value) {
		return after({valve(kA, now), when({is(kA, value, how)}), valve(kB, 1), kEndIf})[1] == 1;
	};
	for (std::uint32_t a : {0u, 3u, 4u, 5u}) {
		check(holds(a, 0x201, 4) == (a != 4) && holds(a, 0x202, 4) == (a == 4) && holds(a, 0x203, 4) == (a > 4) && holds(a, 0x204, 4) == (a < 4) &&
				  holds(a, 0x205, 4) == (a >= 4) && holds(a, 0x206, 4) == (a <= 4) && holds(a, 0x208, 4) == ((a & 4) != 0), "compare " + std::to_string(a));
	}
	check(after({when({is(kA, 0, 0x207)}), valve(kB, 1), kEndIf}, 1, 1) == Values{0, 0, 0}, "a way to compare that is not known");
}

void testConditions() {
	constexpr std::uint32_t kNot = 1, kAnd = 2, kOr = 3, kOpen = 4, kClose = 5;
	const auto holds = [](const std::vector<Words> &conditions) { return after({when(conditions), valve(kB, 1), kEndIf})[1] == 1; };
	const Words yes = is(kA, 0), no = is(kA, 1);
	check(holds({}) && holds({yes}) && !holds({no}) && !holds({yes, no}), "none, one, two");
	check(holds({no, join(kOr), yes}) && !holds({no, join(kAnd), yes}) && holds({join(kNot), no}) && !holds({join(kNot), yes}), "joined");
	check(!holds({yes, join(kOr), yes, join(kAnd), no}) && holds({yes, join(kOr), join(kOpen), yes, join(kAnd), no, join(kClose)}), "left to right, but for parentheses");
	check(holds({join(kNot), join(kOpen), yes, join(kAnd), no, join(kClose)}) && holds({yes, join(kAnd), join(kNot), no}), "not");
	check(after({when({join(9)}), valve(kB, 1), kEndIf}, 1, 1)[1] == 0, "a join that is not known");
	const Words other = make(Op::Program, {kA});
	check(after({when({other}), valve(kB, 1), kEndIf})[1] == 1 && after({when({other}), valve(kB, 1), kEndIf}, 1, 0, false)[1] == 0, "the owner's");
	std::vector<Words> deep(30, join(kOpen));
	Run bottomless({plain({when(deep), valve(kB, 1), kEndIf})});
	bottomless.runner.start(bottomless.state, hash(kFirst));
	bottomless.step();
	check(bottomless.value(kB) == 0 && bottomless.state.problems > 0, "too deep");
	check(holds({make(Op::Random, {seconds(1)})}) && !holds({make(Op::Random, {seconds(0)})}), "sure, and never");
	int often = 0;
	Run run({plain({during({}), when({make(Op::Random, {seconds(0.25f)})}), valve(kA, 1, kAdd), kEndIf, kEndWhile})});
	run.runner.start(run.state, hash(kFirst));
	run.step(1000);
	often = static_cast<int>(run.value(kA));
	check(often > 180 && often < 320, "a quarter of the times: " + std::to_string(often));
}

void testFlow() {
	const auto arms = [](std::uint32_t a) {
		return after({valve(kA, a), when({is(kA, 1)}), valve(kB, 1), orWhen({is(kA, 2)}), valve(kB, 2), orWhen({is(kA, 2)}), valve(kB, 9), kElse, valve(kB, 3), kEndIf, valve(kC, 1)});
	};
	check(arms(1) == Values{1, 1, 1} && arms(2) == Values{2, 2, 1} && arms(3) == Values{3, 3, 1}, "the first arm that holds");
	check(after({when({is(kA, 0)}), when({is(kA, 1)}), valve(kB, 1), kElse, valve(kB, 2), kEndIf, kElse, valve(kC, 1), kEndIf}) == Values{0, 2, 0}, "arms in arms");
	const std::vector<Words> loop{during({is(kA, 3, 0x204)}), valve(kA, 1, kAdd), kEndWhile, valve(kB, 1)};
	check(after(loop, 3) == Values{3, 0, 0} && after(loop, 4) == Values{3, 1, 0}, "once a step");
	check(after({during({}), valve(kA, 1, kAdd), when({is(kA, 2)}), kBreak, kEndIf, kEndWhile, valve(kB, 1)}, 9) == Values{2, 1, 0}, "out of a loop");
	check(after({valve(kA, 1), kBreak, valve(kB, 1)}, 3) == Values{1, 0, 0}, "out of what is none");
	// As the first disc's BANG_VILLAGE has it: the If's EndIf is in the loop, so either way the loop runs, and its body once a step.
	const std::vector<Words> crossed{when({is(kA, 1)}), valve(kB, 1), during({}), valve(kC, 1, kAdd), kEndIf, kEndWhile};
	std::vector<Words> set{valve(kA, 1)};
	set.insert(set.end(), crossed.begin(), crossed.end());
	const Values skipped = after(crossed, 3), taken = after(set, 3);
	check(skipped[1] == 0 && skipped[2] > 0 && taken[1] == 1 && taken[2] > 0, "an If that ends in a loop");
	check(after({valve(kA, 1, kAdd), make(Op::Loop, {1, 0xFFFFFFFF}), valve(kB, 1)}, 5) == Values{5, 0, 0}, "the block again, once a step");
	check(after({make(Op::Loop, {1, 3}), Words{1u << 20 | 0x10}, valve(kB, 1)}, 1, 2) == Values{0, 1, 0}, "another number of times is not known");
	const std::vector<Words> late{valve(kA, 1), wait(0.1f), valve(kB, 1)};
	check(after(late, 6) == Values{1, 0, 0} && after(late, 7) == Values{1, 1, 0}, "six steps");
	const std::vector<Words> counted{frames(3), valve(kB, 1)};
	check(after(counted, 3)[1] == 0 && after(counted, 4)[1] == 1, "three steps");
	check(after({frames(0), wait(0), wait(-1), wait(std::numeric_limits<float>::quiet_NaN()), valve(kB, 1)})[1] == 1, "no time");
	check(after({make(Op::Wait, {0x33, 1}), valve(kB, 1)}, 1, 1)[1] == 1, "a wait that is not known");
	const std::vector<Words> random{make(Op::Wait, {0x29, seconds(9), seconds(0.1f), seconds(0.1f)}), valve(kB, 1)};
	check(after(random, 6)[1] == 0 && after(random, 13)[1] == 1, "a random share");
	Run run({plain({make(Op::WaitUntil, {1, 0}, {is(kA, 1)}), valve(kB, 1)})});
	run.runner.start(run.state, hash(kFirst));
	run.step(5);
	check(run.value(kB) == 0, "until");
	run.state.set(hash(kA), 1);
	run.step();
	check(run.value(kB) == 1 && run.state.threads.empty(), "now, and at its end");

	Run asking({plain({make(Op::FlashPlay, {7}), valve(kB, 1)})});
	asking.machine.notYet = 2;
	asking.runner.start(asking.state, hash(kFirst));
	asking.step(2);
	check(asking.value(kB) == 0 && asking.machine.asked.empty(), "not yet");
	asking.step();
	check(asking.value(kB) == 1 && asking.machine.asked == std::vector<std::uint16_t>{0x55}, "the owner's commands");
}

void testCalls() {
	{
		Run run({plain({call(kSecond, true), valve(kA, 1)}), plain({frames(2), valve(kB, 1)}, kSecond)});
		run.runner.start(run.state, hash(kFirst));
		run.step(3);
		check(run.value(kB) == 0 && run.value(kA) == 0, "waits for the one it called");
		run.step();
		check(run.value(kB) == 1 && run.value(kA) == 1 && run.state.threads.empty(), "and goes on as it ends");
	}
	{
		Run run({plain({call(kSecond), valve(kA, 1)}), plain({frames(2), valve(kB, 1)}, kSecond)});
		run.runner.start(run.state, hash(kFirst));
		run.step();
		check(run.value(kA) == 1 && run.value(kB) == 0 && run.state.threads.size() == 1, "does not wait");
		run.runner.stop(run.state, hash(kSecond));
		check(run.state.threads.empty() && !run.runner.start(run.state, 99), "stopped; no such one");
	}
	{
		Run run({plain({call(kSecond), make(Op::InvalidateAnimation, {kSecond}), call(kSecond), make(Op::InvalidateAnimation, {99})}), plain({valve(kB, 1, kAdd)}, kSecond)});
		run.runner.start(run.state, hash(kFirst));
		run.step();
		check(run.value(kB) == 0, "one that is called starts in the next step");
		run.step(3);
		check(run.value(kB) == 1 && run.state.problems == 1, "and not any more when it is made invalid, while one that runs goes on");
		check(run.runner.load(run.runner.save(run.state)) == run.state, "which is saved");
		run.state.invalid.insert(hash(kA));
		Bytes bytes = run.runner.save(run.state);
		check(run.runner.load(bytes) == run.state, "two");
		put(bytes, bytes.size() - 12, hash(kSecond));
		check(!run.runner.load(bytes), "not in order");
	}
	{
		Run run({plain({call(kSecond), make(Op::StopAnimation, {kSecond})}), plain({valve(kB, 1)}, kSecond)});
		run.runner.start(run.state, hash(kFirst));
		run.step(3);
		check(run.value(kB) == 0, "stopped before it started");
	}
	{
		Run run({plain({call(kC), make(Op::CallSequence, {kC}), make(Op::StopAnimation, {99})})});
		run.runner.start(run.state, hash(kFirst));
		run.step();
		check(run.state.problems == 3, "what is not there");
	}
	{
		Run run({plain({frames(1), make(Op::StopAnimation, {kSecond}), valve(kA, 1)}), plain({during({}), valve(kB, 1, kAdd), kEndWhile}, kSecond)});
		run.runner.start(run.state, hash(kSecond));
		run.runner.start(run.state, hash(kFirst));
		run.step(9);
		check(run.value(kA) == 1 && run.value(kB) == 2 && run.state.threads.empty(), "stops another");
	}
	{
		Run run({plain({valve(kA, 1), make(Op::StopAnimation, {kFirst}), valve(kB, 1)})});
		run.runner.start(run.state, hash(kFirst));
		run.step(2);
		check(run.value(kA) == 1 && run.value(kB) == 0 && run.state.threads.empty(), "stops itself");
	}
	{
		// By the name "this", which none has, with a block that goes on for ever.
		Run run({{kFirst, {{kA, 0x102, {frames(3), make(Op::StopAnimation, {kExtra}), valve(kC, 1)}}, {kB, 0x102, {during({}), valve(kB, 1, kAdd), kEndWhile}}}, false}});
		run.program.scripts[0].symbols[kExtra] = 0xFEEE8227;
		run.runner.start(run.state, hash(kFirst));
		run.step(2);
		check(run.state.threads.size() == 2, "both blocks run");
		run.step(5);
		check(run.state.threads.empty() && run.value(kC) == 0, "stops itself, whole, as this");
	}
	{
		Run run({{kFirst, {{kA, 0x102, {make(Op::CallSequence, {kExtra}), frames(2), make(Op::StopSequence, {kExtra}), valve(kC, 1)}}, {kExtra, 0x104, {during({}), valve(kB, 1, kAdd), kEndWhile}},
						  {kB, 0x102, {valve(kA, 1)}}}, false}});
		run.runner.start(run.state, hash(kFirst));
		run.step();
		check(run.value(kA) == 1 && run.value(kB) == 1, "blocks run side by side, and one when it is called");
		run.step(9);
		check(run.value(kC) == 1 && run.value(kB) == 2 && run.state.threads.empty(), "and stops");
	}
	{
		Run run({{kFirst, {{kA, 0x102, {make(Op::CallSequence, {kExtra}), make(Op::CallSequence, {kExtra}), frames(2), make(Op::CallSequence, {kExtra}), frames(2), make(Op::StopSequence, {kExtra})}},
						  {kExtra, 0x104, {during({}), valve(kB, 1, kAdd), kEndWhile}}}, false}});
		run.runner.start(run.state, hash(kFirst));
		run.step(20);
		check(run.value(kB) == 4 && run.state.threads.empty(), "a block that runs is not called again: " + std::to_string(run.value(kB)));
	}
	{
		// The one that is called counts, and takes a while.
		const ScriptDef slow = plain({valve(kB, 1, kAdd), frames(6), valve(kC, 1, kAdd)}, kSecond);
		Run run({plain({call(kSecond), call(kSecond), frames(3), call(kSecond, true), valve(kA, 1), frames(6), call(kSecond)}), slow});
		run.runner.start(run.state, hash(kFirst));
		run.step(5);
		check(run.value(kB) == 1 && run.value(kC) == 0 && run.value(kA) == 1, "one that runs goes on as it was, and nobody waits for it");
		run.runner.start(run.state, hash(kSecond));
		run.step(3);
		check(run.value(kB) == 1 && run.value(kC) == 1, "not even when it is started from outside");
		run.step(20);
		check(run.value(kB) == 2 && run.value(kC) == 2, "when it has ended it starts again");
	}
	{
		Run run({plain({call(kSecond), frames(2), make(Op::StopAnimation, {kSecond}), call(kSecond)}), plain({valve(kB, 1, kAdd), frames(60)}, kSecond)});
		run.runner.start(run.state, hash(kFirst));
		run.step(6);
		check(run.value(kB) == 2, "and when it was stopped, at once: " + std::to_string(run.value(kB)));
	}
	{
		Run run({plain({frames(2), call(kSecond)}), plain({valve(kB, 1, kAdd), frames(2)}, kSecond)});
		run.runner.start(run.state, hash(kSecond));
		run.runner.start(run.state, hash(kFirst));
		run.step(5);
		check(run.value(kB) == 2, "one that has ended in the same step: " + std::to_string(run.value(kB)));
	}
	{
		// Both are called in one step, by two.
		Run run({plain({call(kSecond)}), {kExtra, {{kA, 0x102, {call(kSecond)}}}, false}, plain({valve(kB, 1, kAdd), frames(3)}, kSecond)});
		run.runner.start(run.state, hash(kFirst));
		run.runner.start(run.state, hash(kExtra));
		run.step(4);
		check(run.value(kB) == 1, "nor twice in one step");
	}
	{
		// What a script is for.
		constexpr std::uint32_t kOwn = 0x300, kTask = 4711;
		Run run({{kFirst, {{kA, 0x102, {valve(0, 5, kOwn | 0xB), make(Op::CallSequence, {kExtra}), call(kSecond)}}, {kExtra, 0x104, {when({is(0, 5, kOwn | 2)}), valve(kA, 1), kEndIf}}}, false},
				 plain({when({is(0, 5, kOwn | 2)}), valve(kB, 1), kEndIf, valve(0, 6, kOwn | 0xB)}, kSecond)});
		run.runner.start(run.state, hash(kFirst), kTask);
		check(run.runner.load(run.runner.save(run.state)) == run.state && run.state.threads[0].self == kTask, "which is saved");
		run.step(3);
		check(run.state.variable(kTask) == 5 && run.value(kA) == 1, "the variable a script is for, in all of its blocks");
		check(run.value(kB) == 0 && run.state.problems == 2, "and none for one that is for nothing");
	}
	{
		Run run({{kFirst, {{kA, 0x102, {valve(kA, 1, kAdd), frames(9)}}}, true}});
		run.runner.start(run.state, hash(kFirst), 7);
		run.runner.load(run.state);
		run.step(3);
		check(run.value(kA) == 1 && run.state.threads.size() == 1 && run.state.threads[0].self == 7, "what runs already does not start by itself");
	}
	{
		Run run({plain({call(kSecond), valve(kA, 1, kAdd)}), {kSecond, {}, false}});
		run.runner.start(run.state, hash(kFirst));
		run.step(2);
		check(run.state.problems == 1, "one without blocks");
	}
	{
		Run run({plain({call(kSecond)}), {kSecond, {{kA, 0x104, {valve(kA, 1)}}, {kB, 0x102, {valve(kB, 1)}}}, false}});
		run.runner.start(run.state, hash(kFirst));
		run.step(2);
		check(run.value(kA) == 0 && run.value(kB) == 1, "a call starts what starts with its script");
	}
	{
		Run run({{kFirst, {{kA, 0x102, {valve(kA, 1)}}}, true}, plain({valve(kB, 1)}, kSecond)});
		run.runner.load(run.state);
		run.step();
		check(run.value(kA) == 1 && run.value(kB) == 0, "what starts by itself");
	}
	{
		std::vector<BlockDef> many(1500, {kA, 0x102, {frames(9)}});
		Run run({{kFirst, many, false}});
		run.runner.start(run.state, hash(kFirst));
		run.step(2);
		check(run.state.threads.size() == 1024 && run.state.problems > 0, "not without end");
		check(run.runner.load(run.runner.save(run.state)) == run.state, "and can be saved");
	}
}

void testSave() {
	Run run({plain({call(kSecond, true), valve(kA, 1)}), plain({wait(0.5f), valve(kB, 1), frames(9)}, kSecond)});
	run.state.set(hash(kC), 12);
	run.runner.start(run.state, hash(kFirst));
	run.step(4);
	run.state.problems = 3;
	const Bytes bytes = run.runner.save(run.state);
	const auto again = run.runner.load(bytes);
	check(again && *again == run.state && run.runner.save(*again) == bytes, "saved and loaded" + (again ? "" : ": " + again.error()));
	if (!again) {
		return;
	}
	State other = *again;
	for (int i = 0; i < 60; ++i) {
		run.step();
		run.runner.step(other, run.machine);
	}
	check(other == run.state && run.value(kA) == 1, "and goes on alike");
	int cut = 0;
	for (std::size_t n = 0; n < bytes.size(); ++n) {
		cut += run.runner.load(std::span(bytes).first(n)) ? 1 : 0;
	}
	Bytes longer = bytes;
	longer.push_back(std::byte{0});
	check(cut == 0 && !run.runner.load(longer), "cut, or more");
	const auto with = [&](std::size_t at, std::uint32_t value) {
		Bytes changed = bytes;
		put(changed, at, value);
		return run.runner.load(changed);
	};
	check(!with(0, 1) && !with(4, 9) && with(4, 9).error().contains("version") && !with(8, 9), "another kind, version or program");
	const auto refused = [&](const std::function<void(State &)> &change) {
		State state = *again;
		change(state);
		return !run.runner.load(run.runner.save(state));
	};
	check(refused([](State &s) { s.random = 0; }) && refused([](State &s) { s.variables[5] = 0x1000000; }), "what cannot be");
	check(refused([](State &s) { s.threads[0].script = 9; }) && refused([](State &s) { s.threads[0].block = 9; }) && refused([](State &s) { s.threads[0].at = 9; }) &&
			  refused([](State &s) { s.threads[0].wait = 0xFFFFFFFF; }) && refused([](State &s) { s.threads[0].run = 0; }) && refused([](State &s) { s.threads[0].run = 99; }) &&
			  refused([](State &s) { s.threads[0].waitsFor = 99; }) && refused([](State &s) { s.threads[0].waitsFor = s.threads[0].run; }) &&
			  refused([](State &s) { s.threads.resize(1025, s.threads[0]); }), "threads that cannot be");
	std::mt19937 random(6);
	int survived = 0;
	for (int i = 0; i < 20'000; ++i) {
		Bytes bad = bytes;
		for (int k = 0; k < 1 + i % 3; ++k) {
			bad[random() % bad.size()] = static_cast<std::byte>(random());
		}
		auto state = run.runner.load(bad);
		if (state) {
			++survived;
			for (int k = 0; k < 3; ++k) {
				run.runner.step(*state, run.machine);
			}
			check(run.runner.load(run.runner.save(*state)) == *state, "what a damaged state became can be saved");
		}
	}
	check(survived > 50 && survived < 19'000, "damaged states that load: " + std::to_string(survived));
}

}  // namespace

// Which scripts run at all: as in the game, a script that nothing calls does not, though it is there.
void testReached() {
	using formats::Block, formats::Command, formats::Op, formats::Script;
	const auto command = [](Op op, std::uint32_t operand) {
		Command out;
		out.number = static_cast<std::uint16_t>(op);
		out.operands = {operand};
		return out;
	};
	const auto script = [](std::uint32_t name, bool starts, std::vector<Block> blocks, std::vector<std::uint32_t> symbols) {
		Script out{name, starts, std::move(symbols), std::move(blocks)};
		return out;
	};
	const auto block = [](bool starts, std::vector<Command> commands, std::uint32_t name = 0) { return Block{name, starts, std::move(commands)}; };
	formats::Program program;
	program.scripts = {
		// Starts by itself, calls the second and shows the third as a scene.
		script(0x10, true, {block(true, {command(Op::CallAnimation, 1u << 24), command(Op::Cinema, 2)})}, {0x10, 0x20, 0x30}),
		// Called: its block that waits does not run, but for the one it calls by name.
		script(0x20, false, {block(true, {command(Op::CallSequence, 1)}), block(false, {}, 0x77), block(false, {})}, {0x20, 0x77}),
		// A scene: its last block that waits runs as it ends.
		script(0x30, false, {block(true, {}), block(false, {}), block(false, {})}, {0x30}),
		// Nothing calls it, and what only it calls does not run either.
		script(0x50, false, {block(true, {command(Op::CallAnimation, 1u << 24)})}, {0x50, 0x60}),
		script(0x60, false, {block(true, {})}, {0x60}),
	};
	const std::set<std::pair<std::uint32_t, std::size_t>> run{{0x10, 0}, {0x20, 0}, {0x20, 1}, {0x30, 0}, {0x30, 2}};
	check(formats::reached(program) == run, "what starts, what it calls, its sequences called by name, and the end of a scene; not what nothing reaches");
	check(formats::reached({}).empty(), "of nothing");
}

// Where a scene's track leaves someone: its end, of a block that runs, and of nothing that does not.
void testSceneEnd() {
	using formats::Block, formats::Command, formats::Motion, formats::Op, formats::Script;
	constexpr std::uint32_t kWho = 0x98197A65, kScript = 0x10;
	Motion track;
	Motion::Place first{0, 1, {}}, last{1, 2, {}};
	first.curve = {{{1, 0, 0, 0}, {2, 0, 0, 0}, {3, 0, 0, 0}}};
	last.curve = {{{-354, 0, 0, 0}, {-19, 0, 0, 0}, {-134, 0, 0, 0}}};
	track.places = {first, last};
	Command moves;
	moves.number = static_cast<std::uint16_t>(Op::Motion);
	moves.operands.assign(17, 0);
	moves.operands[0] = 1;
	moves.operands[2] = 0u << 16 | 0u << 8;  // the first track, the first object
	formats::Program program;
	Script script{kScript, false, {kScript}, {Block{0, true, {moves}}}};
	script.objects = {kWho};
	program.scripts = {script};
	program.motions = {track};
	const auto end = formats::sceneEnd(program, {{kScript, 0}}, kWho);
	check(end && end->position == std::array<float, 3>{-354, -19, -134}, "the end of the track");
	check(!formats::sceneEnd(program, {}, kWho) && !formats::sceneEnd(program, {{kScript, 0}}, 0x1234), "not of a block that does not run, nor of another");
}

// A game that numbers its commands otherwise, as Fireteam Bravo 1 does from 54 on, and whose WAIT_UNTIL has one word.
void testWords() {
	const formats::CommandWords ftb2 = formats::ftb2Words();
	check(ftb2.shared(0x63) == 0x63 && ftb2.shared(0xAB) == 0xAB && ftb2.waitUntilWords() == 2, "Fireteam Bravo 2's numbers are the shared ones");
	const formats::CommandWords other({{0, 0x53, 0}, {0x54, 0x69, 0x5C}, {0x6A, 0xA0, 0x73}}, 1);
	check(other.shared(0x12) == 0x12 && other.shared(0x5B) == 0x63 && other.shared(0x6A) == 0x73 && other.shared(0xA0) == 0xA9, "ranges onto the shared numbers");
	check(other.shared(0xB0) == (formats::CommandWords::kOwn | 0xB0) && other.shared(0xB0) != 0xB0, "a number of that game alone is no shared one");

	Words condition = valve(kA, 7, 0x202);
	condition[0] = (condition[0] & 0xFFFF0000) | 0x5B;  // VALVE as the other game numbers it
	const Bytes bytes = entry({plain({make(Op::WaitUntil, {0}, {condition})})});
	const auto program = formats::readProgram(bytes, other);
	const bool parsed = program && !program->scripts.empty() && !program->scripts[0].blocks.empty() && program->scripts[0].blocks[0].commands.size() == 1;
	check(parsed, "a WAIT_UNTIL of one word");
	if (parsed) {
		const formats::Command &until = program->scripts[0].blocks[0].commands[0];
		check(until.is(Op::WaitUntil) && until.operands == Words{0} && until.conditions.size() == 1 && until.conditions[0].is(Op::Valve) &&
				  until.conditions[0].operands == Words{kA, 7, 0x202},
			  "its condition, by the shared number");
	}
}

// A scene of menus whose header has a word more for a dialog's module, as Fireteam Bravo 1's: a header of the same layout
// from its word 5, word 6 the dialog's name. Here it shares the entry's symbols and scripts.
void testScene() {
	constexpr std::uint32_t kDialog = 0xD1A106;
	Bytes bytes = entry({plain({valve(kA, 1)}), plain({}, kSecond)}, 4);
	const std::size_t module = bytes.size();
	bytes.resize(module + 0x60);
	put(bytes, module + 0x18, kDialog);
	put(bytes, module + 0x20, formats::le32(bytes, 0x24));
	put(bytes, module + 0x40, formats::le32(bytes, 0x44));
	put(bytes, module + 0x44, formats::le32(bytes, 0x48));
	put(bytes, 0x14, static_cast<std::uint32_t>(module + 0x14));
	const auto scene = formats::readScene(bytes, formats::ftb2Words());
	check(scene && scene->scripts.size() == 4, "the entry's scripts and the module's");
	if (scene && scene->scripts.size() == 4) {
		check(scene->scripts[0].dialog == 0 && scene->scripts[1].dialog == 0 && scene->scripts[2].dialog == kDialog && scene->scripts[3].dialog == kDialog, "which dialog each is of");
		check(scene->scripts[2].name == hash(kFirst) && scene->scripts[3].name == hash(kSecond) && scene->scripts[2].blocks.size() == 1, "the module's scripts");
	}
	const auto program = formats::readProgram(bytes, formats::ftb2Words());
	check(program && program->scripts.size() == 2, "a program without its modules");

	Bytes outside = bytes;
	put(outside, 0x14, static_cast<std::uint32_t>(outside.size()));
	check(!formats::readScene(outside, formats::ftb2Words()), "a module outside the entry");
	put(outside, 0x14, 0x10);
	check(!formats::readScene(outside, formats::ftb2Words()), "a module before the entry");
	for (const std::uint32_t size : {0x10u, 0x1Au, 0x58u}) {
		Bytes odd = bytes;
		put(odd, 4, size);
		check(!formats::readScene(odd, formats::ftb2Words()) && !formats::readProgram(odd, formats::ftb2Words()), "a header of size " + std::to_string(size));
	}
	for (std::size_t n = 0; n < bytes.size(); n += 7) {
		(void)formats::readScene(std::span(bytes).first(n), formats::ftb2Words());
	}
}

int main() {
	testParse();
	testWords();
	testScene();
	testReached();
	testSceneEnd();
	testValves();
	testConditions();
	testFlow();
	testCalls();
	testSave();
	return failures == 0 ? 0 : 1;
}
