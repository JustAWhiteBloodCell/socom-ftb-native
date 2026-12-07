#pragma once

#include <optional>

#include "formats/ai_grid.h"
#include "sim/ground.h"
#include "sim/simulation.h"

namespace socom::sim {

// Where to go straight on from one place, on the shortest way over the grid to another, or nothing if there is no way. Both have to be
// on one map. docs/re/gameplay-ai.md
[[nodiscard]] std::optional<std::array<float, 2>> wayTo(const formats::AiGrid &grid, const Ground &ground, const Vector &from, const Vector &to);

// Whether the cell under a place, on the first map that has one there, is of a kind that is walked, or nothing if no map has.
[[nodiscard]] std::optional<bool> walkedAt(const formats::AiGrid &grid, const Vector &at);

// Whether nothing of a map is between a place and another, along x and z. Not if the first is above or below it.
[[nodiscard]] bool clearOver(const formats::AiGrid::Map &map, const Vector &from, const std::array<float, 2> &to);

// The middle of a cell some cells away, with nothing between it and who is fought, or nothing if there is none. random: changed.
[[nodiscard]] std::optional<std::array<float, 2>> placeToFight(const formats::AiGrid &grid, const Vector &from, const Vector &foe, std::uint64_t &random);

}  // namespace socom::sim
