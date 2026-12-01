#include "script/runner.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <optional>

#include "formats/bytes.h"

namespace socom::script {

namespace {

using formats::Block;
using formats::Op;
using formats::Script;

constexpr std::uint32_t kValue = 0xFFFFFF;       // the bits of a variable
constexpr std::size_t kMostThreads = 1024, kMostVariables = 16384;
constexpr std::uint32_t kMostCommands = 20'000;  // of one block in one step
constexpr std::uint32_t kLongestWait = 60 * 60 * 24;
constexpr std::uint32_t kThis = 0xFEEE8227;  // CRC-32 of "this"
constexpr std::uint32_t kMagic = 0x53435253;  // "SRCS"
constexpr std::uint32_t kVersion = 5;

std::optional<std::uint32_t> operand(const Command &command, std::size_t i) {
	return i < command.operands.size() ? std::optional(command.operands[i]) : std::nullopt;
}

std::optional<std::uint32_t> symbol(const Script &script, std::optional<std::uint32_t> number) {
	return number && *number < script.symbols.size() ? std::optional(script.symbols[*number]) : std::nullopt;
}

// A number below 1.
double next(std::uint64_t &random) {
	random ^= random << 13;
	random ^= random >> 7;
	random ^= random << 17;
	return static_cast<double>(random >> 11) / 9007199254740992.0;
}

std::uint32_t stepsOf(float seconds) {
	const double steps = std::ceil(static_cast<double>(seconds) * 60 - 1e-3);
	return !(steps > 0) ? 0 : static_cast<std::uint32_t>(std::min(steps, static_cast<double>(kLongestWait)));
}

}  // namespace

std::uint32_t State::variable(std::uint32_t name) const {
	const auto found = variables.find(name);
	return found == variables.end() ? 0 : found->second;
}

void State::set(std::uint32_t name, std::uint32_t value) {
	if (variables.size() < kMostVariables || variables.contains(name)) {
		variables.insert_or_assign(name, value & kValue);
	} else {
		++problems;
	}
}

// One step of one block.
class Step {
public:
	// pending: what others have called in this step.
	Step(const Runner &runner, State &state, Machine &machine, Thread &thread, const std::vector<Thread> &pending)
		: runner_(runner), state_(state), machine_(machine), thread_(thread), pending_(pending), script_(runner.program_.scripts[thread.script]), block_(script_.blocks[thread.block]) {}

	// False when the block is at its end.
	bool run() {
		if (thread_.waitsFor != 0) {
			if (std::ranges::any_of(state_.threads, [&](const Thread &one) { return one.run == thread_.waitsFor; })) {
				return true;
			}
			thread_.waitsFor = 0;
		}
		if (thread_.wait > 0 && --thread_.wait > 0) {
			return true;
		}
		for (std::uint32_t count = 0; thread_.at < block_.commands.size(); ++count) {
			if (count == kMostCommands) {
				++state_.problems;
				return false;
			}
			if (!command(block_.commands[thread_.at])) {
				return true;
			}
		}
		return false;
	}

