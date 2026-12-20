#include "sim/story.h"

#include <algorithm>
#include <bit>
#include <utility>
#include <ranges>
#include <set>
#include <string>
#include <tuple>
#include <cmath>
#include <optional>

#include "formats/effects.h"
#include "formats/names.h"
#include "sim/combat.h"
#include "sim/action.h"
#include "sim/people.h"
#include "sim/rules.h"

namespace socom::sim {

namespace {

using formats::Command;
using formats::Mission;
using formats::Op;
using formats::Script;

// Kinds of tasks.
constexpr std::uint32_t kEquity = 0xD68ACFE2, kInfluence = 0x58A49F06;  // the game's own variables
constexpr std::uint32_t kOfVariables = 0xFFFFFF;                        // what they hold
constexpr std::uint32_t kScriptTask = 0, kKillOne = 1, kTake = 2, kRestrain = 3, kPickUp = 5, kPhotograph = 6, kPutOut = 7, kDemolish = 8, kKill = 11, kBeThere = 12;
constexpr std::uint32_t kLongestScene = 60 * 180;  // steps, and then it is ended
constexpr std::uint32_t kSceneOver = 0xD86F06CD;  // a variable that scenes set
// The scripts that a call starts, one in a mission; of those that fire, those that do so round the place, and those of things that fly a way.
constexpr std::array<std::uint32_t, 4> kCalls{0x6DD5113E, 0x0332B307, 0x1967481B, 0xAD2C1AA5};
constexpr std::array<std::uint32_t, 2> kStrikes{0x0332B307, 0xAD2C1AA5};
constexpr std::array<std::uint32_t, 3> kMoving{0x6DD5113E, 0xE513C680, 0xDCBBC159};
// Parameters of characters that are known.
constexpr std::uint32_t kHealth = 2, kAsleep = 5, kAlert = 7;
// PAINT's flags and the parts of its last word, gameplay-script.md "PAINT".
constexpr std::uint32_t kForce = 1, kOverEleven = 2, kSetKind = 4, kOtherCells = 0x30, kByNode = 1u << 24, kPaints = 1;
constexpr std::uint8_t kOpen = 1, kEleven = 11, kMostKind = 15;

// A cell's place in its map's lists, or none where the map has no cell there.
std::optional<std::size_t> cellOf(const formats::AiGrid::Map &map, std::int64_t x, std::int64_t z) {
	if (z < 0 || z >= static_cast<std::int64_t>(map.rows.size())) {
		return std::nullopt;
	}
	const formats::AiGrid::Row &row = map.rows[static_cast<std::size_t>(z)];
	const auto index = row.index + static_cast<std::size_t>(x - row.first);
	return x < row.first || x >= row.last || index >= map.kinds.size() ? std::nullopt : std::optional(index);
}

template <typename T>
std::optional<bool> compared(std::uint32_t operation, T a, T b) {
	switch (operation) {
	case 1: return a != b;
	case 2: return a == b;
	case 3: return a > b;
	case 4: return a < b;
	case 5: return a >= b;
	case 6: return a <= b;
	default: return std::nullopt;
	}
}

std::uint32_t operand(const Command &command, std::size_t i) { return i < command.operands.size() ? command.operands[i] : 0; }

constexpr std::uint32_t kMostParts = 64, kPart = 15, kFirstPart = 2;  // of OBJECT_MOTION_SI_SCRIPT

// How many actions a Play has to choose from.
constexpr std::size_t kFirstAction = 11;
std::size_t actionsOf(const Command &command) {
	return command.operands.size() > kFirstAction ? std::min<std::size_t>(operand(command, 7) & 0xFF, command.operands.size() - kFirstAction) : 0;
}

// The name of one of the parts that it moves, or 0.
std::uint32_t partAt(const Script &script, const Command &command, std::uint32_t part) {
	const std::size_t word = kFirstPart + std::size_t{kPart} * part, object = word < command.operands.size() ? command.operands[word] >> 8 & 0xFF : script.objects.size();
	return object < script.objects.size() ? script.objects[object] : 0;
}

// What scripts of a mission do besides their flow.
float angleOf(const Turned &one) { return one.angle + (one.time > 0 ? one.by * (1 - one.left / one.time) : one.by); }

using Quaternion = std::array<float, 4>;

// What turns by the second and then by the first.
Quaternion after(const Quaternion &a, const Quaternion &b) {
	return {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
			a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
}

// About x, then y, then z. docs/re/scenes.md
Quaternion turnOf(const Vector &angles) {
	Quaternion out{0, 0, 0, 1};
	for (std::size_t i = 0; i < 3; ++i) {
		Quaternion one{0, 0, 0, std::cos(angles[i] / 2)};
		one[i] = std::sin(angles[i] / 2);
		out = after(one, out);
	}
	return out;
}

Vector turned(const Quaternion &q, const Vector &v) {
	const Vector t{2 * (q[1] * v[2] - q[2] * v[1]), 2 * (q[2] * v[0] - q[0] * v[2]), 2 * (q[0] * v[1] - q[1] * v[0])};
	return {v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1], v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2], v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0]};
}

// A turn, and then a way.
struct Rigid {
	Quaternion turn{0, 0, 0, 1};
	Vector way{};
};

// The second first.
Rigid after(const Rigid &a, const Rigid &b) {
	const Vector way = turned(a.turn, b.way);
	return {after(a.turn, b.turn), {way[0] + a.way[0], way[1] + a.way[1], way[2] + a.way[2]}};
}

Rigid inverse(const Rigid &a) {
	const Quaternion back{-a.turn[0], -a.turn[1], -a.turn[2], a.turn[3]};
	const Vector way = turned(back, a.way);
	return {back, {-way[0], -way[1], -way[2]}};
}

// From what a frame's axes are.
Rigid rigidOf(const formats::Frame &frame) {
	const auto &[at, x, y, z] = frame;
	// The largest part first, so that nothing is divided by little.
	const std::array<float, 4> parts{1 + x[0] - y[1] - z[2], 1 - x[0] + y[1] - z[2], 1 - x[0] - y[1] + z[2], 1 + x[0] + y[1] + z[2]};
	std::array<Quaternion, 4> all{{{parts[0], x[1] + y[0], z[0] + x[2], y[2] - z[1]}, {x[1] + y[0], parts[1], y[2] + z[1], z[0] - x[2]}, {z[0] + x[2], y[2] + z[1], parts[2], x[1] - y[0]}, {y[2] - z[1], z[0] - x[2], x[1] - y[0], parts[3]}}};
	Quaternion &out = all[static_cast<std::size_t>(std::ranges::max_element(parts) - parts.begin())];
	const float length = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
	for (float &part : out) {
		part /= length;
	}
	return {out, at};
}

// Whether a node can be put elsewhere: there is only one of its name, and it is not scaled.
bool movable(const formats::Apart &node) {
	constexpr float kEven = 0.01f;
	const auto even = [](const formats::Frame &frame) {
		return std::ranges::all_of(std::array{frame.x, frame.y, frame.z}, [](const Vector &axis) { return std::abs(std::hypot(axis[0], axis[1], axis[2]) - 1) < kEven; });
	};
	return node.alone && even(node.frame) && even(node.parent);
}

// Where a node is put on what it hangs from, as it is in the level if it was not yet. Nothing if it cannot be.
Placed *placedOf(const Story &story, State &state, std::uint32_t node) {
	const auto found = story.nodes.find(node);
	if (node == 0 || found == story.nodes.end() || !movable(found->second)) {
		return nullptr;
	}
	auto there = std::ranges::lower_bound(state.placed, node, {}, &Placed::node);
	if (there == state.placed.end() || there->node != node) {
		if (state.placed.size() >= kMostPlaced) {
			return nullptr;
		}
		const Rigid own = after(inverse(rigidOf(found->second.parent)), rigidOf(found->second.frame));
		there = state.placed.insert(there, {node, own.way, own.turn});
	}
	return &*there;
}

class MissionMachine final : public script::Machine {
public:
	MissionMachine(const Story &story, const Rules &rules, State &state, Skipped &skipped, const Ground *ground, std::vector<Sounded> *sounded, std::vector<Lit> *lit)
		: story_(&story), rules_(&rules), state_(&state), skipped_(&skipped), ground_(ground), sounded_(sounded), lit_(lit) {}

