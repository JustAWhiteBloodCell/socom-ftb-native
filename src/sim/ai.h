#pragma once

#include <span>

#include "formats/ai_grid.h"
#include "formats/mission.h"
#include "sim/combat.h"

namespace socom::sim {

// Goes on by one step: what those who are against the player notice, and what they do about it. After the step of the player's weapon,
// whose shots they hear, as theirs are added to the state's. docs/re/gameplay-ai.md
void think(const Ground &ground, const formats::AiGrid &grid, const Arsenal &arsenal, State &state, std::span<const formats::Regions::Route> routes = {});

// Seconds that the player has to be in view until they are noticed, and then until the first shot.
[[nodiscard]] float noticingTime(float distance);
[[nodiscard]] float aimingTime(float distance);

}  // namespace socom::sim