	std::vector<Thread> started;         // to run after those that run
	std::vector<Thread> called;          // to run from the next step on
	std::vector<std::uint32_t> stopped;  // numbers of scripts
	std::vector<std::uint32_t> stoppedBlocks;
	bool stopsRun = false;               // and the run that it is of

private:
	// False if the step ends there.
	bool command(const Command &c) {
		const std::uint32_t here = thread_.at++;
		switch (static_cast<Op>(c.number)) {
		case Op::If:
			if (!holds(c)) {
				arm(here);
			}
			return true;
		case Op::ElseIf:
		case Op::Else:
			// From the arm before, which held.
			thread_.at = c.end + 1;
			return true;
		case Op::EndIf: return true;
		case Op::While:
			if (!c.conditions.empty() && !holds(c)) {
				thread_.at = c.next + 1;
			}
			return true;
		case Op::EndWhile:
			// A loop without a wait in it goes round once a step.
			thread_.at = c.next;
			return false;
		case Op::Break:
			thread_.at = std::min(c.next + 1, static_cast<std::uint32_t>(block_.commands.size()));
			return true;
		case Op::Loop: {
			// The block again. Other numbers than for ever are not known.
			constexpr std::uint32_t kForEver = 0xFFFFFFFF;
			if (operand(c, 1) != kForEver) {
				++state_.problems;
				return true;
			}
			thread_.at = 0;
			return false;
		}
		case Op::Wait: return wait(c);
		case Op::WaitUntil:
			if (!holds(c)) {
				thread_.at = here;
				return false;
			}
			return true;
		case Op::Valve: change(c); return true;
		case Op::CallAnimation: return call(c);
		case Op::StopAnimation:
			if (const auto name = symbol(script_, operand(c, 0))) {
				// Its own goes by that name, and only this run of it.
				if (*name == kThis) {
					stopsRun = true;
					thread_.at = static_cast<std::uint32_t>(block_.commands.size());
					return true;
				}
				const auto number = find(*name);
				if (number) {
					stopped.push_back(*number);
					std::erase_if(called, [&](const Thread &one) { return one.script == *number; });
					if (*number == thread_.script) {
						thread_.at = static_cast<std::uint32_t>(block_.commands.size());
						return true;
					}
				}
			} else {
				++state_.problems;
			}
			return true;
		case Op::InvalidateAnimation:
			if (const auto name = symbol(script_, operand(c, 0)); name && state_.invalid.size() < kMostVariables) {
				state_.invalid.insert(*name);
			} else {
				++state_.problems;
			}
			return true;
		case Op::CallSequence:
		case Op::StopSequence: {
			const auto name = symbol(script_, operand(c, 0));
			const auto found = name ? std::ranges::find(script_.blocks, *name, &Block::name) : script_.blocks.end();
			if (found == script_.blocks.end()) {
				++state_.problems;
				return true;
			}
			const auto number = static_cast<std::uint32_t>(found - script_.blocks.begin());
			if (c.is(Op::CallSequence)) {
				// One that runs goes on.
				const auto same = [&](const Thread &one) { return one.run == thread_.run && one.block == number; };
				if (std::ranges::none_of(state_.threads, same) && std::ranges::none_of(started, same)) {
					started.push_back({thread_.script, number, 0, 0, 0, thread_.run, thread_.self});
				}
			} else {
				stoppedBlocks.push_back(number);
			}
			return true;
		}
		default:
			machine_.self = thread_.self;
			machine_.pause = 0;
			machine_.again = thread_.again != 0;
			machine_.ofRun = thread_.run;
			machine_.runsFor = thread_.who;
			machine_.starts.clear();
			thread_.again = 0;
			const bool yet = machine_.run(state_, script_, c) == Machine::Done::NotYet;
			for (const Machine::Start &one : machine_.starts) {
				startFor(one);
			}
			if (yet) {
				thread_.at = here;
				thread_.again = 1;
				return false;
			}
			thread_.wait = std::min(machine_.pause, kLongestWait);
			return thread_.wait == 0;
		}
	}

	// From an If or ElseIf that did not hold to the first arm that does, or the end.
	void arm(std::uint32_t from) {
		for (std::uint32_t at = block_.commands[from].next;; at = block_.commands[at].next) {
			const Command &c = block_.commands[at];
			if (c.is(Op::EndIf) || c.is(Op::Else) || holds(c)) {
				thread_.at = at + 1;
				return;
			}
		}
	}

	// Left to right without precedence; two without a join are joined by and.
	bool holds(const Command &c) {
		std::size_t at = 0;
		return group(c.conditions, at, 0);
	}

