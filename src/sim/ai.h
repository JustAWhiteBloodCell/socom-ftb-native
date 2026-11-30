#pragma once

#include <span>

#include "formats/ai_grid.h"
#include "formats/mission.h"
#include "sim/combat.h"

namespace socom::sim {

// Goes on by one step: what those who are against the player notice, and what they do about it, and the teammate, by the CRC-32 of their name. After the step of the player's weapon,
// whose shots they hear, as theirs are added to the state's. docs/re/gameplay-ai.md
void think(const Ground &ground, const formats::AiGrid &grid, const Arsenal &arsenal, State &state, std::span<const formats::Regions::Route> routes = {}, std::uint32_t mate = 0);

// What the teammate can be told.
enum class Order { FireAtWill, HoldFire, Follow, HoldPosition, MoveTo, Cover };
// The last two are about what the crosshair is on; where that is nothing, nothing is told.
void tell(const Ground &ground, State &state, std::uint32_t mate, Order order);

// Seconds that the player has to be in view until they are noticed, and then until the first shot.
[[nodiscard]] float noticingTime(float distance);
[[nodiscard]] float aimingTime(float distance);

}  // namespace socom::sim
