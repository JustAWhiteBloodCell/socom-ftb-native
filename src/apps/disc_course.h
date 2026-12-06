#pragma once

#include <string_view>

#include "sim/story.h"

namespace socom {

// Whether a mission's file is one that a course is known of.
[[nodiscard]] bool hasCourse(std::string_view file);

// Goes through a mission as tools/harness/watch_gameplay_mission*.py does in the game, and compares what its objectives are after every step
// with what they were there (docs/re/gameplay-missions.md). How much was otherwise, which is printed.
[[nodiscard]] int takeCourse(std::string_view file, const sim::Story &story, const sim::Rules &rules, const sim::Ground &ground, sim::State &state, sim::Skipped &skipped);

// Does the primary objectives of a dynamic mission, one after another, and goes out. Whether the way out was shut until then, and it ended: how much was
// otherwise, which is printed.
[[nodiscard]] int takeDynamic(const sim::Story &story, const sim::Rules &rules, const sim::Ground &ground, sim::State &state);

}  // namespace socom
