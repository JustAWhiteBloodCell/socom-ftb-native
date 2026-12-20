#pragma once

#include <map>
#include <set>
#include <optional>

#include "formats/actions.h"
#include "formats/ai_grid.h"
#include "formats/level.h"
#include "formats/mission.h"
#include "formats/program.h"
#include "sim/simulation.h"

namespace socom::sim {

// What a mission's files say about its course. Does not change, so it is not part of a state. docs/re/gameplay-script.md
struct Story {
	formats::Mission mission;
	formats::Regions regions;
	formats::Program program;
	std::vector<std::pair<std::uint32_t, std::uint32_t>> variables;  // and what they start with
	std::map<std::uint32_t, Vector> places;  // of the level's nodes, by their hash
	std::vector<formats::Usable> usables;    // that mean something to it
	std::uint32_t teammate = 0;  // by the name's hash, or 0
	struct Act {
		std::uint16_t clip = 0;  // its number
		float seconds = 0;       // kOnAndOn: it repeats
	};
	std::map<std::uint32_t, Act> acts = {};  // of the actions that scripts have people do, by the hashes of their names
	std::map<std::uint32_t, formats::Apart> nodes = {};  // of the level that can be shown and hidden, by their hash
	formats::AiGrid ways = {};  // as the disc has it, before scripts paint it
};

// The path grid as scripts have painted it.
[[nodiscard]] formats::AiGrid painted(const formats::AiGrid &disc, const State &state);

// The actions that a program has people do, by the hashes of their names.
[[nodiscard]] std::set<std::uint32_t> actions(const formats::Program &program);

// The nodes of a level that a mission can show or hide, if they are there.
[[nodiscard]] std::set<std::uint32_t> switchable(const formats::Mission &mission, const formats::Program &program, const std::vector<formats::Usable> &usables = {});

// Those that are not there now, or are below one that is not.
[[nodiscard]] std::set<std::uint32_t> unseen(const Story &story, const State &state);

// How nodes of the level are turned now.
[[nodiscard]] std::vector<Ground::Turn> turns(const Story &story, const State &state);

// Has an object used: its script sees to the rest, its variable too.
// For: whom its script runs for, as scripts number them: 1 the player, 2 and on the people from the first.
void use(const Story &story, State &state, std::size_t usable, std::uint32_t forWhom = 1);

// Of what a level has, what a mission is about or what its scripts look at.
[[nodiscard]] std::vector<formats::Usable> meaningful(const formats::Mission &mission, const formats::Program &program, std::vector<formats::Usable> all);

// How often a step met a command that does nothing here, by its number.
using Skipped = std::map<std::uint16_t, std::uint64_t>;

// What a step's scripts ask to be heard. Nothing depends on it, so it is beside the state.
struct Sounded {
	std::uint32_t name = 0;  // as a hash; 0: all there is
	bool stops = false;      // rather than begins
	std::optional<Vector> at;
	bool operator==(const Sounded &) const = default;
};
inline constexpr std::size_t kMostSounded = 32;  // of a step

// A source of particles that a step's scripts set going: the command, by its script, block and place there, and where it is.
// docs/re/effects.md. Nothing depends on it either.
struct Lit {
	std::uint32_t script = 0, block = 0, command = 0;
	Vector at{};
	bool operator==(const Lit &) const = default;
};
inline constexpr std::size_t kMostLit = 32;  // of a step

// The script of a mission's air strikes, if it has any; whether one can be called to a place; and calls it.
[[nodiscard]] std::optional<std::uint32_t> strikeOf(const Story &story);
[[nodiscard]] bool underSky(const Story &story, const Vector &place);
void callStrike(const Story &story, State &state, const Vector &place);
// A supply drop to a place: its crate falls there, and when it lands its armory opens, until it is left.
void callDrop(State &state, const Vector &place);
void leaveDrop(State &state);

// Ends the scene that is shown, if there is one, as it would end by itself.
void skipScene(const Story &story, State &state);

// Gives a state the variables and scripts of a story that begins. Its people must be there.
void begin(const Story &story, State &state);

// Whether a state, which may be a loaded one, is of this story.
[[nodiscard]] bool fits(const Story &story, const State &state);

// Goes on by one step: the scripts, and then the objectives. The state must fit. Without a ground it is not known what the player sees.
void step(const Story &story, const Rules &rules, State &state, Skipped &skipped, const Ground *ground = nullptr, std::vector<Sounded> *sounded = nullptr, std::vector<Lit> *lit = nullptr);

enum class Standing : std::uint8_t { Waiting, Active, Done, Failed };
[[nodiscard]] Standing standing(const Story &story, const State &state, std::size_t objective);
// Whether a mission has ended well: all that counts is done, for a while.
[[nodiscard]] bool over(const State &state);
// Whether it has failed, as is told, and for how long; and whether it is over with that.
[[nodiscard]] std::optional<float> failed(const State &state);
[[nodiscard]] bool lost(const State &state);

[[nodiscard]] std::uint32_t value(const State &state, std::uint32_t variable);

// The command equity that was earned until now, if it is counted. docs/re/ui-missions.md
[[nodiscard]] std::optional<std::uint32_t> earned(const State &state);
// And the local influence, which can be less than none.
[[nodiscard]] std::int32_t influenceEarned(const State &state);

// A region by its number, or nothing.
[[nodiscard]] const formats::Regions::Region *regionOf(const Story &story, std::uint32_t number);
[[nodiscard]] bool inRegion(const Story &story, std::uint32_t number, const Vector &position);

}  // namespace socom::sim