	Done run(script::State &, const Script &script, const Command &command) override {
		constexpr std::uint32_t kSet = 0xB;
		if (command.is(Op::Debug)) {
			return Done::Yes;
		}
		if (formats::emits(command) && light(script, command)) {
			return Done::Yes;
		}
		if (command.is(Op::Sound)) {
			sound(script, command);
			return Done::Yes;
		}
		if (command.is(Op::Program) && fades(script, command)) {
			return Done::Yes;
		}
		if (command.is(Op::Active)) {
			const std::uint32_t object = operand(command, 0) >> 16, node = object < script.objects.size() ? script.objects[object] : 0;
			if (story_->nodes.contains(node)) {
				const auto there = std::ranges::lower_bound(state_->switched, node, {}, &Switched::node);
				const bool on = (operand(command, 0) & 0xFFFF) != 0;
				if (there != state_->switched.end() && there->node == node) {
					there->shown = on;
				} else if (state_->switched.size() < kMostSwitched) {
					state_->switched.insert(there, {node, on});
				}
				return Done::Yes;
			}
			// Characters, and the scenery of scenes.
		}
		if (command.is(Op::FromTo) && turn(command)) {
			return Done::Yes;
		}
		if (command.is(Op::Message) && tell(command)) {
			return Done::Yes;
		}
		if (command.is(Op::Mark)) {
			mark(command);
			return Done::Yes;
		}
		if (command.is(Op::Comm)) {
			if (!comm(command)) {
				++(*skipped_)[command.number];
			}
			pause = 1;  // one a frame (animsets.md, Kinds of character)
			return Done::Yes;
		}
		if (command.is(Op::Paint)) {
			if (!paint(command)) {
				++(*skipped_)[command.number];
			}
			return Done::Yes;
		}
		if (command.is(Op::Team) && operand(command, 2) <= kClear) {
			// The player's stays.
			if (const auto who = target(script, operand(command, 3), operand(command, 4)); who && *who != 0) {
				std::uint32_t &side = state_->people[*who - 1].side;
				side = operand(command, 2) == kClear ? side & ~operand(command, 1) : side | operand(command, 1);
			}
			return Done::Yes;
		}
		if (command.is(Op::GoTo)) {
			return goTo(script, command);
		}
		if (command.is(Op::Play)) {
			act(script, command);
			const float seconds = std::bit_cast<float>(operand(command, 3));
			pause = seconds > 0 && seconds < kLongestPlay ? static_cast<std::uint32_t>(std::ceil(seconds / rules::kStep)) : 0;
			return Done::Yes;
		}
		if (command.is(Op::Macro)) {
			// A script of a name that is written out, for one character.
			constexpr std::size_t kName = 5, kLongest = 32;
			const auto whom = target(script, operand(command, 1), operand(command, 2));
			const std::string name = written(command, 4 * kName, kLongest);
			if (whom && !name.empty()) {
				starts.push_back({formats::nameHash(name), static_cast<std::uint32_t>(*whom) + 1});
			}
			return Done::Yes;
		}
		if (command.is(Op::Timer)) {
			// docs/re/gameplay-script.md
			const float left = std::bit_cast<float>(operand(command, 2)), whole = std::bit_cast<float>(operand(command, 3));
			if (left >= 0 && left <= whole && whole <= kLongestTimer) {
				state_->timer = {left, whole, static_cast<std::uint8_t>(std::min(operand(command, 1), 2u))};
			}
			return Done::Yes;
		}
		if (command.is(Op::LookAt)) {
			return look(script, command);
		}
		if (command.is(Op::Fade)) {
			fade(command);
			return Done::Yes;
		}
		if (command.is(Op::Motion)) {
			return move(script, command);
		}
		if (command.is(Op::Cinema)) {
			return cinema(script, command);
		}
		if ((command.is(Op::Place) || command.is(Op::Rotate)) && stand(script, command)) {
			return Done::Yes;
		}
		if (command.is(Op::Fire)) {
			fire(script, command);
			return Done::Yes;
		}
		if (command.is(Op::Signal) && signal(script, command)) {
			return Done::Yes;
		}
		if (command.is(Op::Say)) {
			say(script, command);
			return Done::Yes;
		}
		if (command.is(Op::State) && operand(command, 1) == kSurrendered) {
			// Not of those who sleep, the player, or the dead.
			const auto who = target(script, operand(command, 2), operand(command, 3));
			if (who && *who != 0 && !state_->people[*who - 1].asleep && !state_->people[*who - 1].restrained && state_->people[*who - 1].health > 0) {
				state_->people[*who - 1].surrendered = true;
			}
			return Done::Yes;
		}
		const std::uint32_t operation = operand(command, 1) >> 16, parameter = operand(command, 1) & 0xFFFF;
		if (!command.is(Op::Parameter) || operation != kSet || (parameter != kHealth && parameter != kAsleep)) {
			++(*skipped_)[command.number];
			return Done::Yes;
		}
		const auto who = target(script, operand(command, 3), operand(command, 4));
		if (who && parameter == kHealth) {
			const float health = std::bit_cast<float>(operand(command, 2));
			(*who == 0 ? state_->player.health : state_->people[*who - 1].health) = health >= 0 && health <= kMostHealth ? health : 0;
		} else if (who && *who != 0) {
			state_->people[*who - 1].asleep = operand(command, 2) != 0;
		}
		return Done::Yes;
	}

	// The characters from a byte of a command on, before a zero or the end.
	static std::string written(const Command &command, std::size_t at, std::size_t most) {
		std::string out;
		for (std::size_t i = at; out.size() < most && i / 4 < command.operands.size(); ++i) {
			const char c = static_cast<char>(command.operands[i / 4] >> 8 * (i % 4) & 0xFF);
			if (c == 0) {
				break;
			}
			out += c;
		}
		return out;
	}

	// docs/re/story.md: a key of a text, and the names of variables that go into it.
	bool tell(const Command &command) {
		constexpr std::size_t kSeconds = 4, kKey = 10, kNames = 5, kLongestKey = 128, kLongestName = 16, kHead = 4;  // offsets count from the command's own word
		constexpr float kLongest = 60;  // seconds, ours: the disc has up to 10
		const std::string key = written(command, 4 * kKey, kLongestKey);
		const std::size_t count = operand(command, 2) >> 8 & 0xFF;
		Told out{formats::nameHash(key)};
		const std::uint32_t place = operand(command, 0);
		out.seconds = std::bit_cast<float>(operand(command, kSeconds));
		out.top = place == 0;
		if (key.empty() || place > 1 || !(out.seconds >= 0 && out.seconds <= kLongest) || count > out.numbers.size() || state_->told.size() >= kMostTold) {
			return false;
		}
		for (std::size_t i = 0; i < count; ++i) {
			const std::size_t at = operand(command, kNames + i);
			const std::string name = at < kHead + 4 * kKey ? std::string{} : written(command, at - kHead, kLongestName);
			if (name.empty()) {
				return false;
			}
			out.numbers[i] = state_->scripts.variable(formats::nameHash(name));
		}
		state_->told.push_back(out);
		return true;
	}

	bool test(script::State &, const Script &script, const Command &command) override {
		if (command.is(Op::False)) {
			return false;  // known, and never true: not one that is skipped
		}
		if (command.is(Op::InRegion)) {
			const auto who = target(script, operand(command, 5), operand(command, 6));
			return who && inRegion(*story_, operand(command, 3), position(*who));
		}
		if (command.is(Op::Team) && operand(command, 2) == kAny) {
			const auto who = target(script, operand(command, 3), operand(command, 4));
			return who && ((*who == 0 ? kPlayerSide : state_->people[*who - 1].side) & operand(command, 1)) != 0;
		}
		if (command.is(Op::InState)) {
			const auto who = target(script, operand(command, 2), operand(command, 3));
			if (operand(command, 1) == kSurrendered) {
				const Person *person = who && *who != 0 ? &state_->people[*who - 1] : nullptr;
				return person != nullptr && person->surrendered && !person->restrained && person->health > 0;
			}
			if (operand(command, 1) == rules_->restrainedState) {
				return who && *who != 0 && state_->people[*who - 1].restrained;
			}
			if (rules_->usingState && operand(command, 1) == *rules_->usingState) {
				return who && *who != 0 && usingNow(*who);
			}
		}
		if (command.is(Op::InView)) {
			const auto viewer = target(script, operand(command, 3), operand(command, 4)), who = target(script, operand(command, 5), operand(command, 6));
			if (!viewer || !who) {
				return false;
			}
			if (*viewer == 0 && *who != 0 && ground_ != nullptr) {
				return sees(state_->people[*who - 1]);
			}
			if (*viewer != 0 && *who == 0) {
				// What they have noticed.
				return state_->people[*viewer - 1].mind.alarmed;
			}
		}
		if (command.is(Op::Parameter)) {
			const auto who = target(script, operand(command, 3), operand(command, 4));
			const std::uint32_t operation = operand(command, 1) >> 16, parameter = operand(command, 1) & 0xFFFF;
			if ((parameter == kHealth || parameter == kAsleep || parameter == kAlert) && (!who || (*who == 0 && parameter != kHealth))) {
				return true;  // of who is not there, whatever is asked; nor does the player sleep or not, or is alert
			}
			std::optional<bool> known;
			if (parameter == kHealth) {
				known = compared(operation, health(*who), std::bit_cast<float>(operand(command, 2)));
			} else if (parameter == kAsleep) {
				known = compared(operation, asleep(*who) ? 1u : 0u, operand(command, 2));
			} else if (parameter == kAlert) {
				known = compared(operation, alert(state_->people[*who - 1]), operand(command, 2));
			}
			if (known) {
				return *known;
			}
		}
		// Not known: not true.
		++(*skipped_)[command.number];
		return false;
	}

	// The first of what is said is over, so the next begins.
	void sayNext() {
		state_->saying.erase(state_->saying.begin());
		while (!state_->saying.empty()) {
			begin(state_->saying.front());
			if (state_->saying.front().left > 0) {
				break;
			}
			state_->saying.erase(state_->saying.begin());
		}
	}

private:
	static constexpr float kLongestPlay = 60;  // seconds
	static constexpr float kLongestFade = 60, kLongestTimer = 3600, kFarthestPut = 1e5f;
	static constexpr float kFarthestFired = 1000, kAbove = 100;
	static constexpr std::uint32_t kSurrendered = 6;
	static constexpr std::uint32_t kClear = 1, kAny = 2;  // what TEAM does, and 0 sets

	// Turns what the script runs for, as doors do: relative to how it is, about its own y, in a time.
	bool turn(const Command &command) {
		constexpr std::uint32_t kItself = 0xFA, kRelative = 0x61;
		constexpr float kSmall = 1e-3f, kLongest = 600;
		const auto number = [&](std::size_t i) { return std::bit_cast<float>(operand(command, i)); };
		if (operand(command, 0) != (kItself << 16 | kRelative)) {
			return false;
		}
		const auto usable = std::ranges::find(story_->usables, self, &formats::Usable::variable);
		const bool straight = self != 0 && usable != story_->usables.end() && story_->nodes.contains(usable->node);
		const auto flat = [&](std::size_t from) { return std::abs(number(from)) < kSmall && std::abs(number(from + 2)) < kSmall && std::abs(std::hypot(number(from + 1), number(from + 3)) - 1) < kSmall; };
		constexpr std::size_t kFrom = 3, kTo = 7, kTime = 12;
		if (!straight || !flat(kFrom) || !flat(kTo) || !(number(kTime) >= 0 && number(kTime) < kLongest)) {
			return false;
		}
		const float by = 2 * std::atan2(number(kTo + 1), number(kTo + 3));
		auto there = std::ranges::lower_bound(state_->turned, usable->node, {}, &Turned::node);
		if (there == state_->turned.end() || there->node != usable->node) {
			if (state_->turned.size() >= kMostTurned) {
				return false;
			}
			there = state_->turned.insert(there, {usable->node, 0, 0, 0, 0});
		}
		*there = {usable->node, std::remainder(angleOf(*there), 2 * rules::kHalfTurn), by, number(kTime), number(kTime)};
		return true;
	}

