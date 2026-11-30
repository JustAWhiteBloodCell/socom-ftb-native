#include "sim/story.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "formats/names.h"
#include "sim/rules.h"

namespace socom::sim {

namespace {

namespace command = formats::command;
using formats::Mission;
using formats::Script;
using Words = std::span<const std::uint32_t>;

constexpr std::uint32_t kValues = 0xFFFFFF;  // a variable has 24 bits
// Kinds of tasks.
constexpr std::uint32_t kScriptTask = 0, kTake = 2, kRestrain = 3, kKill = 11, kBeThere = 12;
constexpr std::size_t kMostCommands = 2000;  // of a block in a step, if it never waits

// The next of a random sequence that is part of the state.
std::uint64_t random(State &state) {
	state.random += 0x9E3779B97F4A7C15;
	std::uint64_t z = state.random;
	z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9;
	z = (z ^ z >> 27) * 0x94D049BB133111EB;
	return z ^ z >> 31;
}

float share(State &state) { return static_cast<float>(random(state) >> 40) / static_cast<float>(1 << 24); }

// Parameters of characters that are known.
enum Parameter : std::uint32_t { kHealth = 2, kAsleep = 5 };
enum Operation : std::uint32_t { kNotEqual = 1, kEqual, kMore, kLess, kAtLeast, kAtMost, kShares = 8, kSet = 0xB, kAdd, kSubtract, kMultiply, kOr };

template <typename T>
std::optional<bool> compared(std::uint32_t operation, T a, T b) {
	switch (operation) {
	case kNotEqual: return a != b;
	case kEqual: return a == b;
	case kMore: return a > b;
	case kLess: return a < b;
	case kAtLeast: return a >= b;
	case kAtMost: return a <= b;
	default: return std::nullopt;
	}
}

class Runner {
public:
	Runner(const Story &story, State &state, Skipped &skipped) : story_(&story), state_(&state), skipped_(&skipped) {}

	void run() {
		for (std::size_t i = 0; i < story_->scripts.size(); ++i) {
			const Script &script = story_->scripts[i];
			for (std::size_t k = 0; k < script.blocks.size() && state_->scripts[i].running; ++k) {
				if (state_->scripts[i].blocks[k].status == ScriptState::Status::Running) {
					run(i, k);
				}
			}
			const auto running = [](const ScriptState::Block &block) { return block.status == ScriptState::Status::Running; };
			if (state_->scripts[i].running && std::ranges::none_of(state_->scripts[i].blocks, running)) {
				state_->scripts[i].running = false;
			}
		}
		// What was called starts in the next step.
		for (const std::size_t i : called_) {
			start(story_->scripts[i], state_->scripts[i]);
		}
		called_.clear();
	}

private:
	// What a script does now, until it waits or ends.
	void run(std::size_t script, std::size_t block) {
		const Script &from = story_->scripts[script];
		const Words words = from.blocks[block].words;
		self_ = state_->scripts[script].self;
		ScriptState::Block &at = state_->scripts[script].blocks[block];
		if (at.waiting) {
			at.waited = std::min(at.waited + rules::kStep, kLongest);
		}
		for (std::size_t i = 0; i < kMostCommands; ++i) {
			if (at.position >= words.size()) {
				at.status = ScriptState::Status::Done;
				return;
			}
			const std::uint32_t number = command::number(words[at.position]);
			const std::size_t length = command::length(words[at.position]);
			const Words operands = words.subspan(at.position + 1, length - 1);
			if (number == command::kWait || number == command::kWaitUntil) {
				if (!passed(from, at, number, operands)) {
					return;
				}
				at.waiting = false;
				at.waited = 0;
				at.position += static_cast<std::uint32_t>(length);
				continue;
			}
			if (number == command::kCallScript && !called(script, from, at, operands)) {
				return;
			}
			switch (number) {
			case command::kIf:
				at.position = static_cast<std::uint32_t>(arm(from, words, at.position));
				break;
			case command::kElseIf:
			case command::kElse:
				// The end of an arm that was taken.
				at.position = static_cast<std::uint32_t>(closing(words, at.position));
				break;
			case command::kWhile:
				// Without a condition it is for ever.
				at.position = static_cast<std::uint32_t>(holds(from, operands.subspan(1)) ? at.position + length : after(words, closing(words, at.position)));
				break;
			case command::kEndWhile:
				at.position = static_cast<std::uint32_t>(opening(words, at.position));
				return;  // once in a step, as in the game
			case command::kLoop: {
				// At the end of a block. Others than for ever are not known.
				constexpr std::uint32_t kForEver = 0xFFFFFFFF;
				if (operands.size() < 2 || operands[1] != kForEver) {
					++(*skipped_)[number];
					at.position += static_cast<std::uint32_t>(length);
					break;
				}
				at.position = 0;
				return;  // once in a step
			}
			case command::kBreak:
				at.position = static_cast<std::uint32_t>(left(words, at.position));
				break;
			default:
				act(script, number, operands);
				if (!state_->scripts[script].running) {
					return;  // it has stopped itself
				}
				at.position += static_cast<std::uint32_t>(length);
			}
		}
	}

