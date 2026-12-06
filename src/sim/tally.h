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
// Of the objectives: 70 in proportion to the primary ones done, 23 to the secondary ones and 7 to the bonus ones of a made-up mission (a failed one
// counts as done), rounded down. Where there is none of a kind, its share goes to the primary ones.
struct Pool {
	int done = 0, all = 0;
};
[[nodiscard]] int objectivesGrade(Pool primary, Pool secondary, Pool bonus);
[[nodiscard]] int objectivesGrade(const Story &story, const State &state);
// Of the player's side: 100 if nobody of it fired, else 25, 4 for each kill through the head, 3 for each through the torso and 5 less for each hit
// on who is no enemy, from 0 to 100.
[[nodiscard]] int accuracyGrade(const State &state);
// Of the four: 5, 5, 25 and 65 in a hundred, rounded down.
[[nodiscard]] int overallGrade(int accuracy, int stealth, int teamwork, int objectives);

// The grades of a mission, each from 0 to 100.
struct Grades {
	int stealth = 0, accuracy = 0, teamwork = 0, objectives = 0, overall = 0;
	bool operator==(const Grades &) const = default;
};

// How a game grades a mission (docs/design/games.md, section 4): each game has its own, which its profile hands over.
class Grading {
public:
	virtual ~Grading() = default;
	[[nodiscard]] virtual Grades grade(const Story &story, const State &state) const = 0;
};

// All grades by the functions above (docs/re/gameplay-stats.md), for a game whose grading is so.
[[nodiscard]] Grades gradesOf(const Story &story, const State &state);

}  // namespace socom::sim