	void hear(const Sounded &one) {
		if (sounded_ != nullptr && sounded_->size() < kMostSounded) {
			sounded_->push_back(one);
		}
	}

	// docs/re/sound-list.md: what is said begins, with its words.
	void begin(const Saying &one) {
		hear({one.sound, false, one.there ? std::optional(one.at) : std::nullopt});
		if (one.text != 0 && state_->told.size() < kMostTold) {
			state_->told.push_back({one.text, {}, one.shown, true});
		}
	}

	// After what is said already. Gives how long it is until it is over.
	float say(const formats::Line &line, const std::optional<Vector> &at) {
		const Saying one{line.sound, line.text, line.shown, line.seconds, at.has_value(), at.value_or(Vector{})};
		float until = line.seconds;
		for (const Saying &before : state_->saying) {
			until += before.left;
		}
		if (state_->saying.size() >= kMostSaid) {
			return 0;
		}
		if (state_->saying.empty()) {
			begin(one);
		}
		if (!state_->saying.empty() || one.left > 0) {
			state_->saying.push_back(one);
		}
		return until;
	}

	void hush(std::uint32_t name) {
		auto &saying = state_->saying;
		const bool now = !saying.empty() && (name == 0 || saying.front().sound == name);
		std::erase_if(saying, [&, first = true](const Saying &one) mutable { return !std::exchange(first, false) && (name == 0 || one.sound == name); });
		if (now) {
			sayNext();
		}
	}

	// docs/re/sound-list.md
	void sound(const Script &script, const Command &command) {
		constexpr std::uint32_t kAtObject = 2, kAtPlace = 4, kBegins = 0x80, kStops = 0x100, kItself = 0xFA;
		const std::uint32_t flags = operand(command, 0), symbol = operand(command, 1), object = operand(command, 4) & 0xFF;
		if (symbol >= script.symbols.size() || script.symbols[symbol] == 0 || (flags & (kBegins | kStops)) == 0) {
			return;
		}
		Sounded out{script.symbols[symbol], (flags & kStops) != 0, {}};
		const auto there = [&](std::uint32_t node) {
			if (const auto found = story_->places.find(node); found != story_->places.end()) {
				out.at = found->second;
			}
		};
		if ((flags & kAtPlace) != 0) {
			out.at = Vector{std::bit_cast<float>(operand(command, 5)), std::bit_cast<float>(operand(command, 6)), std::bit_cast<float>(operand(command, 7))};
			if (!std::ranges::all_of(*out.at, [](float value) { return std::isfinite(value); })) {
				out.at.reset();
			}
		} else if ((flags & kAtObject) != 0 && object == kItself) {
			// What the script runs for.
			if (const auto usable = std::ranges::find(story_->usables, self, &formats::Usable::variable); self != 0 && usable != story_->usables.end()) {
				there(usable->node);
			}
		} else if ((flags & kAtObject) != 0 && object < script.objects.size()) {
			there(script.objects[object]);
		}
		const auto line = story_->program.lines.find(out.name);
		if (!out.stops && line != story_->program.lines.end() && line->second.text != 0) {
			(void)say(line->second, out.at);
			return;
		}
		hear(out);
		if (out.stops) {
			hush(out.name);
		}
	}

	// docs/re/effects.md: where a source of particles is, by the second byte of its third operand: an object of the script, what it runs
	// for (FA, or 0, as weapons' have it), or the place of the last call through the binoculars (F9). Nothing without a place.
	bool light(const Script &script, const Command &command) {
		constexpr std::uint32_t kItself = 0xFA, kCalled = 0xF9;
		const std::uint32_t object = operand(command, 2) >> 8 & 0xFF;
		std::optional<Vector> at;
		const auto there = [&](std::uint32_t node) {
			if (const auto found = story_->places.find(node); found != story_->places.end()) {
				at = found->second;
			} else if (const auto person = std::ranges::find(state_->people, node, &Person::name); node != 0 && person != state_->people.end()) {
				at = person->position;
			}
		};
		if (object == kCalled) {
			at = state_->called.place;
		} else if (object == kItself || object == 0) {
			if (const auto usable = std::ranges::find(story_->usables, self, &formats::Usable::variable); self != 0 && usable != story_->usables.end()) {
				there(usable->node);
			}
		} else if (object < script.objects.size()) {
			there(script.objects[object]);
		}
		if (!at || lit_ == nullptr || lit_->size() >= kMostLit) {
			return false;
		}
		for (std::uint32_t block = 0; block < script.blocks.size(); ++block) {
			const auto &commands = script.blocks[block].commands;
			if (!commands.empty() && &command >= commands.data() && &command < commands.data() + commands.size()) {
				lit_->push_back({script.name, block, static_cast<std::uint32_t>(&command - commands.data()), *at});
				return true;
			}
		}
		return false;
	}

	// docs/re/gameplay-script.md: 2 has someone do nothing of their own, 3 gives that back. Other values are not known.
	bool signal(const Script &script, const Command &command) {
		constexpr std::uint32_t kHold = 2, kFree = 3;
		const std::uint32_t value = operand(command, 1);
		const auto whom = target(script, operand(command, 2), operand(command, 3));
		if ((value != kHold && value != kFree) || !whom || *whom == 0) {
			return false;
		}
		state_->people[*whom - 1].mind.held = value == kHold;
		return true;
	}

	// docs/re/gameplay-ai.md: puts someone somewhere, gives them a route, or has them go and waits until they are there.
	Done goTo(const Script &script, const Command &command) {
		constexpr std::uint32_t kPut = 0x10000, kAlong = 0x20000, kUnknown = 0x4000, kAround = 0x8000, kPoints = 0x3F;
		constexpr std::size_t kFirst = 5;
		const std::uint32_t flags = operand(command, 4);
		const auto who = target(script, operand(command, 1), operand(command, 2));
		const float speed = std::bit_cast<float>(operand(command, 3));
		if (!who) {
			return Done::Yes;
		}
		Person *person = *who == 0 ? nullptr : &state_->people[*who - 1];
		const auto &regions = story_->regions;
		if (person == nullptr || !(speed > 0 && speed <= 1) || (flags & kUnknown) != 0) {
			++(*skipped_)[command.number];
			return Done::Yes;
		}
		Mind &mind = person->mind;
		const bool can = person->health > 0 && !person->restrained && !person->surrendered;
		if (again && mind.bid != Bid::None) {
			// Somebody else may have sent them elsewhere.
			if (mind.bid == Bid::Going && mind.bidBy == ofRun && can) {
				return Done::NotYet;
			}
			if (mind.bidBy == ofRun) {
				mind.bid = Bid::None;
				mind.bidSpeed = 0;
			}
			return Done::Yes;
		}
		if (!can) {
			return Done::Yes;
		}
		// On an ordered route they go to its end first.
		if (mind.bidSpeed > 0 && mind.bid == Bid::None && mind.route < regions.routes.size() && (flags & kPut) == 0) {
			return Done::NotYet;
		}
		if ((flags & kAlong) != 0) {
			std::size_t number = flags >> 24;
			for (std::size_t i = 0; i < regions.routes.size(); ++i) {
				if (regions.routes[i].map == (flags >> 18 & 0x3F) && number-- == 0) {
					mind.route = static_cast<std::uint32_t>(i);
					mind.point = 0;
					mind.back = false;
					mind.stop = mind.plan = 0;
					mind.bidSpeed = speed * rules::kBidRun;
					return Done::Yes;
				}
			}
			return Done::Yes;
		}
		const std::size_t points = std::min<std::size_t>(flags >> 2 & kPoints, command.operands.size() < kFirst ? 0 : command.operands.size() - kFirst);
		if (points == 0 || regions.maps.empty()) {
			return Done::Yes;
		}
		const std::size_t place = points == 1 ? 0 : std::min(static_cast<std::size_t>(chance(state_->random) * static_cast<float>(points)), points - 1);
		const std::uint32_t cell = command.operands[kFirst + place];
		const auto middle = [&](std::size_t axis, std::uint32_t at) { return regions.maps.front().low[axis] + (static_cast<float>(at) + 0.5f) * formats::Regions::kCell; };
		std::array<float, 2> to{middle(0, cell >> 13 & 0x1FFF), middle(2, cell & 0x1FFF)};
		if ((flags & kAround) != 0) {
			to = around(*person, to);
		}
		if ((flags & kPut) == 0) {
			mind.bid = Bid::Going;
			mind.bidTo = to;
			mind.bidSpeed = speed * rules::kBidRun;
			mind.bidBy = ofRun;
			mind.plan = 0;
			mind.going = false;
			return Done::NotYet;
		}
		if (ground_ == nullptr) {
			++(*skipped_)[command.number];
			return Done::Yes;
		}
		// On the face right under the cell, as everyone but the player stands, not on an edge the sphere of the body rests on (O38).
		auto support = ground_->stand(to[0], to[1], person->position[1] + rules::kClimb);
		support = support ? support : ground_->stand(to[0], to[1], regions.maps.front().high[1]);
		if (support) {
			person->position = {to[0], support->feet, to[1]};
			mind.going = false;
			mind.plan = 0;
		}
		return Done::Yes;
	}

