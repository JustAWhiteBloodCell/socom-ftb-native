#pragma once

#include <vector>

#include "sim/simulation.h"
#include "sim/story.h"

namespace socom::sim {

// Who is alive before a step of shooting, to tell afterwards whom it killed.
[[nodiscard]] std::vector<bool> alive(const State &state);

// Counts the player's shots of the step for the results: shots, hits, and kills, of the head and of who had not noticed. docs/re/gameplay-stats.md
// mate: the teammate's place in the people, or kNobody.
void count(State &state, const std::vector<bool> &before, std::uint32_t mate = kNobody);

// Grades from 0 to 100 and their letters, A to D. docs/re/gameplay-stats.md
[[nodiscard]] int stealthGrade(const State &state);
[[nodiscard]] int teamworkGrade(const State &state);
[[nodiscard]] char letterOf(int grade);
// Of the objectives: 70 in proportion to the primary ones done and 23 to the secondary ones (a failed one counts as done, as seen), rounded down.
[[nodiscard]] int objectivesGrade(int primaryDone, int primary, int secondaryDone, int secondary);
[[nodiscard]] int objectivesGrade(const Story &story, const State &state);
// Of the player's side: 100 if nobody of it fired, else 25 and 4 for each kill through the head, from 0 to 100. What else the game adds and takes
// (a count it gives 3 for, and one it takes 5 for) is not known, so neither is.
[[nodiscard]] int accuracyGrade(const State &state);
// Of the four: 5, 5, 25 and 65 in a hundred, rounded down.
[[nodiscard]] int overallGrade(int accuracy, int stealth, int teamwork, int objectives);

}  // namespace socom::sim
