#pragma once

#include <set>

#include "sim/story.h"

namespace socom::sim {

// What can be done by hand, where the player stands and looks. docs/re/gameplay-missions.md
struct Offer {
	Act act = Act::None;
	std::uint32_t which = 0;  // a place in the people, to restrain, heal, strike or stab; else the number of a task; or of what can be used
	bool operator==(const Offer &) const = default;
};
[[nodiscard]] Offer offered(const Ground &ground, const Story &story, const State &state);

// What the teammate can be told to plant a satchel at, or to use: the node the crosshair is on, however far, or 0.
[[nodiscard]] std::uint32_t plantable(const Ground &ground, const Story &story, const State &state);

// Whether one of the objectives that a task is of can be done, as its objects can be used only then.
[[nodiscard]] bool possible(const Story &story, const State &state, std::size_t task);

// The nodes of things to find, and which of them are not there, or not any more.
[[nodiscard]] std::set<std::uint32_t> findable(const formats::Mission &mission);
[[nodiscard]] std::set<std::uint32_t> gone(const Story &story, const State &state);

// Who lies wounded gets up again, and is counted.
void heal(State &state, std::size_t person);

// Goes on by one step: what is begun, and goes on, by hand. After the steps that move the player and shoot, before the story's.
void act(const Ground &ground, const Story &story, State &state, const Input &input);

// Which things to find are in this run, by its seed: one of each set of which all have the same title. Those of the others get no variable.
[[nodiscard]] std::vector<bool> inThisRun(const Story &story, std::uint64_t seed);

}  // namespace socom::sim