	// docs/re/scenes.md: parts of something go along their tracks, until the longest is at its end.
	Done move(const Script &script, const Command &command) {
		const std::size_t parts = std::min(operand(command, 0), kMostParts);
		float longest = 0;
		for (std::size_t i = 0; i < parts && kFirstPart + kPart * i < command.operands.size(); ++i) {
			const std::uint32_t word = operand(command, kFirstPart + kPart * i);
			const std::size_t motion = script.motions + (word >> 16), object = word >> 8 & 0xFF;
			if (motion >= story_->program.motions.size() || object >= script.objects.size()) {
				continue;
			}
			longest = std::max(longest, story_->program.motions[motion].length());
			if (again) {
				continue;
			}
			std::erase_if(state_->moving, [&](const Moving &one) { return one.run == ofRun && one.object == script.objects[object]; });
			if (state_->moving.size() < kMostMoving) {
				// The first is all of a thing, and the others are of it.
				const std::uint32_t name = script.objects[object], part = formats::partOf(partAt(script, command, 0), name);
				const std::uint32_t node = i > 0 && story_->nodes.contains(part) ? part : story_->nodes.contains(name) ? name : 0;
				state_->moving.push_back({ofRun, script.name, name, static_cast<std::uint32_t>(motion), 0, node});
			}
		}
		if (!again) {
			return longest > 0 ? Done::NotYet : Done::Yes;
		}
		const std::uint32_t first = script.motions + static_cast<std::size_t>(operand(command, kFirstPart) >> 16) < story_->program.motions.size() ? static_cast<std::uint32_t>(script.motions + (operand(command, kFirstPart) >> 16)) : 0;
		const auto mine = std::ranges::find_if(state_->moving, [&](const Moving &one) { return one.run == ofRun && one.motion == first; });
		return mine != state_->moving.end() && static_cast<float>(mine->steps) * rules::kStep < longest ? Done::NotYet : Done::Yes;
	}

	// docs/re/gameplay-script.md: to a place, to somebody, or one of eight ways.
	Done look(const Script &script, const Command &command) {
		constexpr std::uint32_t kPlace = 1, kPerson = 2, kWay = 3, kKind = 0xF, kWaits = 0x30;
		constexpr float kEighth = rules::kHalfTurn / 4;
		const std::uint32_t flags = operand(command, 5);
		const auto who = target(script, operand(command, 9), operand(command, 10));
		Person *const person = who && *who > 0 ? &state_->people[*who - 1] : nullptr;
		if (person == nullptr || command.operands.size() < 13 || person->health <= 0 || person->restrained || person->surrendered) {
			++(*skipped_)[command.number];
			return Done::Yes;
		}
		if (again) {
			return person->mind.turning && !person->asleep && person->mind.bid != Bid::Going ? Done::NotYet : Done::Yes;
		}
		std::optional<float> way;
		const auto to = [&](const Vector &at) {
			const float x = at[0] - person->position[0], z = at[2] - person->position[2];
			return x * x + z * z > 1 ? std::optional(std::atan2(x, z)) : std::nullopt;
		};
		const Vector place{std::bit_cast<float>(operand(command, 6)), std::bit_cast<float>(operand(command, 7)), std::bit_cast<float>(operand(command, 8))};
		const auto whom = target(script, operand(command, 11), operand(command, 12));
		if ((flags & kKind) == kWay && flags >> 24 < 8) {
			way = std::remainder(rules::kHalfTurn - static_cast<float>(flags >> 24) * kEighth, 2 * rules::kHalfTurn);
		} else if ((flags & kKind) == kPlace && std::ranges::all_of(place, [](float value) { return std::abs(value) < kFarthestPut; })) {
			way = to(place);
		} else if ((flags & kKind) == kPerson && whom && whom != who) {
			way = to(*whom == 0 ? state_->player.position : state_->people[*whom - 1].position);
		}
		if (!way) {
			++(*skipped_)[command.number];
			return Done::Yes;
		}
		person->mind.heading = *way;
		person->mind.turning = true;
		return (flags & kWaits) == kWaits ? Done::NotYet : Done::Yes;
	}

	// The script goes on when it is done.
	void fade(const Command &command) {
		constexpr std::uint32_t kComes = 1, kGoes = 2, kClears = 4;
		const std::uint32_t flags = operand(command, 5);
		const bool comes = (flags & kComes) != 0;
		const float seconds = std::bit_cast<float>(operand(command, comes ? 3 : 2));
		if ((flags & (kComes | kGoes)) == 0 || command.operands.size() < 6 || !(seconds >= 0 && seconds < kLongestFade)) {
			++(*skipped_)[command.number];
			return;
		}
		state_->fade = {operand(command, 0), seconds, seconds, comes, (flags & kClears) != 0};
		pause = static_cast<std::uint32_t>(std::ceil(seconds / rules::kStep));
	}

	// One of several actions, by chance. It is for people; what the player does is up to them.
	void act(const Script &script, const Command &command) {
		const auto whom = target(script, operand(command, 8), operand(command, 9));
		const std::size_t count = actionsOf(command);
		if (!whom || *whom == 0 || count == 0) {
			++(*skipped_)[command.number];
			return;
		}
		const std::size_t one = count == 1 ? 0 : std::min(static_cast<std::size_t>(chance(state_->random) * static_cast<float>(count)), count - 1);
		const auto found = story_->acts.find(operand(command, kFirstAction + one));
		Person &person = state_->people[*whom - 1];
		if (found == story_->acts.end() || person.health <= 0 || person.restrained || person.surrendered || person.reels > 0) {
			++(*skipped_)[command.number];
			return;
		}
		person.act = found->second.clip;
		person.acted = 0;
		person.acts = found->second.seconds;
	}

	Done cinema(const Script &script, const Command &command) {
		const std::uint32_t symbol = operand(command, 0), name = symbol < script.symbols.size() ? script.symbols[symbol] : 0;
		if (again) {
			return state_->scene.script == name ? Done::NotYet : Done::Yes;
		}
		if (state_->scene.script != 0 || !std::ranges::contains(story_->program.scripts, name, &Script::name) || name == 0) {
			++(*skipped_)[command.number];
			return Done::Yes;
		}
		state_->scene = {name, 0, false};
		state_->scripts.set(kSceneOver, 0);
		starts.push_back({name, 0});
		return Done::NotYet;
	}

	// Of the player and people by their names: where they are, and how they are turned. False for what else there is.
	bool stand(const Script &script, const Command &command) {
		constexpr std::uint32_t kPlayer = 0x98197A65, kThere = 1;
		const std::uint32_t object = operand(command, 0) >> 16, name = object < script.objects.size() ? script.objects[object] : 0;
		const Vector to{std::bit_cast<float>(operand(command, 1)), std::bit_cast<float>(operand(command, 2)), std::bit_cast<float>(operand(command, 3))};
		const auto person = std::ranges::find(state_->people, name, &Person::name);
		if (name == 0 || (operand(command, 0) & 0xFFFF) != kThere || command.operands.size() < 4 || !std::ranges::all_of(to, [](float value) { return std::abs(value) < kFarthestPut; })) {
			return false;
		}
		if (name != kPlayer && person == state_->people.end()) {
			Placed *const node = placedOf(*story_, *state_, name);
			if (node != nullptr && command.is(Op::Rotate)) {
				node->turn = turnOf(to);
			} else if (node != nullptr) {
				node->at = to;
			}
			return node != nullptr;
		}
		if (command.is(Op::Rotate)) {
			const float yaw = std::remainder(to[1] + rules::kHalfTurn, 2 * rules::kHalfTurn);
			(name == kPlayer ? state_->player.yaw : person->yaw) = yaw;
			if (name != kPlayer) {
				person->mind.turning = false;
			}
		} else if (name == kPlayer) {
			state_->player.position = to;
		} else {
			// Anyone else stands on the face right under the place, as all but the player do: MOUNTAIN's script puts the teammate 0.7
			// under the face there (fuzz seeds 5 and 6, O38). The player's body falls onto what is below by itself.
			person->position = ground_ == nullptr ? to : standingAt(*ground_, to);
		}
		return true;
	}

	// docs/re/gameplay-missions.md: only of what was called in, as where else things are fired is not known.
	void fire(const Script &script, const Command &command) {
		const bool strike = std::ranges::contains(kStrikes, script.name), moves = std::ranges::contains(kMoving, script.name);
		const std::uint32_t symbol = operand(command, 0) >> 16;
		const std::array<float, 2> off{std::bit_cast<float>(operand(command, 4)), std::bit_cast<float>(operand(command, 6))};
		if ((!strike && !moves) || command.operands.size() < 7 || symbol >= script.symbols.size() || !(std::abs(off[0]) <= kFarthestFired && std::abs(off[1]) <= kFarthestFired) || state_->fired.size() >= kMostFired) {
			++(*skipped_)[command.number];
			return;
		}
		Vector at = state_->called.place;
		at[0] += off[0];
		at[2] += off[1];
		if (moves) {
			// As even over a round place as it gets.
			const float far = rules::kScattered * std::sqrt(chance(state_->random)), way = 2 * rules::kHalfTurn * chance(state_->random);
			at[0] += far * std::sin(way);
			at[2] += far * std::cos(way);
		}
		const auto support = ground_ == nullptr ? std::nullopt : ground_->support(at[0], at[2], at[1] + kAbove);
		at[1] = support ? support->feet : at[1];
		state_->fired.push_back({script.symbols[symbol], at});
	}

	// A cell near a place where nobody is or goes to. Which one is ours.
	std::array<float, 2> around(const Person &who, const std::array<float, 2> &place) const {
		constexpr int kRings = 6;
		for (int ring = 0; ground_ != nullptr && ring <= kRings; ++ring) {
			for (int x = -ring; x <= ring; ++x) {
				for (int z = -ring; z <= ring; ++z) {
					if (std::max(std::abs(x), std::abs(z)) != ring) {
						continue;
					}
					const std::array<float, 2> to{place[0] + static_cast<float>(x) * formats::Regions::kCell, place[1] + static_cast<float>(z) * formats::Regions::kCell};
					const auto near = [&](float px, float pz) { return std::hypot(px - to[0], pz - to[1]) < formats::Regions::kCell / 2; };
					const bool taken = std::ranges::any_of(state_->people, [&](const Person &one) {
						return &one != &who && (near(one.position[0], one.position[2]) || (one.mind.bid == Bid::Going && near(one.mind.bidTo[0], one.mind.bidTo[1])));
					});
					if (!taken && ground_->support(to[0], to[1], who.position[1] + rules::kClimb)) {
						return to;
					}
				}
			}
		}
		return place;
	}

