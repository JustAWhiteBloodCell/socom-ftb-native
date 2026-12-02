#pragma once

#include <vector>

#include "sim/simulation.h"

namespace socom::sim {

// Who is alive before a step of shooting, to tell afterwards whom it killed.
[[nodiscard]] std::vector<bool> alive(const State &state);

// Counts the player's shots of the step for the results: shots, hits, and kills, of the head and of who had not noticed. docs/re/gameplay-stats.md
void count(State &state, const std::vector<bool> &before);

}  // namespace socom::sim