	bool group(const std::vector<Command> &conditions, std::size_t &at, int depth) {
		constexpr std::uint32_t kNot = 1, kAnd = 2, kOr = 3, kOpen = 4, kClose = 5;
		bool value = true, orNext = false, notNext = false;
		while (at < conditions.size()) {
			const Command &c = conditions[at++];
			bool one = false;
			if (c.is(Op::Expression)) {
				const std::uint32_t kind = operand(c, 0).value_or(0);
				if (kind == kClose) {
					return value;
				}
				if (kind == kNot) {
					notNext = !notNext;
					continue;
				}
				if (kind == kAnd || kind == kOr) {
					orNext = kind == kOr;
					continue;
				}
				if (kind != kOpen || depth > 16) {
					++state_.problems;
					return false;
				}
				one = group(conditions, at, depth + 1);
			} else if (c.is(Op::Valve)) {
				one = compare(c);
			} else if (c.is(Op::Random)) {
				one = next(state_.random) < static_cast<double>(std::bit_cast<float>(operand(c, 0).value_or(0)));
			} else {
				one = machine_.test(state_, script_, c);
			}
			one = one != notNext;
			value = orNext ? value || one : value && one;
			orNext = notNext = false;
		}
		return value;
	}

	struct Valve {
		std::uint32_t name, value, how;
	};

	std::optional<Valve> valve(const Command &c) {
		constexpr std::uint32_t kNumber = 2, kOwn = 3, kVariable = 0x1A;
		auto name = symbol(script_, operand(c, 0));
		const auto second = operand(c, 1), kind = operand(c, 2);
		const std::uint32_t source = kind.value_or(0) >> 8 & 0xFF;
		if (source == kOwn) {
			// Of what the script runs for, whatever is named.
			name = thread_.self != 0 ? std::optional(thread_.self) : std::nullopt;
		}
		const auto other = source == kVariable ? symbol(script_, second) : std::nullopt;
		if (!name || !kind || (source != kNumber && source != kOwn && !other)) {
			++state_.problems;
			return std::nullopt;
		}
		return Valve{*name, (other ? state_.variable(*other) : *second) & kValue, *kind & 0xFF};
	}

	bool compare(const Command &c) {
		const auto v = valve(c);
		if (!v) {
			return false;
		}
		const std::uint32_t now = state_.variable(v->name);
		switch (v->how) {
		case 1: return now != v->value;
		case 2: return now == v->value;
		case 3: return now > v->value;
		case 4: return now < v->value;
		case 5: return now >= v->value;
		case 6: return now <= v->value;
		case 8: return (now & v->value) != 0;
		default: ++state_.problems; return false;
		}
	}

	void change(const Command &c) {
		const auto v = valve(c);
		if (!v) {
			return;
		}
		const std::uint32_t now = state_.variable(v->name);
		switch (v->how) {
		case 0xB: state_.set(v->name, v->value); break;
		case 0xC: state_.set(v->name, now + v->value); break;
		case 0xD: state_.set(v->name, now > v->value ? now - v->value : 0); break;
		case 0xE: state_.set(v->name, now * v->value); break;
		case 0xF: state_.set(v->name, now | v->value); break;
		default: ++state_.problems; break;
		}
	}

	bool wait(const Command &c) {
		constexpr std::uint32_t kSeconds = 9, kSecondsToo = 0xA, kFrames = 0x10, kRandom = 0x29;
		const std::uint32_t kind = operand(c, 0).value_or(0);
		const auto seconds = [&](std::size_t i) { return std::bit_cast<float>(operand(c, i).value_or(0)); };
		if (kind == kSeconds || kind == kSecondsToo) {
			thread_.wait = stepsOf(seconds(1));
		} else if (kind == kFrames) {
			thread_.wait = std::min(operand(c, 1).value_or(0), kLongestWait);
		} else if (kind == kRandom) {
			thread_.wait = stepsOf(seconds(2) + static_cast<float>(next(state_.random)) * seconds(3));
		} else {
			++state_.problems;
		}
		return thread_.wait == 0;
	}

