#pragma once

#include <span>

#include "formats/ai_grid.h"
#include "formats/mission.h"
#include "sim/combat.h"
#include "sim/rules.h"

namespace socom::sim {

// What striking the player has people do, by the number of its clip.
inline constexpr Clip kTheirBlowClip = Clip::Blow;

// Goes on by one step: what those who are against the player notice, and what they do about it, and the teammate, by the CRC-32 of their name. After the step of the player's weapon,
// whose shots they hear, as theirs are added to the state's. shut: the nodes of doors that are, which those open that go through them (ai_doors.h). waking: the
// game's rule of who is awake besides points (Rules::waking). underFire, sight: Rules::underFire and mateSight. docs/re/gameplay-ai.md
void think(const Ground &ground, const formats::AiGrid &grid, const Arsenal &arsenal, State &state, std::span<const formats::Regions::Route> routes = {}, std::uint32_t mate = 0, std::span<const std::uint32_t> shut = {},
		   const rules::Waking &waking = rules::kWaking, bool underFire = false, const rules::MateSight &sight = rules::kMateSight);

// Whether the wall that pushes feet the other way, toward, is the riser of a step: within the wall's reach that way a face is stood on
// that is from 0.4 to a step higher, and from on it nothing pushes (re/gameplay-ai.md, "On edges, steps and walls").
[[nodiscard]] bool isStep(const Ground &ground, const Vector &feet, const std::array<float, 2> &toward);

// Whether someone fights those who are against the player: of a group, as others were not looked at.
[[nodiscard]] bool allied(const Arsenal &arsenal, const Person &person);

// Once, when the story has begun, which says who is of a group: friends of a group who do not fight stand for neither side.
void settle(const Arsenal &arsenal, State &state);

// What the teammate can be told.
enum class Order { FireAtWill, HoldFire, Follow, HoldPosition, MoveTo, Cover, Plant };
// The last three are about what the crosshair is on; where that is nothing, nothing is told. place: the node of where a satchel can go (plantable in action.h).
void tell(const Ground &ground, State &state, std::uint32_t mate, Order order, std::uint32_t place = 0);
// docs/re/gameplay-ai.md: Deploy. The teammate throws the one of what it can (Arsenal::Body::throws) by its place, each once (ours),
// at once, to where the player's crosshairs are or 300 ahead of them. What it threw, if it did.
std::optional<Thrown> deploy(const Ground &ground, const Arsenal &arsenal, State &state, std::uint32_t mate, std::size_t which);

// Seconds that the player has to be in view until they are noticed, and then until the first shot.
[[nodiscard]] float noticingTime(float distance);
[[nodiscard]] float aimingTime(float distance);

}  // namespace socom::sim
