#pragma once

#include <span>
#include <vector>

#include "sim/clips.h"
#include "sim/story.h"

namespace socom::sim {

// What opening a door has people do, by the number of its clip.
inline constexpr Clip kOpensDoor = Clip::OpensDoor;

// The nodes of the doors that are shut now and that the sides of people can open, those of nobody else.
[[nodiscard]] std::vector<std::uint32_t> shutDoors(const Ground &ground, const Story &story, const State &state);

// Goes on by one step with the doors that people are opening: their scripts begin. docs/re/gameplay-ai.md
void openDoors(const Story &story, State &state);

}  // namespace socom::sim
