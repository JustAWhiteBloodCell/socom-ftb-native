#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "formats/ai_grid.h"
#include "sim/ground.h"
#include "sim/simulation.h"

namespace socom::apps::fuzz {

// What a player does, as runs of steps with one input each: the same as what --do says. For QA: a mission is played with it and watched.
using Script = std::vector<std::pair<int, sim::Input>>;

// A seeded sequence of natural input of so many steps in all: the stick, looking, stance, fire, reload, the circle button, the mode button, zoom, aiming aside.
// The same seed and count give the same script.
[[nodiscard]] Script generate(std::uint64_t seed, int steps);

// A script as lines of text, one run each: how many steps, the stick's x and y, the look's x and y, and the buttons as bits. It reads back what it writes.
[[nodiscard]] std::string write(const Script &script);
[[nodiscard]] std::expected<Script, std::string> read(std::string_view text);

// Where to put the player so that a run starts somewhere other than the beaten path: a seeded choice among the cells of the level's grid that are walkable and have ground,
// the feet on the highest of it. None where there is no such cell. The same seed gives the same place.
[[nodiscard]] std::optional<sim::Vector> place(const formats::AiGrid &grid, const sim::Ground &ground, std::uint64_t seed);

// What a mission is watched for while it is played: things that must not happen in whatever the player does.
class Watch {
public:
	// box: the mission's first map, if it has one. mate: the teammate's name, or 0. grid: where people find their way, if known.
	Watch(const sim::Ground &ground, std::optional<std::array<std::array<float, 3>, 2>> box, std::uint32_t mate, const formats::AiGrid *grid = nullptr)
		: ground_(&ground), box_(box), mate_(mate), grid_(grid) {}
	// After a step of the simulation: what is wrong with the state, each thing once in a while, as words.
	[[nodiscard]] std::vector<std::string> look(const sim::State &state);

private:
	const sim::Ground *ground_;
	std::optional<std::array<std::array<float, 3>, 2>> box_;
	std::uint32_t mate_;
	const formats::AiGrid *grid_;
	std::optional<sim::Vector> before_;
	sim::Vector mateAt_{};
	std::uint64_t mateSince_ = 0;
	// The teammate's last ten seconds, to tell one that walks and comes no nearer: where they began, how far the player was then,
	// how far they have walked since and where they were at the last look; and whether that was told, until they are near again.
	sim::Vector paceFrom_{};
	float paceGap_ = 0;
	float walked_ = 0;
	sim::Vector paceAt_{};
	std::optional<std::uint64_t> paceSince_;
	bool paced_ = false;
	std::set<std::uint32_t> inWalls_;  // places among the people that were reported
	std::set<std::uint32_t> inGround_;  // as well
	bool unground_ = false;             // the teammate was told of with no ground under them
	std::set<std::uint32_t> inAir_;    // as well, and the player as kNobody
	std::map<std::uint32_t, sim::Vector> onEdge_;  // who rested on an edge at the last look, and where
	std::uint64_t outsideAt_ = 0;
	std::optional<std::uint64_t> first_;  // the tick of the first look
};

}  // namespace socom::apps::fuzz