	// Calls a script, and says whether to go on at once or later.
	bool called(std::size_t script, const Script &from, ScriptState::Block &at, Words operands) {
		constexpr std::uint32_t kWaits = 0x200;
		const std::uint32_t word = operands.empty() ? 0xFFFFFFFF : operands[0];
		const auto found = word >> 24 < from.symbols.size() ? std::ranges::find(story_->scripts, from.symbols[word >> 24], &Script::name) : story_->scripts.end();
		if (found == story_->scripts.end()) {
			++(*skipped_)[command::kCallScript];
			return true;
		}
		const auto number = static_cast<std::size_t>(found - story_->scripts.begin());
		if (!at.waiting) {
			called_.push_back(number);
			// One that calls itself would wait for itself.
			at.waiting = (word & kWaits) != 0 && number != script && !state_->scripts[number].invalid;
			return !at.waiting;
		}
		at.waiting = state_->scripts[number].running;
		return !at.waiting;
	}

	bool passed(const Script &script, ScriptState::Block &at, std::uint32_t number, Words operands) {
		const auto operand = [&](std::size_t i) { return i < operands.size() ? operands[i] : 0; };
		const auto seconds = [&](std::size_t i) { return std::bit_cast<float>(operand(i)); };
		const bool first = !at.waiting;
		at.waiting = true;
		if (number == command::kWaitUntil) {
			return holds(script, operands.subspan(2));
		}
		constexpr std::uint32_t kSeconds = 0x09, kSecondsToo = 0x0A, kFrames = 0x10, kAbout = 0x29;
		constexpr float kNear = 1e-4f;  // steps do not add up exactly
		if (first) {
			switch (operand(0)) {
			case kSeconds:
			case kSecondsToo: at.length = seconds(1); break;
			case kFrames: at.length = static_cast<float>(operand(1)) * rules::kStep; break;
			case kAbout: at.length = seconds(2) + seconds(3) * share(*state_); break;
			default:
				++(*skipped_)[number];
				at.length = 0;
			}
			if (!(at.length >= 0 && at.length < kLongest)) {
				at.length = kLongest;
			}
			at.waited = 0;
		}
		return at.waited + kNear >= at.length;
	}

	// The end of what is opened at a place, or of the arm that begins there: the place of the next command on its level that ends it.
	static std::size_t next(Words words, std::size_t at, bool arms) {
		std::size_t depth = 0;
		for (at += command::length(words[at]); at < words.size(); at += command::length(words[at])) {
			const std::uint32_t number = command::number(words[at]);
			if (number == command::kIf || number == command::kWhile) {
				++depth;
			} else if (number == command::kEndIf || number == command::kEndWhile) {
				if (depth == 0) {
					return at;
				}
				--depth;
			} else if (arms && depth == 0 && (number == command::kElseIf || number == command::kElse)) {
				return at;
			}
		}
		return words.size();
	}

	static std::size_t after(Words words, std::size_t at) { return at < words.size() ? at + command::length(words[at]) : at; }
	static std::size_t closing(Words words, std::size_t at) { return next(words, at, false); }

	// Where to go on in the arm of an IF that holds, or after it.
	std::size_t arm(const Script &script, Words words, std::size_t at) {
		while (at < words.size()) {
			const std::uint32_t number = command::number(words[at]);
			const std::size_t length = command::length(words[at]);
			if (number == command::kElse || number == command::kEndIf || holds(script, words.subspan(at + 2, length - 2))) {
				return at + length;
			}
			at = next(words, at, true);
		}
		return at;
	}

