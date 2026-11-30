#pragma once

#include <optional>

#include "formats/ai_grid.h"
#include "sim/ground.h"
#include "sim/simulation.h"

namespace socom::sim {

// Where to go straight on from one place, on the shortest way over the grid to another, or nothing if there is no way. Both have to be
// on one map. docs/re/gameplay-ai.md
[[nodiscard]] std::optional<std::array<float, 2>> wayTo(const formats::AiGrid &grid, const Ground &ground, const Vector &from, const Vector &to);

}  // namespace socom::sim