	// One that runs for the same goes on as it was.
	void startFor(const Machine::Start &start) {
		const auto number = find(start.name);
		const auto same = [&](const Thread &one) { return number && one.script == *number && one.who == start.who && one.run != 0; };
		if (!number || std::ranges::any_of(state_.threads, same) || std::ranges::any_of(pending_, same) || std::ranges::any_of(called, same)) {
			state_.problems += number ? 0u : 1u;
			return;
		}
		const std::uint32_t run = ++state_.runs;
		const auto &blocks = runner_.program_.scripts[*number].blocks;
		for (std::uint32_t i = 0; i < blocks.size(); ++i) {
			if (blocks[i].starts) {
				called.push_back({*number, i, 0, 0, 0, run, 0, 0, start.who});
			}
		}
	}

	bool call(const Command &c) {
		constexpr std::uint32_t kWaits = 0x200;
		const std::uint32_t word = operand(c, 0).value_or(0);
		const auto name = symbol(script_, word >> 24);
		if (name && state_.invalid.contains(*name)) {
			return true;
		}
		const auto number = name ? find(*name) : std::nullopt;
		if (!number || runner_.program_.scripts[*number].blocks.empty()) {
			++state_.problems;
			return true;
		}
		// One that runs goes on as it was, and nobody waits for it.
		const auto same = [&](const Thread &one) { return one.script == *number && one.run != 0; };
		const bool runs = std::ranges::any_of(state_.threads, same) && !std::ranges::contains(stopped, *number);
		if (runs || std::ranges::any_of(pending_, same) || std::ranges::any_of(called, same)) {
			return true;
		}
		const std::uint32_t run = ++state_.runs;
		const auto &blocks = runner_.program_.scripts[*number].blocks;
		bool any = false;
		for (std::uint32_t i = 0; i < blocks.size(); ++i) {
			if (blocks[i].starts) {
				called.push_back({*number, i, 0, 0, 0, run, 0});
				any = true;
			}
		}
		if (any && (word & kWaits) != 0) {
			thread_.waitsFor = run;
			return false;
		}
		return true;
	}

	std::optional<std::uint32_t> find(std::uint32_t name) const {
		const auto &scripts = runner_.program_.scripts;
		// Files of scenes have the same names for other things, as only one is there at a time. They mean their own.
		const auto own = script_.scenes == 0 ? scripts.end() : std::ranges::find_if(scripts, [&](const Script &one) { return one.name == name && one.scenes == script_.scenes; });
		const auto found = own != scripts.end() ? own : std::ranges::find(scripts, name, &Script::name);
		return found == scripts.end() ? std::nullopt : std::optional(static_cast<std::uint32_t>(found - scripts.begin()));
	}