	// The WHILE that an END_WHILE belongs to, and what comes after the loop that a place is in.
	static std::size_t opening(Words words, std::size_t end) {
		std::vector<std::size_t> loops;
		for (std::size_t at = 0; at < end; at += command::length(words[at])) {
			const std::uint32_t number = command::number(words[at]);
			if (number == command::kWhile) {
				loops.push_back(at);
			} else if (number == command::kEndWhile) {
				loops.pop_back();
			}
		}
		return loops.empty() ? words.size() : loops.back();
	}
	static std::size_t left(Words words, std::size_t from) {
		const std::size_t begin = opening(words, from);
		if (begin >= words.size()) {
			return words.size();
		}
		return after(words, closing(words, begin));
	}

	// Conditions, from left to right.
	bool holds(const Script &script, Words words) {
		std::size_t at = 0;
		return words.empty() || joined(script, words, at, 0);
	}

	bool joined(const Script &script, Words words, std::size_t &at, int depth) {
		constexpr std::uint32_t kNot = 1, kAnd = 2, kOr = 3, kOpen = 4, kClose = 5;
		constexpr int kDeepest = 32;
		bool result = true, no = false, any = false;
		std::uint32_t join = kAnd;
		while (at < words.size()) {
			const std::uint32_t number = command::number(words[at]);
			const std::size_t length = command::length(words[at]);
			const Words operands = words.subspan(at + 1, length - 1);
			at += length;
			bool one = false;
			if (number == command::kExpression) {
				const std::uint32_t kind = operands.empty() ? 0 : operands[0];
				if (kind == kClose) {
					break;
				}
				if (kind == kNot) {
					no = !no;
					continue;
				}
				if (kind != kOpen || depth == kDeepest) {
					join = kind;
					continue;
				}
				one = joined(script, words, at, depth + 1);
			} else {
				one = condition(script, number, operands);
			}
			one = one != no;
			result = !any ? one : join == kOr ? result || one : result && one;
			any = true;
			no = false;
			join = kAnd;
		}
		return result;
	}

	bool condition(const Script &script, std::uint32_t number, Words operands) {
		const auto operand = [&](std::size_t i) { return i < operands.size() ? operands[i] : 0; };
		switch (number) {
		case command::kRandom: return share(*state_) < std::bit_cast<float>(operand(0));
		case command::kVariable: {
			const bool own = (operand(2) >> 8 & 0xFF) == kOwn;
			const auto with = own ? std::optional(operand(1)) : other(script, operand(1), operand(2));
			if (own && self_ == 0) {
				break;
			}
			const std::uint32_t mine = own ? value(*state_, self_) : variable(script, operand(0)), operation = operand(2) & 0xFF;
			if (!with) {
				break;
			}
			if (operation == kShares) {
				return (mine & *with) != 0;
			}
			if (const auto known = compared(operation, mine, *with)) {
				return *known;
			}
			break;
		}
		case command::kParameter: {
			const auto who = target(script, operand(3), operand(4));
			const std::uint32_t operation = operand(1) >> 16, parameter = operand(1) & 0xFFFF;
			std::optional<bool> known;
			if (parameter == kHealth) {
				known = compared(operation, who ? health(*who) : 0, std::bit_cast<float>(operand(2)));
			} else if (parameter == kAsleep) {
				known = compared(operation, who && asleep(*who) ? 1u : 0u, operand(2));
			}
			if (known) {
				return who && *known;
			}
			break;
		}
		case command::kInRegion: {
			const auto who = target(script, operand(5), operand(6));
			return who && inRegion(*story_, operand(3), position(*who));
		}
		case command::kInState: {
			constexpr std::uint32_t kRestrained = 0x16;
			const auto who = target(script, operand(2), operand(3));
			if (operand(1) == kRestrained) {
				return who && *who != 0 && state_->people[*who - 1].restrained;
			}
			break;
		}
		default: break;
		}
		// Not known: not true.
		++(*skipped_)[number];
		return false;
	}