	// docs/re/gameplay-script.md: one of some lines, that the script may wait for.
	void say(const Script &script, const Command &command) {
		constexpr std::uint32_t kWaits = 1, kRadio = 4;
		const std::uint32_t flags = operand(command, 1);
		const std::vector<std::uint32_t> names = formats::linesOf(script, command);
		const auto who = target(script, operand(command, 3), operand(command, 4));
		const Person *person = who && *who != 0 ? &state_->people[*who - 1] : nullptr;
		const bool there = who && (person != nullptr ? person->health > 0 && !person->asleep : state_->player.health > 0);
		if (names.empty() || ((flags & kRadio) == 0 && !there)) {
			return;
		}
		const std::size_t place = names.size() == 1 ? 0 : std::min(static_cast<std::size_t>(chance(state_->random) * static_cast<float>(names.size())), names.size() - 1);
		const auto line = story_->program.lines.find(names[place]);
		if (line == story_->program.lines.end()) {
			++(*skipped_)[command.number];
			return;
		}
		const float until = say(line->second, (flags & kRadio) != 0 ? std::nullopt : std::optional(person != nullptr ? person->position : state_->player.position));
		pause = (flags & kWaits) != 0 ? static_cast<std::uint32_t>(std::ceil(until / rules::kStep)) : 0;
	}

	bool fades(const Script &script, const Command &command) {
		const std::uint32_t symbol = operand(command, 0), name = symbol < script.symbols.size() ? script.symbols[symbol] : 0;
		if (name == 0 || (name != formats::nameHash("FadeAllSounds") && name != formats::nameHash("StopAllSounds"))) {
			return false;
		}
		hear({0, true, {}});
		hush(0);
		return true;
	}

	// Whether the player does.
	bool sees(const Person &person) const {
		const Player &player = state_->player;
		const float s = std::sin(player.yaw), c = std::cos(player.yaw), x = person.position[0] - player.position[0], z = person.position[2] - player.position[2];
		const float ahead = x * s + z * c + rules::kViewBack, right = z * s - x * c - rules::kEyeRight;
		const Vector head{player.position[0], player.position[1] + eyeHeight(player), player.position[2]};
		const Vector chest{person.position[0], person.position[1] + rules::kChest, person.position[2]};
		return std::abs(std::atan2(right, ahead)) <= rules::kViewAngle && ground_->open(head, chest) >= 1;
	}

	// A name in 32 bytes, and whether its mark is hidden from now on.
	// Makes dormant (24) or active again (23) everyone whose team word, the side, has the team's bit; FTB1's sleep is that alone.
	// 25 and 26 do it by another word, which the engine does not keep.
	bool comm(const Command &command) {
		constexpr std::uint32_t kActive = 0x23, kDormant = 0x24, kTeams = 32;
		const std::uint32_t team = operand(command, 1), operation = operand(command, 2);
		if (team >= kTeams || (operation != kActive && operation != kDormant)) {
			return false;
		}
		if (rules_->waking.teams) {
			state_->firstComm = state_->firstComm == 0 ? state_->tick : state_->firstComm;
			for (Person &person : state_->people) {
				if ((person.side >> team & 1) != 0) {
					person.asleep = operation == kDormant;
				}
			}
		}
		return true;
	}

	// Of what PAINT can do, only setting the kind of a region's cells, which is all the discs use.
	bool paint(const Command &command) {
		const std::uint32_t flags = operand(command, 2), last = operand(command, 3), kind = last & 0xFFFF;
		if ((last & kByNode) != 0 || (last >> 16 & 0xFF) != kPaints || (flags & kOtherCells) != 0 || (flags & kSetKind) == 0 || kind > kMostKind) {
			return false;
		}
		const formats::Regions::Region *region = regionOf(*story_, operand(command, 1));
		if (region == nullptr || region->map >= story_->ways.maps.size()) {
			return true;
		}
		const formats::AiGrid::Map &map = story_->ways.maps[region->map];
		auto &painted = state_->painted;
		// Both ends of the rectangle are in it.
		const std::uint64_t lastZ = std::min<std::uint64_t>(std::uint64_t{region->first[1]} + region->across[1], map.rows.size() == 0 ? 0 : map.rows.size() - 1);
		for (std::uint64_t z = region->first[1]; z <= lastZ && !map.rows.empty(); ++z) {
			const formats::AiGrid::Row &row = map.rows[z];
			for (std::uint64_t x = std::max<std::uint64_t>(region->first[0], row.first); x <= std::uint64_t{region->first[0]} + region->across[0] && x < row.last; ++x) {
				const auto index = cellOf(map, static_cast<std::int64_t>(x), static_cast<std::int64_t>(z));
				if (!index) {
					continue;
				}
				const Painted cell{static_cast<std::uint8_t>(region->map), static_cast<std::uint16_t>(z), static_cast<std::uint16_t>(x), static_cast<std::uint8_t>(kind)};
				const auto place = std::ranges::lower_bound(painted, std::tuple(cell.map, cell.z, cell.x), {}, [](const Painted &p) { return std::tuple(p.map, p.z, p.x); });
				const bool listed = place != painted.end() && std::tuple(place->map, place->z, place->x) == std::tuple(cell.map, cell.z, cell.x);
				const std::uint8_t now = listed ? place->kind : map.kinds[*index];
				if (now == kind || ((flags & kForce) == 0 && now != kOpen && ((flags & kOverEleven) == 0 || now != kEleven))) {
					continue;
				}
				if (listed) {
					place->kind = cell.kind;
				} else if (painted.size() < kMostPainted) {
					painted.insert(place, cell);
				}
			}
		}
		return true;
	}

	// Whether the teammate, the one of this target number, is going to or doing a use it was ordered to: until that use's script ends.
	[[nodiscard]] bool usingNow(std::size_t target) const {
		const Person &person = state_->people[target - 1];
		const auto forIt = static_cast<std::uint32_t>(target + 1);
		return person.name == story_->teammate && (person.mind.plants != 0 || std::ranges::any_of(state_->scripts.threads, [&](const script::Thread &one) { return one.who == forIt && one.run != 0; }));
	}

	void mark(const Command &command) {
		constexpr std::size_t kLetters = 32;
		std::string name;
		for (std::size_t i = 0; i < kLetters; ++i) {
			const char letter = static_cast<char>(operand(command, i / 4) >> (8 * (i % 4)) & 0xFF);
			if (letter == 0) {
				break;
			}
			name.push_back(letter);
		}
		const std::uint32_t hash = formats::nameHash(name);
		std::erase(state_->hidden, hash);
		if (operand(command, kLetters / 4) != 0 && state_->hidden.size() < kMostMarks) {
			state_->hidden.push_back(hash);
		}
	}