	const Runner &runner_;
	State &state_;
	Machine &machine_;
	Thread &thread_;
	const std::vector<Thread> &pending_;
	const Script &script_;
	const Block &block_;
};

void Runner::begin(State &state, std::uint32_t script, std::uint32_t self, std::uint32_t who) const {
	if (std::ranges::contains(state.threads, script, &Thread::script)) {
		return;
	}
	const std::uint32_t run = ++state.runs;
	const auto &blocks = program_.scripts[script].blocks;
	for (std::uint32_t i = 0; i < blocks.size(); ++i) {
		if (!blocks[i].starts) {
			continue;
		}
		if (state.threads.size() >= kMostThreads) {
			++state.problems;
			break;
		}
		state.threads.push_back({script, i, 0, 0, 0, run, self, 0, who});
	}
}

void Runner::load(State &state) const {
	for (std::uint32_t i = 0; i < program_.scripts.size(); ++i) {
		if (program_.scripts[i].starts) {
			begin(state, i, 0, 0);
		}
	}
}

bool Runner::start(State &state, std::uint32_t name, std::uint32_t self, std::uint32_t who) const {
	const auto found = std::ranges::find(program_.scripts, name, &Script::name);
	if (found == program_.scripts.end()) {
		return false;
	}
	begin(state, static_cast<std::uint32_t>(found - program_.scripts.begin()), self, who);
	return true;
}

void Runner::stop(State &state, std::uint32_t name) const {
	std::erase_if(state.threads, [&](const Thread &one) { return program_.scripts[one.script].name == name; });
}

bool Runner::finish(State &state, const std::vector<std::uint32_t> &scripts, std::uint32_t name) const {
	const auto running = std::ranges::find_if(state.threads, [&](const Thread &one) { return program_.scripts[one.script].name == name; });
	const auto of = running == state.threads.end() ? Thread{} : *running;
	std::erase_if(state.threads, [&](const Thread &one) { return std::ranges::contains(scripts, one.script) || (of.run != 0 && one.run == of.run); });
	if (of.run == 0) {
		return false;
	}
	const auto &blocks = program_.scripts[of.script].blocks;
	for (auto i = static_cast<std::uint32_t>(blocks.size()); i-- > 0;) {
		if (!blocks[i].starts) {
			state.threads.push_back({of.script, i, 0, 0, 0, of.run, of.self, 0, of.who});
			return true;
		}
	}
	return false;
}

void Runner::step(State &state, Machine &machine) const {
	// Blocks that start meanwhile come to the end of the list, and run in this step too; scripts that are called start in the next.
	std::vector<bool> ended;
	std::vector<Thread> called;
	for (std::size_t i = 0; i < state.threads.size(); ++i) {
		ended.resize(state.threads.size());
		if (ended[i]) {
			continue;
		}
		Thread thread = state.threads[i];
		Step one(*this, state, machine, thread, called);
		ended[i] = !one.run();
		state.threads[i] = thread;
		if (ended[i]) {
			// For those that wait for it: they go on in this step.
			state.threads[i].run = 0;
		}
		for (std::size_t k = 0; k < state.threads.size(); ++k) {
			const Thread &other = state.threads[k];
			const bool mine = k != i && other.run == thread.run && (one.stopsRun || std::ranges::contains(one.stoppedBlocks, other.block));
			if (k != i && (mine || std::ranges::contains(one.stopped, other.script))) {
				ended[k] = true;
				state.threads[k].run = 0;
			}
		}
		for (const Thread &more : one.started) {
			if (state.threads.size() >= kMostThreads) {
				++state.problems;
				break;
			}
			state.threads.push_back(more);
		}
		// One that was stopped after it was called does not come, as it would not if it ran.
		std::erase_if(called, [&](const Thread &other) { return std::ranges::contains(one.stopped, other.script); });
		for (const Thread &more : one.called) {
			if (called.size() >= kMostThreads) {
				++state.problems;
				break;
			}
			called.push_back(more);
		}
	}
	ended.resize(state.threads.size());
	std::size_t k = 0;
	std::erase_if(state.threads, [&](const Thread &) { return ended[k++]; });
	// They come before those that run already, so that one that ends at once does not keep who waits for it, docs/re/ui-scripts.md.
	if (called.size() > kMostThreads - state.threads.size()) {
		++state.problems;
		called.resize(kMostThreads - state.threads.size());
	}
	state.threads.insert(state.threads.begin(), called.begin(), called.end());
}

namespace {

void put(std::vector<std::byte> &out, std::uint64_t value, std::size_t size) {
	for (std::size_t i = 0; i < size; ++i) {
		out.push_back(static_cast<std::byte>(value >> (8 * i)));
	}
}

}  // namespace

std::vector<std::byte> write(const State &state) {
	std::vector<std::byte> out;
	put(out, state.runs, 4);
	put(out, state.random, 8);
	put(out, state.problems, 4);
	put(out, state.variables.size(), 4);
	for (const auto &[name, value] : state.variables) {
		put(out, name, 4);
		put(out, value, 4);
	}
	put(out, state.invalid.size(), 4);
	for (const std::uint32_t name : state.invalid) {
		put(out, name, 4);
	}
	put(out, state.threads.size(), 4);
	for (const Thread &one : state.threads) {
		for (const std::uint32_t value : {one.script, one.block, one.at, one.wait, one.waitsFor, one.run, one.self, one.again, one.who}) {
			put(out, value, 4);
		}
	}
	return out;
}

std::expected<State, std::string> read(std::span<const std::byte> bytes) {
	std::size_t at = 0;
	bool good = true;
	const auto number = [&](std::size_t size) {
		std::uint64_t value = 0;
		good = good && bytes.size() - at >= size;
		for (std::size_t i = 0; good && i < size; ++i) {
			value |= std::to_integer<std::uint64_t>(bytes[at++]) << (8 * i);
		}
		return value;
	};
	const auto word = [&] { return static_cast<std::uint32_t>(number(4)); };
	State state;
	state.runs = word();
	state.random = number(8);
	state.problems = word();
	const std::uint32_t variables = word();
	good = good && state.random != 0 && variables <= kMostVariables;
	for (std::uint32_t i = 0; good && i < variables; ++i) {
		const std::uint32_t name = word(), value = word();
		good = good && value <= kValue && (state.variables.empty() || state.variables.rbegin()->first < name);
		state.variables.emplace(name, value);
	}
	const std::uint32_t invalid = word();
	good = good && invalid <= kMostVariables;
	for (std::uint32_t i = 0; good && i < invalid; ++i) {
		const std::uint32_t name = word();
		good = good && (state.invalid.empty() || *state.invalid.rbegin() < name);
		state.invalid.insert(name);
	}
	const std::uint32_t threads = word();
	good = good && threads <= kMostThreads;
	for (std::uint32_t i = 0; good && i < threads; ++i) {
		Thread one;
		for (std::uint32_t *value : {&one.script, &one.block, &one.at, &one.wait, &one.waitsFor, &one.run, &one.self, &one.again, &one.who}) {
			*value = word();
		}
		good = good && one.wait <= kLongestWait && one.run != 0 && one.run <= state.runs && one.waitsFor <= state.runs && one.waitsFor != one.run && one.again <= 1;
		state.threads.push_back(one);
	}
	if (!good || at != bytes.size()) {
		return std::unexpected("damaged");
	}
	return state;
}

bool Runner::fits(const State &state) const {
	return std::ranges::all_of(state.threads, [&](const Thread &one) {
		return one.script < program_.scripts.size() && one.block < program_.scripts[one.script].blocks.size() && one.at <= program_.scripts[one.script].blocks[one.block].commands.size();
	});
}

std::vector<std::byte> Runner::save(const State &state) const {
	std::vector<std::byte> out;
	put(out, kMagic, 4);
	put(out, kVersion, 4);
	put(out, program_.scripts.size(), 4);
	const std::vector<std::byte> all = write(state);
	out.insert(out.end(), all.begin(), all.end());
	return out;
}

std::expected<State, std::string> Runner::load(std::span<const std::byte> bytes) const {
	constexpr std::size_t kHeader = 12;
	const auto word = [&](std::size_t at) { return bytes.size() >= at + 4 ? formats::le32(bytes, at) : 0; };
	if (word(0) != kMagic) {
		return std::unexpected("not saved scripts");
	}
	if (word(4) != kVersion) {
		return std::unexpected("saved by version " + std::to_string(word(4)) + ", this is " + std::to_string(kVersion));
	}
	if (bytes.size() < kHeader || word(8) != program_.scripts.size()) {
		return std::unexpected("of other scripts");
	}
	auto state = read(bytes.subspan(kHeader));
	if (state && !fits(*state)) {
		return std::unexpected("damaged");
	}
	return state;
}

}  // namespace socom::script