	void act(std::size_t script, std::uint32_t number, Words operands) {
		const auto operand = [&](std::size_t i) { return i < operands.size() ? operands[i] : 0; };
		const Script &from = story_->scripts[script];
		switch (number) {
		case command::kEndIf:
		case command::kCallScript:
		case command::kDebug: return;
		case command::kVariable: {
			if ((operand(2) >> 8 & 0xFF) == kOwn) {
				const std::uint32_t self = state_->scripts[script].self;
				if (self == 0 || (operand(2) & 0xFF) != kSet) {
					break;
				}
				state_->variables[self] = operand(1) & kValues;
				return;
			}
			const auto with = other(from, operand(1), operand(2));
			if (!with || operand(0) >= from.symbols.size()) {
				break;
			}
			std::uint32_t &mine = state_->variables[from.symbols[operand(0)]];
			switch (operand(2) & 0xFF) {
			case kSet: mine = *with & kValues; return;
			case kAdd: mine = (mine + *with) & kValues; return;
			case kSubtract: mine = mine > *with ? mine - *with : 0; return;
			case kMultiply: mine = static_cast<std::uint32_t>((std::uint64_t{mine} * *with) & kValues); return;
			case kOr: mine |= *with & kValues; return;
			default: break;
			}
			break;
		}
		case command::kStopScript:
		case command::kInvalidate: {
			if (operand(0) >= from.symbols.size()) {
				break;
			}
			bool found = false;
			for (std::size_t i = 0; i < story_->scripts.size(); ++i) {
				if (story_->scripts[i].name == from.symbols[operand(0)]) {
					found = true;
					if (number == command::kStopScript) {
						state_->scripts[i].running = false;
					} else {
						state_->scripts[i].invalid = true;
					}
				}
			}
			if (found) {
				return;
			}
			break;
		}
		case command::kCallBlock: {
			bool found = false;
			for (std::size_t i = 0; i < from.blocks.size(); ++i) {
				ScriptState::Block &block = state_->scripts[script].blocks[i];
				if (from.blocks[i].symbol == operand(0)) {
					found = true;
					if (block.status != ScriptState::Status::Running) {
						block = {ScriptState::Status::Running, 0, false, 0, 0};
					}
				}
			}
			if (found) {
				return;
			}
			break;
		}
		case command::kParameter: {
			const auto who = target(from, operand(3), operand(4));
			const std::uint32_t operation = operand(1) >> 16, parameter = operand(1) & 0xFFFF;
			if (operation != kSet || (parameter != kHealth && parameter != kAsleep)) {
				break;
			}
			if (who && parameter == kHealth) {
				const float health = std::bit_cast<float>(operand(2));
				(*who == 0 ? state_->player.health : state_->people[*who - 1].health) = health >= 0 && health <= kMostHealth ? health : 0;
			} else if (who && *who != 0) {
				state_->people[*who - 1].asleep = operand(2) != 0;
			}
			return;
		}
		default: break;
		}
		++(*skipped_)[number];
	}

public:
	// Starts the first script of a name, unless it runs.
	bool call(std::uint32_t name, std::uint32_t self) {
		const auto found = std::ranges::find(story_->scripts, name, &Script::name);
		if (found == story_->scripts.end()) {
			return false;
		}
		start(*found, state_->scripts[static_cast<std::size_t>(found - story_->scripts.begin())], self);
		return true;
	}

	static void start(const Script &script, ScriptState &state, std::uint32_t self = 0) {
		if (state.running || state.invalid) {
			return;
		}
		state.running = true;
		state.self = self;
		state.blocks.assign(script.blocks.size(), {});
		for (std::size_t i = 0; i < script.blocks.size(); ++i) {
			state.blocks[i].status = script.blocks[i].called ? ScriptState::Status::Waiting : ScriptState::Status::Running;
		}
	}

private:
	std::uint32_t variable(const Script &script, std::uint32_t symbol) const { return symbol < script.symbols.size() ? value(*state_, script.symbols[symbol]) : 0; }

	// The second operand of a variable's command: a number, or another variable.
	std::optional<std::uint32_t> other(const Script &script, std::uint32_t word, std::uint32_t kind) const {
		constexpr std::uint32_t kNumber = 2, kOther = 0x1A;
		switch (kind >> 8 & 0xFF) {
		case kNumber: return word;
		case kOther: return variable(script, word);
		default: return std::nullopt;
		}
	}

	// Whom a command names: 0 is the player, and the people come after.
	std::optional<std::size_t> target(const Script &script, std::uint32_t word, std::uint32_t index) const {
		constexpr std::uint32_t kByName = 1, kByIndex = 2, kPlayer = 0x98197A65;  // of "player"
		const std::uint32_t kind = word & 0xFFFF, symbol = word >> 16;
		if (kind == kByIndex) {
			return index <= state_->people.size() ? std::optional<std::size_t>(index) : std::nullopt;
		}
		if (kind != kByName || symbol >= script.symbols.size()) {
			return std::nullopt;
		}
		const std::uint32_t name = script.symbols[symbol];
		if (name == kPlayer) {
			return 0;
		}
		const auto found = std::ranges::find(state_->people, name, &Person::name);
		return found == state_->people.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - state_->people.begin()) + 1);
	}

