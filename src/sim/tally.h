#pragma once

#include <vector>

#include "sim/simulation.h"
#include "sim/story.h"

namespace socom::sim {

// Who is alive before a step of shooting, to tell afterwards whom it killed.
[[nodiscard]] std::vector<bool> alive(const State &state);

// Counts the player's shots of the step for the results: shots, hits, and kills, of the head and of who had not noticed. docs/re/gameplay-stats.md
void count(State &state, const std::vector<bool> &before);

// Grades from 0 to 100 and their letters, A to D. docs/re/gameplay-stats.md
[[nodiscard]] int stealthGrade(const State &state);
[[nodiscard]] int teamworkGrade(const State &state);
[[nodiscard]] char letterOf(int grade);
// Of the objectives: 70 in proportion to the primary ones done and 23 to the secondary ones (a failed one counts as done, as seen), rounded down.
[[nodiscard]] int objectivesGrade(int primaryDone, int primary, int secondaryDone, int secondary);
[[nodiscard]] int objectivesGrade(const Story &story, const State &state);
// Of the four: 5, 5, 25 and 65 in a hundred, rounded down.
[[nodiscard]] int overallGrade(int accuracy, int stealth, int teamwork, int objectives);

}  // namespace socom::sim
