#include "results.h"

#include <algorithm>

#include "sim/tally.h"

namespace socom::apps {

// Rocket and grenade kills, captures and crosstalk objectives are not counted,
// and accuracy is the game's grade for no shots until how it is made is known: ours.
Statistics statistics(const sim::Story &story, const sim::State &state) {
	const sim::Tally &t = state.tally;
	std::array<std::uint16_t, 3> done{};  // primary, secondary and bonus objectives
	for (std::size_t i = 0; i < story.mission.objectives.size(); ++i) {
		const auto &objective = story.mission.objectives[i];
		if (objective.variable != 0 && sim::standing(story, state, i) == sim::Standing::Done) {
			++done[objective.bonus ? 2 : objective.primary ? 0 : 1];
		}
	}
	Statistics out;
	out.counts = {t.headShots, t.cqbKills, t.stealthCqbKills, 0, t.stealthKills, t.kills, 0, t.commands, done[0], done[1], done[2]};
	const int stealth = sim::stealthGrade(state), accuracy = Statistics::kBest, teamwork = sim::teamworkGrade(state), objectives = sim::objectivesGrade(story, state);
	const auto grade = [](int value) { return static_cast<std::uint8_t>(std::clamp(value, 0, int{Statistics::kBest})); };
	out.grades = {grade(stealth), grade(accuracy), grade(teamwork), grade(objectives), grade(sim::overallGrade(accuracy, stealth, teamwork, objectives))};
	return out;
}

}  // namespace socom::apps
