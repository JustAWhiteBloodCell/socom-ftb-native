#pragma once

#include "formats/ai_grid.h"
#include "formats/mission.h"
#include "formats/script.h"
#include "sim/simulation.h"

namespace socom::sim {

// Who is in a mission when it starts, and where: chosen as docs/re/people.md says, by the seed alone. Those who could stand
// nowhere are left out. Those who patrol have a route, of those of the regions; ways: the grid that says which can be gone to.
[[nodiscard]] std::vector<Person> populate(const formats::Mission &mission, const formats::Regions &regions, const Ground &ground, std::uint64_t seed, const formats::AiGrid &ways = {});

// Which tasks are in a run. docs/re/gameplay-missions.md
[[nodiscard]] std::vector<bool> tasksThere(const formats::Mission &mission, std::uint64_t seed);

// What a dynamic mission is made of this time, of the file that has all there can be. docs/re/gameplay-missions.md
[[nodiscard]] formats::Mission makeUp(formats::Mission all, std::uint64_t seed);

// Where someone with a name is when a mission starts.
[[nodiscard]] formats::Placing placingOf(const formats::Mission::Named &one, const formats::Regions &regions);

// The middle of a cell of a group, on the ground there that is nearest to the height of the group. Nothing if the group has no region.
[[nodiscard]] std::optional<Vector> standingPlace(const formats::Mission::Group &group, const std::array<std::uint16_t, 2> &cell, const formats::Regions &regions, const Ground &ground);

}  // namespace socom::sim