	// Whom a command names: 0 is the player, and the people come after.
	std::optional<std::size_t> target(const Script &script, std::uint32_t word, std::uint32_t index) const {
		constexpr std::uint32_t kByName = 1, kByIndex = 2, kPlayer = 0x98197A65;  // of "player"
		constexpr std::uint32_t kRuns = 0, kNoSymbol = 0xFFFF;                    // whom the script runs for
		const std::uint32_t kind = word & 0xFFFF, symbol = word >> 16;
		if (kind == kByIndex) {
			return index <= state_->people.size() ? std::optional<std::size_t>(index) : std::nullopt;
		}
		if (kind == kRuns && symbol == kNoSymbol) {
			return runsFor != 0 && runsFor - 1 <= state_->people.size() ? std::optional<std::size_t>(runsFor - 1) : std::nullopt;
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
	// docs/re/gameplay-script.md: how alert someone is.
	static std::uint32_t alert(const Person &person) {
		constexpr std::uint32_t kUnaware = 0, kWary = 2, kAlarmed = 4;
		if (person.side == kMateSide) {
			return kWary;
		}
		if (person.mind.roused || person.mind.alarmed) {
			return kAlarmed;
		}
		return person.mind.startled > 0 || person.mind.turning ? kWary : kUnaware;
	}
	bool asleep(std::size_t who) const { return who != 0 && state_->people[who - 1].asleep; }
	const Vector &position(std::size_t who) const { return who == 0 ? state_->player.position : state_->people[who - 1].position; }

	const Story *story_;
	const Rules *rules_;
	State *state_;
	Skipped *skipped_;
	const Ground *ground_;
	std::vector<Sounded> *sounded_;
	std::vector<Lit> *lit_;
};

// Whether a task of killing means someone.
bool meant(const Story &story, const Mission::Task &task, const Person &person) {
	return std::ranges::any_of(task.areas, [&](std::size_t area) { return std::ranges::contains(story.mission.areas[area].groups, person.group); });
}

// Whether a task that has a variable is done, as far as there is something to do it with.
bool doneNow(const Story &story, const State &state, std::size_t number) {
	const Mission::Task &task = story.mission.tasks[number];
	switch (task.kind) {
	case kPickUp:
	case kPhotograph:
	case kDemolish: return std::ranges::contains(state.handled, static_cast<std::uint32_t>(number));
	case kPutOut:
		return std::ranges::any_of(story.usables, [&](const formats::Usable &one) { return task.node != 0 && one.node == task.node && value(state, one.variable) == 1; });
	case kKillOne: return std::ranges::any_of(state.people, [&](const Person &person) { return person.group == task.group && person.health <= 0; });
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
void judge(const Story &story, State &state, const script::Runner &runner, const Mission::Objective &objective) {
	if (objective.variable == 0 || value(state, objective.variable) != 0) {
		return;
	}
	const bool active = value(state, objective.active) != 0;
	const bool can = objective.possible == 0 || value(state, objective.possible) != 0;
	const auto settle = [&](std::uint32_t variable, std::uint32_t what, std::uint32_t then) {
		state.scripts.set(variable, what);
		(void)runner.start(state.scripts, then, variable);
	};
	const auto earn = [&](std::uint32_t points, std::int32_t influence) {
		if (points != 0) {
			state.scripts.set(kEquity, (value(state, kEquity) + points) & kOfVariables);
		}
		if (influence != 0) {
			state.scripts.set(kInfluence, (value(state, kInfluence) + static_cast<std::uint32_t>(influence)) & kOfVariables);
		}
	};
	bool failed = false, done = true, any = false, some = false;
	for (const std::vector<std::size_t> &set : objective.sets) {
		bool here = false, all = true, reached = false;
		for (const std::size_t number : set) {
			const Mission::Task &task = story.mission.tasks[number];
			if (!state.scripts.variables.contains(task.variable)) {
				continue;  // not in this run
			}
			if (value(state, task.variable) == 0 && deadNow(state, task)) {
				settle(task.variable, 2, task.then);
			} else if (value(state, task.variable) == 0 && ((active && can) || task.kind != kBeThere) && doneNow(story, state, number)) {
				// A place counts only when one is asked to be there, and can.
				settle(task.variable, 1, task.then);
				earn(task.points, task.influence);
			}
			const std::uint32_t now = value(state, task.variable);
			here = true;
			all = all && now == 1;
			reached = reached || (now == 1 && task.kind == kBeThere);
			some = some || now != 0;
			failed = failed || now == 2;
		}
		// One place of several is enough, also instead of what else there is.
		any = any || here;
		done = done && (!here || all || reached);
	}
	if (!active) {
		// What has come of one of them shows that it is to be done.
		if (some) {
			state.scripts.set(objective.active, 1);
		}
	} else if (failed || (done && any)) {
		settle(objective.variable, failed ? 2 : 1, objective.then);
		if (!failed) {
			earn(objective.points, objective.influence);
		}
	}
}

// Those that others come first of.
void follow(const Story &story, State &state) {
	for (const Mission::Objective &objective : story.mission.objectives) {
		const bool open = value(state, objective.variable) == 0 && !objective.after.empty() && std::ranges::all_of(objective.after, [&](std::size_t one) { return value(state, story.mission.objectives[one].variable) == 1; });
		if (open) {
			state.scripts.set(objective.active, 1);
			state.scripts.set(objective.possible, 1);
		}
	}
}

// What scripts say of how the mission ends, and the script that tells why it fails. docs/re/story.md
constexpr std::uint32_t kResult = 0x9DBE0F56, kBad = 2, kTellsWhy = 0x9DDAC750;

// Also one that is not active yet.
bool primaryFailed(const Story &story, const State &state) {
	return std::ranges::any_of(story.mission.objectives, [&](const Mission::Objective &objective) { return objective.primary && value(state, objective.variable) == 2; });
}

// What ends the mission badly. One that has ended well stays so.
void fail(const Story &story, const Rules &rules, State &state) {
	if (state.done > 0) {
		return;
	}
	const auto because = [&](Failure why, float wait) {
		// The sooner of two.
		if (state.failure == Failure::None || wait < state.lost) {
			state.failure = why;
			state.lost = wait;
		}
	};
	const bool going = state.failure != Failure::None;
	if (state.player.health <= 0) {
		because(Failure::Player, rules::kLost);
	}
	const auto mate = std::ranges::find(state.people, story.teammate, &Person::name);
	const bool down = story.teammate != 0 && mate != state.people.end() && mate->health <= 0;
	// It goes on even when a script gives the health back.
	const bool waiting = down || state.mateDown > 0;
	state.mateDown = waiting ? std::min(state.mateDown + rules::kStep, rules.mateWaits) : 0;
	if (waiting && state.mateDown >= rules.mateWaits) {
		because(Failure::Teammate, rules::kLost);
	}
	if (value(state, kResult) == kBad) {
		because(Failure::Objective, rules::kResultLost);
	}
	if (primaryFailed(story, state)) {
		because(Failure::Objective, rules::kObjectiveLost + rules::kLost);
	}
	if (going) {
		state.lost = std::max(state.lost - rules::kStep, 0.0f);
	}
}

// Calls f with each VALVE: the variable, its value and what is done with it.
template <typename F>
void valves(const Script &script, const std::vector<Command> &commands, F &&f) {
	for (const Command &command : commands) {
		const std::uint32_t symbol = operand(command, 0);
		if (command.is(Op::Valve) && symbol < script.symbols.size()) {
			f(script.symbols[symbol], operand(command, 1), operand(command, 2) & 0xFF);
		}
		for (const Command &condition : command.conditions) {
			const std::uint32_t own = operand(condition, 0);
			if (condition.is(Op::Valve) && own < script.symbols.size()) {
				f(script.symbols[own], operand(condition, 1), operand(condition, 2) & 0xFF);
			}
		}
	}
}

template <typename F>
void valves(const formats::Program &program, F &&f) {
	for (const Script &script : program.scripts) {
		for (const formats::Block &block : script.blocks) {
			valves(script, block.commands, f);
		}
	}
}

}  // namespace

std::vector<Ground::Turn> turns(const Story &story, const State &state) {
	std::vector<Ground::Turn> out;
	for (const Turned &one : state.turned) {
		if (const auto node = story.nodes.find(one.node); node != story.nodes.end()) {
			out.push_back({one.node, node->second.frame.at, node->second.frame.y, angleOf(one), {}});
		}
	}
	// What was put elsewhere takes along what is below it: of each node the way from where it is in the level to where it is now.
	std::map<std::uint32_t, Rigid> ways;
	for (const auto &[node, its] : story.nodes) {
		std::vector<std::uint32_t> line;
		for (auto at = story.nodes.find(node); at != story.nodes.end() && !ways.contains(at->first) && !std::ranges::contains(line, at->first); at = story.nodes.find(at->second.above)) {
			line.push_back(at->first);
		}
		for (const std::uint32_t one : line | std::views::reverse) {
			const formats::Apart &of = story.nodes.at(one);
			const auto above = ways.find(of.above);
			Rigid way = above != ways.end() ? above->second : Rigid{};
			const auto put = std::ranges::lower_bound(state.placed, one, {}, &Placed::node);
			if (put != state.placed.end() && put->node == one) {
				way = after(after(after(way, rigidOf(of.parent)), Rigid{put->turn, put->at}), inverse(rigidOf(of.frame)));
			}
			ways.emplace(one, way);
		}
	}
	for (const auto &[node, way] : ways) {
		if (way.turn == Quaternion{0, 0, 0, 1} && way.way == Vector{}) {
			continue;
		}
		const float far = std::hypot(way.turn[0], way.turn[1], way.turn[2]);
		constexpr float kSmall = 1e-6f;
		out.push_back({node, {}, far > kSmall ? Vector{way.turn[0] / far, way.turn[1] / far, way.turn[2] / far} : Vector{0, 1, 0}, far > kSmall ? 2 * std::atan2(far, way.turn[3]) : 0, way.way});
	}
	return out;
}

std::set<std::uint32_t> actions(const formats::Program &program) {
	std::set<std::uint32_t> out;
	for (const Script &script : program.scripts) {
		for (const formats::Block &block : script.blocks) {
			for (const Command &command : block.commands) {
				for (std::size_t i = 0; command.is(Op::Play) && i < actionsOf(command); ++i) {
					out.insert(operand(command, kFirstAction + i));
				}
			}
		}
	}
	return out;
}

std::set<std::uint32_t> switchable(const Mission &mission, const formats::Program &program, const std::vector<formats::Usable> &usables) {
	std::set<std::uint32_t> out = findable(mission);
	// And those that turn themselves when they are used.
	constexpr std::uint32_t kDoor = 0;
	for (const formats::Usable &one : usables) {
		if (one.how == kDoor && one.script != 0) {
			out.insert(one.node);
		}
	}
	for (const Script &script : program.scripts) {
		for (const formats::Block &block : script.blocks) {
			for (const Command &command : block.commands) {
				const std::uint32_t object = operand(command, 0) >> 16;
				const bool put = (command.is(Op::Place) || command.is(Op::Rotate)) && (operand(command, 0) & 0xFFFF) == 1;
				if ((command.is(Op::Active) || put) && object < script.objects.size() && script.objects[object] != 0) {
					out.insert(script.objects[object]);
				}
				for (std::uint32_t part = 0; command.is(Op::Motion) && part < std::min(operand(command, 0), kMostParts); ++part) {
					const std::uint32_t whole = partAt(script, command, 0), one = partAt(script, command, part);
					if (whole != 0 && one != 0) {
						out.insert(part == 0 ? whole : formats::partOf(whole, one));
					}
				}
			}
		}
	}
	return out;
}

std::set<std::uint32_t> unseen(const Story &story, const State &state) {
	std::map<std::uint32_t, bool> shown;
	for (const auto &[node, one] : story.nodes) {
		shown[node] = one.shown;
	}
	const std::set<std::uint32_t> taken = gone(story, state);
	for (const Mission::Task &task : story.mission.tasks) {
		if ((task.kind != kPickUp && task.kind != kPhotograph) || task.node == 0) {
			continue;
		}
		if (taken.contains(task.node)) {
			shown[task.node] = false;
		} else if (task.title != 0) {
			// Of those that are a choice the level starts without any.
			shown[task.node] = true;
		}
	}
	for (const Switched &one : state.switched) {
		shown[one.node] = one.shown;
	}
	std::set<std::uint32_t> out;
	for (const auto &[node, on] : shown) {
		// With what is above.
		bool all = on;
		std::size_t steps = 0;
		for (auto at = story.nodes.find(node); all && at != story.nodes.end() && at->second.above != 0 && steps < shown.size(); ++steps) {
			const auto above = shown.find(at->second.above);
			all = above == shown.end() || above->second;
			at = story.nodes.find(at->second.above);
		}
		if (!all) {
			out.insert(node);
		}
	}
	return out;
}

void use(const Story &story, State &state, std::size_t usable, std::uint32_t forWhom) {
	if (usable >= story.usables.size()) {
		return;
	}
	const formats::Usable &one = story.usables[usable];
	const script::Runner runner(story.program);
	if (one.script == 0 || !runner.start(state.scripts, one.script, one.variable, forWhom)) {
		state.scripts.set(one.variable, 1);
	}
}

std::vector<formats::Usable> meaningful(const Mission &mission, const formats::Program &program, std::vector<formats::Usable> all) {
	constexpr std::uint32_t kLastTest = 8, kOwn = 3;
	std::set<std::uint32_t> looked;
	valves(program, [&](std::uint32_t name, std::uint32_t, std::uint32_t how) {
		if (how <= kLastTest) {
			looked.insert(name);
		}
	});
	// A script of its own that sets another variable counts too.
	std::set<std::uint32_t> telling;
	for (const Script &script : program.scripts) {
		for (const formats::Block &block : script.blocks) {
			for (const Command &command : block.commands) {
				const std::uint32_t symbol = operand(command, 0), how = operand(command, 2);
				if (command.is(Op::Valve) && symbol < script.symbols.size() && (how >> 8 & 0xFF) != kOwn && (how & 0xFF) > kLastTest && looked.contains(script.symbols[symbol])) {
					telling.insert(script.name);
				}
			}
		}
	}
	std::erase_if(all, [&](const formats::Usable &one) { return !looked.contains(one.variable) && !telling.contains(one.script) && (one.how != 0 || one.script == 0) && std::ranges::find(mission.tasks, one.node, &Mission::Task::node) == mission.tasks.end(); });
	return all;
}

namespace {

// The game's counts of who is left of each team, aiteam_00 to aiteam_31: one for each bit of a side (missions-ftb1.md, Team counts, and who lives).
constexpr std::size_t kTeams = 32;

std::uint32_t teamVariable(std::size_t team) { return formats::nameHash((team < 10 ? "aiteam_0" : "aiteam_") + std::to_string(team)); }

std::uint32_t asFriend(std::uint32_t side) { return side | ((side & kFriend) != 0 ? kWithFriends : 0); }

// Someone's record among the mission's named, or none: the teammate's is the team's, whatever name the engine gives them.
const Mission::Named *recordOf(const Story &story, const Person &person) {
	const std::vector<Mission::Named> &named = story.mission.named;
	const std::size_t mate = story.mission.team.mate;
	if (story.teammate != 0 && person.name == story.teammate) {
		return mate < named.size() ? &named[mate] : nullptr;
	}
	const auto found = std::ranges::find(named, person.name, &Mission::Named::name);
	return found == named.end() ? nullptr : &*found;
}

// The teams someone is counted in. The teammate's by their record, as the game counts them: the side the engine gives the mate is
// Fireteam Bravo 2's for both games.
std::uint32_t teamsOf(const Story &story, const Person &person) {
	const Mission::Named *record = story.teammate != 0 && person.name == story.teammate ? recordOf(story, person) : nullptr;
	return record != nullptr ? asFriend(record->side) : person.side;
}

// Sets how many of each team live: the player by their record, and everybody else by their side as it is now. The game counts so at
// the start and again at every death, so one whose side changed in between, as a villager restrained, counts as they now are.
void countTeams(const Story &story, State &state) {
	std::array<std::uint32_t, kTeams> teams{};
	const auto count = [&](std::uint32_t side) {
		for (std::size_t team = 0; team < kTeams; ++team) {
			teams[team] += side >> team & 1;
		}
	};
	if (story.mission.team.player < story.mission.named.size() && state.player.health > 0) {
		count(asFriend(story.mission.named[story.mission.team.player].side));
	}
	for (const Person &person : state.people) {
		if (person.health > 0) {
			count(teamsOf(story, person));
		}
	}
	for (std::size_t team = 0; team < kTeams; ++team) {
		state.scripts.set(teamVariable(team), teams[team]);
	}
}

}  // namespace

std::uint32_t value(const State &state, std::uint32_t variable) { return state.scripts.variable(variable); }

formats::AiGrid painted(const formats::AiGrid &disc, const State &state) {
	formats::AiGrid out = disc;
	for (const Painted &cell : state.painted) {
		if (cell.map < out.maps.size()) {
			formats::AiGrid::Map &map = out.maps[cell.map];
			if (const auto index = cellOf(map, cell.x, cell.z)) {
				map.kinds[*index] = cell.kind;
			}
		}
	}
	return out;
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
	const std::uint64_t random = state.scripts.random;
	state.scripts = {};
	state.scripts.random = random;
	for (const auto &[name, start] : story.variables) {
		state.scripts.set(name, start);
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
	const std::vector<bool> chosen = tasksThere(story.mission, state.random);
	state.handled.clear();
	state.switched.clear();
	state.turned.clear();
	state.placed.clear();
	state.charges.clear();
	for (std::size_t i = 0; i < story.mission.tasks.size(); ++i) {
		const Mission::Task &task = story.mission.tasks[i];
		const bool there = !chosen[i] || task.variable == 0 ? false : task.kind == kKillOne || task.kind == kTake || task.kind == kRestrain ? std::ranges::contains(state.people, task.group, &Person::group)
						   : task.kind == kKill ? std::ranges::any_of(state.people, [&](const Person &person) { return meant(story, task, person); }) : true;
		if (there) {
			state.scripts.set(task.variable, 0);
		}
	}
	for (const Mission::Objective &objective : story.mission.objectives) {
		if (objective.variable == 0) {
			continue;  // not one of this mission
		}
		state.scripts.set(objective.variable, value(state, objective.variable));
		if (objective.possible != 0) {
			state.scripts.set(objective.possible, objective.possibleFromStart ? 1 : value(state, objective.possible));
		}
		// Also if it is the same variable.
		state.scripts.set(objective.active, objective.fromStart ? 1 : objective.active == objective.possible ? 0 : value(state, objective.active));
	}
	// As the game has them in every mission, whatever was done before.
	for (const std::uint32_t name : {0x17C97491u, 0x3925310Eu, 0x94FB1CEDu}) {
		state.scripts.set(name, 1);
	}
	countTeams(story, state);
	// And whether each lives, by their own variable where the game has one (missions-ftb1.md, Team counts, and who lives).
	if (story.mission.team.player < story.mission.named.size() && story.mission.named[story.mission.team.player].alive != 0) {
		state.scripts.set(story.mission.named[story.mission.team.player].alive, 1);
	}
	for (const Person &person : state.people) {
		if (const Mission::Named *record = recordOf(story, person); record != nullptr && record->alive != 0) {
			state.scripts.set(record->alive, person.health > 0 ? 1 : 0);
		}
	}
	const script::Runner runner(story.program);
	// Those of tasks run too, and for their task.
	for (const Mission::Task &task : story.mission.tasks) {
		if (task.kind == kScriptTask) {
			(void)runner.start(state.scripts, task.script, task.variable);
		}
	}
	// And each one's own, for them: whom a script runs for counts the player as 1 and the people after (missions-ftb1.md).
	for (const Mission::Named &named : story.mission.named) {
		const auto found = std::ranges::find(state.people, named.name, &Person::name);
		if (named.script != 0 && found != state.people.end()) {
			(void)runner.start(state.scripts, named.script, 0, static_cast<std::uint32_t>(found - state.people.begin()) + 2);
		}
	}
	runner.load(state.scripts);
	state.done = state.lost = state.mateDown = 0;
	state.failure = Failure::None;
}

std::optional<std::uint32_t> strikeOf(const Story &story) {
	for (const std::uint32_t name : kCalls) {
		if (std::ranges::contains(story.program.scripts, name, &Script::name)) {
			return name;
		}
	}
	return std::nullopt;
}

bool underSky(const Story &story, const Vector &place) {
	return std::ranges::any_of(story.regions.skies, [&](const formats::Regions::Sky &sky) {
		const float x = std::floor((place[0] - sky.low[0]) / formats::Regions::kCell), z = std::floor((place[2] - sky.low[1]) / formats::Regions::kCell);
		if (!(x >= 0 && z >= 0 && x < static_cast<float>(sky.width) && z < static_cast<float>(sky.depth))) {
			return false;
		}
		const std::size_t at = static_cast<std::size_t>(z) * sky.width + static_cast<std::size_t>(x);
		return at < sky.open.size() && sky.open[at];
	});
}

void skipScene(const Story &story, State &state) {
	if (state.scene.script == 0 || state.scene.ends) {
		return;
	}
	// Those of the same file, but for who waits for it.
	const auto &scripts = story.program.scripts;
	const auto own = std::ranges::find(scripts, state.scene.script, &Script::name);
	std::vector<std::uint32_t> end;
	for (std::uint32_t i = 0; own != scripts.end() && i < scripts.size(); ++i) {
		const auto waits = [&](const formats::Block &block) { return std::ranges::any_of(block.commands, [](const Command &one) { return one.is(Op::Cinema); }); };
		const bool moves = std::ranges::any_of(scripts[i].blocks, [](const formats::Block &block) { return std::ranges::any_of(block.commands, [](const Command &one) { return one.is(Op::Motion); }); });
		if (scripts[i].scenes == own->scenes && moves && !std::ranges::any_of(scripts[i].blocks, waits)) {
			end.push_back(i);
		}
	}
	state.scene.ends = true;
	state.fade = {};  // ours
	state.saying.clear();
	(void)script::Runner(story.program).finish(state.scripts, end, state.scene.script);
}

namespace {

constexpr std::uint32_t kCrate = 0x3C5470BE;  // the node of a drop's crate in every level: animated_supplycrate

// A drop's crate falls, and the armory opens when it is down. docs/re/gameplay-missions.md
void fall(const Story &story, State &state) {
	Called &called = state.called;
	if (called.dropping < 0) {
		return;
	}
	called.dropping += rules::kStep;
	const float now = called.dropping;
	const bool shown = now >= rules::kCrateShown && now < rules::kCrateLands;
	const auto there = std::ranges::lower_bound(state.switched, kCrate, {}, &Switched::node);
	if (story.nodes.contains(kCrate)) {
		if (there != state.switched.end() && there->node == kCrate) {
			there->shown = shown;
		} else if (state.switched.size() < kMostSwitched) {
			state.switched.insert(there, {kCrate, shown});
		}
	}
	const auto &way = rules::kCrateWay;
	const auto next = std::ranges::find_if(way, [&](const auto &knot) { return knot[0] > now; });
	Placed *const node = shown && next != way.begin() && next != way.end() ? placedOf(story, state, kCrate) : nullptr;
	if (node != nullptr) {
		const auto &a = *(next - 1), &b = *next;
		const float t = (now - a[0]) / (b[0] - a[0]), aside = a[1] + (b[1] - a[1]) * t, up = a[2] + (b[2] - a[2]) * t;
		const Vector world{called.dropAt[0] - aside, called.dropAt[1] + up, called.dropAt[2] + aside};
		node->at = after(inverse(rigidOf(story.nodes.at(kCrate).parent)), Rigid{{0, 0, 0, 1}, world}).way;
	}
	if (now >= rules::kCrateLands) {
		called.dropping = -1;
		called.supplying = true;
	}
}

// Scenes go on, and are over when the last of their script is.
void goOn(const Story &story, State &state) {
	for (Moving &one : state.moving) {
		one.steps = std::min(one.steps + 1, kLongestScene);
		const formats::Motion *const motion = one.motion < story.program.motions.size() ? &story.program.motions[one.motion] : nullptr;
		Placed *const node = motion != nullptr ? placedOf(story, state, one.node) : nullptr;
		if (node != nullptr) {
			const float time = static_cast<float>(one.steps) * rules::kStep;
			node->at = motion->placeAt(time).value_or(node->at);
			node->turn = motion->turnAt(time).value_or(node->turn);
		}
	}
	std::erase_if(state.moving, [&](const Moving &one) { return !std::ranges::contains(state.scripts.threads, one.run, &script::Thread::run); });
	fall(story, state);
	Scene &scene = state.scene;
	if (scene.script == 0) {
		return;
	}
	scene.steps = std::min(scene.steps + 1, kLongestScene);
	if (!scene.ends && (state.scripts.variable(kSceneOver) == 1 || scene.steps >= kLongestScene)) {
		skipScene(story, state);
	}
	const bool runs = std::ranges::any_of(state.scripts.threads, [&](const script::Thread &one) { return one.script < story.program.scripts.size() && story.program.scripts[one.script].name == scene.script; });
	// It begins in the step after.
	if (!runs && scene.steps > 2) {
		scene = {};
	}
}

}  // namespace

void callStrike(const Story &story, State &state, const Vector &place) {
	const auto name = strikeOf(story);
	if (name) {
		state.called.place = place;
		(void)script::Runner(story.program).start(state.scripts, *name);
	}
}

void callDrop(State &state, const Vector &place) {
	state.called.dropping = 0;
	state.called.dropAt = place;
}

void leaveDrop(State &state) { state.called.supplying = false; }

bool fits(const Story &story, const State &state) { return script::Runner(story.program).fits(state.scripts); }

std::int32_t influenceEarned(const State &state) {
	constexpr std::uint32_t kSign = 0x800000;
	const std::uint32_t now = value(state, kInfluence) & kOfVariables;
	return static_cast<std::int32_t>(now ^ kSign) - static_cast<std::int32_t>(kSign);
}

std::optional<std::uint32_t> earned(const State &state) {
	const auto found = state.scripts.variables.find(kEquity);
	return found == state.scripts.variables.end() ? std::nullopt : std::optional(found->second);
}

// Ordered routes are walked once, without a stop. Who fights or cannot go on has come to the end of theirs, which is ours.
void endRoutes(const Story &story, State &state) {
	for (Person &person : state.people) {
		Mind &mind = person.mind;
		if (mind.bidSpeed <= 0 || mind.bid != Bid::None || mind.route >= story.regions.routes.size()) {
			continue;
		}
		mind.stop = 0;
		if (mind.back || mind.alarmed || person.health <= 0 || person.restrained || person.surrendered) {
			mind.route = kNobody;
			mind.bidSpeed = 0;
			mind.going = mind.back = false;
		}
	}
}

// Has a script of the directory count what has become of people since the step before, docs/re/gameplay-script.md. And on any
// death, the player's too, counts the teams again from the living as they now are (missions-ftb1.md, Team counts, and who lives);
// one who is helped up is not put back, which was not watched.
void note(const Story &story, State &state, const script::Runner &runner) {
	constexpr std::uint32_t kCounts = 0x766D9AA6;  // the script, and the variable that says what happened
	constexpr std::uint8_t kDead = 1, kBound = 2, kRoused = 4;
	constexpr std::uint32_t kKilled = 1u << 15, kRestrained = 1u << 18, kAlerted = 1u << 12, kRevived = 1u << 22;  // of an enemy, and the next two of a friend, or one who is neither
	std::uint32_t happened = 0;
	bool recount = false;
	for (Person &person : state.people) {
		const std::uint32_t sides = person.side & (kFriend | kEnemy);
		const std::uint32_t which = sides == kEnemy ? 0 : sides == kFriend ? 1 : 2;
		const auto now = static_cast<std::uint8_t>((person.health <= 0 ? kDead : 0) | (person.restrained ? kBound : 0) | (person.mind.roused ? kRoused : 0));
		const std::uint32_t fresh = now & ~std::uint32_t{person.noted};
		if ((fresh & kDead) != 0) {
			if (const Mission::Named *record = recordOf(story, person); record != nullptr && record->alive != 0) {
				state.scripts.set(record->alive, 0);
			}
			recount = true;
		}
		happened |= ((fresh & kDead) != 0 ? kKilled << which : 0) | ((fresh & kBound) != 0 ? kRestrained << which : 0) | ((fresh & kRoused) != 0 ? kAlerted << which : 0);
		happened |= (person.noted & kDead) != 0 && person.health > 0 ? kRevived : 0;
		person.noted = now;
	}
	// The player's death, once: their own variable goes to 0, and they are no longer counted.
	if (state.player.health <= 0 && !state.player.notedDead) {
		state.player.notedDead = true;
		if (story.mission.team.player < story.mission.named.size() && story.mission.named[story.mission.team.player].alive != 0) {
			state.scripts.set(story.mission.named[story.mission.team.player].alive, 0);
		}
		recount = true;
	}
	if (recount) {
		countTeams(story, state);
	}
	if (happened != 0) {
		state.scripts.set(kCounts, happened);
		(void)runner.start(state.scripts, kCounts, kCounts);
	}
}

void step(const Story &story, const Rules &rules, State &state, Skipped &skipped, const Ground *ground, std::vector<Sounded> *sounded, std::vector<Lit> *lit) {
	const script::Runner runner(story.program);
	MissionMachine machine(story, rules, state, skipped, ground, sounded, lit);
	state.timer.left = std::max(0.0f, state.timer.left - rules::kStep);
	state.fade.left = std::max(0.0f, state.fade.left - rules::kStep);
	if (state.fade.left <= 0 && (!state.fade.comes || state.fade.clears)) {
		state.fade = {};
	}
	for (Turned &one : state.turned) {
		one.left = std::max(0.0f, one.left - rules::kStep);
	}
	for (Person &person : state.people) {
		// docs/re/gameplay-stats.md: each enemy that notices costs stealth. Whether others would is not known; they do not.
		if (!person.mind.roused && person.mind.alarmed && (person.side & kEnemy) != 0 && (person.side & kFriend) == 0) {
			state.tally.noticed = static_cast<std::uint16_t>(std::min<int>(state.tally.noticed + 1, UINT16_MAX));
		}
		person.mind.roused = person.mind.roused || person.mind.alarmed;
		// Who does something else has ended it; so has, if it goes on and on, who is alarmed (ours).
		if (person.act != 0) {
			person.acted += rules::kStep;
			person.acts -= person.acts < kOnAndOn ? rules::kStep : 0;
			if (person.acts <= 0 || person.health <= 0 || person.restrained || person.surrendered || person.reels > 0 || person.mind.going || (person.acts >= kOnAndOn && person.mind.alarmed)) {
				person.act = 0;
				person.acted = person.acts = 0;
			}
		}
	}
	state.told.clear();
	if (!state.saying.empty() && (state.saying.front().left -= rules::kStep) <= 0) {
		machine.sayNext();
	}
	endRoutes(story, state);
	note(story, state, runner);
	goOn(story, state);
	runner.step(state.scripts, machine);
	for (const Mission::Objective &objective : story.mission.objectives) {
		judge(story, state, runner, objective);
	}
	follow(story, state);
	bool some = false, all = true;
	for (const Mission::Objective &objective : story.mission.objectives) {
		const bool done = value(state, objective.variable) == 1;
		if (objective.primary) {
			const bool active = value(state, objective.active) != 0;
			some = some || active;
			all = all && (done || (!active && !objective.last));
		}
	}
	const bool knew = failed(state).has_value();
	fail(story, rules, state);
	if (!knew && failed(state) && state.failure == Failure::Objective && primaryFailed(story, state)) {
		(void)runner.start(state.scripts, kTellsWhy);
	}
	state.done = some && all && state.failure == Failure::None ? std::min(state.done + rules::kStep, rules::kEnding) : 0;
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

std::optional<float> failed(const State &state) {
	return state.failure == Failure::None || state.lost > rules::kLost ? std::nullopt : std::optional(rules::kLost - state.lost);
}

bool lost(const State &state) { return state.failure != Failure::None && state.lost <= 0; }

}  // namespace socom::sim