	float health(std::size_t who) const { return who == 0 ? state_->player.health : state_->people[who - 1].health; }
	bool asleep(std::size_t who) const { return who != 0 && state_->people[who - 1].asleep; }
	const Vector &position(std::size_t who) const { return who == 0 ? state_->player.position : state_->people[who - 1].position; }

	static constexpr std::uint32_t kOwn = 3;  // the variable a script is for, rather than one by its name
	std::uint32_t self_ = 0;                  // of the script that runs now
	std::vector<std::size_t> called_;         // in this step
	const Story *story_;
	State *state_;
	Skipped *skipped_;
};

// Whether a task of killing means someone.
bool meant(const Story &story, const Mission::Task &task, const Person &person) {
	return std::ranges::any_of(task.areas, [&](std::size_t area) { return std::ranges::contains(story.mission.areas[area].groups, person.group); });
}

// Whether a task that has a variable is done, as far as there is something to do it with.
bool doneNow(const Story &story, const State &state, const Mission::Task &task) {
	switch (task.kind) {
	case kTake:
	case kRestrain: return std::ranges::any_of(state.people, [&](const Person &person) { return person.group == task.group && person.restrained; });
	case kKill:
		return std::ranges::all_of(state.people, [&](const Person &person) { return person.health <= 0 || !meant(story, task, person); });
	case kBeThere: return std::ranges::any_of(task.regions, [&](std::uint32_t region) { return inRegion(story, region, state.player.position); });
	default: return false;
	}
}

bool deadNow(const State &state, const Mission::Task &task) {
	return (task.kind == kTake || task.kind == kRestrain) && std::ranges::any_of(state.people, [&](const Person &person) { return person.group == task.group && person.health <= 0; });
}

// What has come of an objective.
void judge(const Story &story, State &state, Runner &runner, const Mission::Objective &objective) {
	std::uint32_t &mine = state.variables[objective.variable];
	if (mine != 0) {
		return;
	}
	const bool active = value(state, objective.active) != 0;
	bool failed = false, done = true, any = false, some = false;
	for (const std::vector<std::size_t> &set : objective.sets) {
		for (const std::size_t number : set) {
			const Mission::Task &task = story.mission.tasks[number];
			const auto found = state.variables.find(task.variable);
			if (found == state.variables.end()) {
				continue;  // not in this run
			}
			// A place counts only when one is asked to be there.
			if (found->second == 0 && deadNow(state, task)) {
				found->second = 2;
				(void)runner.call(task.then, task.variable);
			} else if (found->second == 0 && (active || task.kind != kBeThere) && doneNow(story, state, task)) {
				found->second = 1;
				(void)runner.call(task.then, task.variable);
			}
			any = true;
			done = done && found->second == 1;
			some = some || (found->second == 1 && task.kind == kRestrain);
			failed = failed || found->second == 2;
		}
	}
	if (!active) {
		// Whom one has found, one is to find all of.
		if (some) {
			state.variables[objective.active] = 1;
		}
		return;
	}
	if (failed || (done && any)) {
		mine = failed ? 2 : 1;
		(void)runner.call(objective.then, objective.variable);
	}
}

}  // namespace

std::uint32_t value(const State &state, std::uint32_t variable) {
	const auto found = state.variables.find(variable);
	return found == state.variables.end() ? 0 : found->second;
}

const formats::Regions::Region *regionOf(const Story &story, std::uint32_t number) {
	const auto found = std::ranges::find(story.regions.regions, number, &formats::Regions::Region::number);
	return found == story.regions.regions.end() ? nullptr : &*found;
}

bool inRegion(const Story &story, std::uint32_t number, const Vector &position) {
	const formats::Regions::Region *region = regionOf(story, number);
	if (region == nullptr || region->map >= story.regions.maps.size()) {
		return false;
	}
	const formats::Regions::Map &map = story.regions.maps[region->map];
	if (position[1] < map.low[1] - rules::kMapEdge || position[1] > map.high[1] + rules::kMapEdge) {
		return false;
	}
	const auto within = [&](std::size_t axis, std::size_t i) {
		const float cell = std::floor((position[axis] - map.low[axis]) / formats::Regions::kCell) - static_cast<float>(region->first[i]);
		return cell >= 0 && cell < static_cast<float>(region->across[i]);
	};
	return within(0, 0) && within(2, 1);
}

void begin(const Story &story, State &state) {
	state.variables.clear();
	for (const auto &[name, start] : story.variables) {
		state.variables[name] = start;
	}
	for (Person &person : state.people) {
		person.group = kNoGroup;
		for (std::size_t i = 0; i < story.mission.groups.size() && person.group == kNoGroup; ++i) {
			for (int number = 0; number < kMostOfGroup; ++number) {
				if (formats::nameHash(story.mission.groups[i].name + "_Dyn_" + std::to_string(number)) == person.name) {
					person.group = static_cast<std::uint32_t>(i);
				}
			}
		}
	}
	// What is not there in this run has no variable.
	for (const Mission::Task &task : story.mission.tasks) {
		const bool there = task.kind == kTake || task.kind == kRestrain ? std::ranges::contains(state.people, task.group, &Person::group)
						   : task.kind == kKill ? std::ranges::any_of(state.people, [&](const Person &person) { return meant(story, task, person); }) : true;
		if (there) {
			state.variables.emplace(task.variable, 0);
		}
	}
	for (const Mission::Objective &objective : story.mission.objectives) {
		state.variables.emplace(objective.variable, 0);
		std::uint32_t &active = state.variables[objective.active];
		active = objective.fromStart ? 1 : active;
	}
	// As the game has them in every mission, whatever was done before.
	for (const std::uint32_t name : {0x17C97491u, 0x3925310Eu, 0x94FB1CEDu}) {
		state.variables[name] = 1;
	}
	state.scripts.assign(story.scripts.size(), {});
	for (std::size_t i = 0; i < story.scripts.size(); ++i) {
		state.scripts[i].blocks.assign(story.scripts[i].blocks.size(), {});
		// Those of tasks run too.
		const auto task = std::ranges::find_if(story.mission.tasks, [&](const Mission::Task &one) { return one.kind == kScriptTask && one.script == story.scripts[i].name; });
		if (story.scripts[i].automatic || task != story.mission.tasks.end()) {
			Runner::start(story.scripts[i], state.scripts[i], task != story.mission.tasks.end() ? task->variable : 0);
		}
	}
	state.done = 0;
}

bool fits(const Story &story, const State &state) {
	if (state.scripts.size() != story.scripts.size()) {
		return false;
	}
	for (std::size_t i = 0; i < story.scripts.size(); ++i) {
		const Script &script = story.scripts[i];
		if (state.scripts[i].blocks.size() != script.blocks.size()) {
			return false;
		}
		for (std::size_t k = 0; k < script.blocks.size(); ++k) {
			// At the beginning of a command, or at the end.
			const Words words = script.blocks[k].words;
			std::size_t at = 0;
			while (at < words.size() && at < state.scripts[i].blocks[k].position) {
				at += command::length(words[at]);
			}
			if (at != state.scripts[i].blocks[k].position) {
				return false;
			}
		}
	}
	return true;
}

void step(const Story &story, State &state, Skipped &skipped) {
	Runner runner(story, state, skipped);
	runner.run();
	// How many are restrained: those one is to find, and those one is to take.
	constexpr std::uint32_t kFound = 0xFFAF352A, kTaken = 0x25509E5F;
	for (const auto &[kind, name] : {std::pair{kRestrain, kFound}, std::pair{kTake, kTaken}}) {
		std::uint32_t count = 0;
		for (const Mission::Task &task : story.mission.tasks) {
			count += task.kind == kind && state.variables.contains(task.variable) && doneNow(story, state, task) ? 1u : 0u;
		}
		if (count != 0) {
			state.variables[name] = count;
		}
	}
	for (const Mission::Objective &objective : story.mission.objectives) {
		judge(story, state, runner, objective);
	}
	bool some = false, all = true, rest = true;
	for (const Mission::Objective &objective : story.mission.objectives) {
		const bool done = value(state, objective.variable) == 1;
		if (objective.primary) {
			const bool active = value(state, objective.active) != 0;
			some = some || active;
			all = all && (done || (!active && !objective.last));
			rest = rest && (done || objective.last);
		}
	}
	for (const Mission::Objective &objective : story.mission.objectives) {
		if (objective.atEnd && rest) {
			state.variables[objective.active] = 1;
		}
	}
	state.done = some && all ? std::min(state.done + rules::kStep, rules::kEnding) : 0;
}

Standing standing(const Story &story, const State &state, std::size_t objective) {
	const Mission::Objective &of = story.mission.objectives[objective];
	switch (value(state, of.variable)) {
	case 1: return Standing::Done;
	case 2: return Standing::Failed;
	default: return value(state, of.active) != 0 ? Standing::Active : Standing::Waiting;
	}
}

bool over(const State &state) { return state.done >= rules::kEnding; }

}  // namespace socom::sim
